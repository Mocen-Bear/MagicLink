#include "magiclink_network.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

#define CONFIG_VERSION 1
#define APPLY_BIT 1u
#define CONNECT_BIT 2u
#define MAX_SCAN_RESULTS 24

typedef struct {
  uint32_t version;
  char ap_ssid[33];
  char ap_password[64];
  char sta_ssid[33];
  char sta_password[64];
  uint8_t sta_enabled;
} network_config_t;

static const char *TAG = "magiclink_network";
static SemaphoreHandle_t s_lock;
static TaskHandle_t s_worker;
static esp_netif_t *s_ap;
static esp_netif_t *s_sta;
static network_config_t s_config;
static network_config_t s_pending;
static bool s_pending_valid;
static bool s_applying;
static bool s_connected;
static bool s_scanning;
static bool s_connecting;
static char s_device_id[7];
static esp_err_t s_last_apply_error;

static void defaults(network_config_t *config) {
  memset(config, 0, sizeof(*config));
  config->version = CONFIG_VERSION;
  snprintf(config->ap_ssid, sizeof(config->ap_ssid), "MagicLink-%s", s_device_id);
  memcpy(config->ap_password, "magiclink", sizeof("magiclink"));
}

static bool config_valid(const network_config_t *config) {
  if (config->version != CONFIG_VERSION || config->sta_enabled > 1)
    return false;
  size_t ap_ssid_len = strnlen(config->ap_ssid, sizeof(config->ap_ssid));
  size_t ap_pass_len = strnlen(config->ap_password, sizeof(config->ap_password));
  size_t sta_ssid_len = strnlen(config->sta_ssid, sizeof(config->sta_ssid));
  size_t sta_pass_len = strnlen(config->sta_password, sizeof(config->sta_password));
  return ap_ssid_len > 0 && ap_ssid_len <= 32 && ap_pass_len >= 8 && ap_pass_len <= 63 && sta_ssid_len <= 32 &&
         sta_pass_len <= 63 && (sta_pass_len == 0 || sta_pass_len >= 8) && (!config->sta_enabled || sta_ssid_len > 0);
}

static esp_err_t save(const network_config_t *config) {
  nvs_handle_t handle;
  esp_err_t err = nvs_open("magiclink_wifi", NVS_READWRITE, &handle);
  if (err != ESP_OK)
    return err;
  err = nvs_set_blob(handle, "config", config, sizeof(*config));
  if (err == ESP_OK)
    err = nvs_commit(handle);
  nvs_close(handle);
  return err;
}

static esp_err_t apply(const network_config_t *config) {
  wifi_config_t ap = {0};
  wifi_config_t sta = {0};
  size_t ssid_length = strlen(config->ap_ssid);
  memcpy(ap.ap.ssid, config->ap_ssid, ssid_length);
  memcpy(ap.ap.password, config->ap_password, strlen(config->ap_password));
  ap.ap.ssid_len = ssid_length;
  ap.ap.channel = 6;
  ap.ap.max_connection = 4;
  ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
  ap.ap.pmf_cfg.capable = true;
  memcpy(sta.sta.ssid, config->sta_ssid, strlen(config->sta_ssid));
  memcpy(sta.sta.password, config->sta_password, strlen(config->sta_password));
  sta.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
  esp_err_t err = esp_wifi_set_config(WIFI_IF_AP, &ap);
  if (err == ESP_OK)
    err = esp_wifi_set_config(WIFI_IF_STA, &sta);
  return err;
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
  (void)arg;
  (void)data;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    s_connected = true;
    s_connecting = false;
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    s_connected = false;
    s_connecting = false;
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STOP) {
    ESP_LOGW(TAG, "AP stopped");
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_START) {
    ESP_LOGI(TAG, "AP started");
  }
  xSemaphoreGive(s_lock);
  /* Retry on the worker's interval, not in this callback (no reconnect storm). */
}

static void worker(void *arg) {
  (void)arg;
  for (;;) {
    uint32_t bits = 0;
    xTaskNotifyWait(0, UINT32_MAX, &bits, pdMS_TO_TICKS(5000));
    if (bits & APPLY_BIT) {
      /* Do not invalidate the HTTP control connection before its response. */
      vTaskDelay(pdMS_TO_TICKS(750));
      xSemaphoreTake(s_lock, portMAX_DELAY);
      network_config_t pending = s_pending;
      network_config_t previous = s_config;
      bool valid = s_pending_valid;
      s_applying = valid;
      xSemaphoreGive(s_lock);
      if (valid) {
        /* Save a complete validated blob before touching running interfaces. */
        esp_err_t err = save(&pending);
        if (err == ESP_OK) {
          esp_wifi_disconnect();
          err = apply(&pending);
          if (err == ESP_OK) {
            xSemaphoreTake(s_lock, portMAX_DELAY);
            s_config = pending;
            s_connected = false;
            s_connecting = false;
            xSemaphoreGive(s_lock);
          } else {
            /* AP and STA are separate driver calls; undo a partial apply. */
            esp_err_t driver_rollback = apply(&previous);
            esp_err_t storage_rollback = save(&previous);
            if (driver_rollback != ESP_OK || storage_rollback != ESP_OK) {
              ESP_LOGE(TAG, "Network rollback incomplete (driver=%s, NVS=%s)", esp_err_to_name(driver_rollback),
                       esp_err_to_name(storage_rollback));
            }
            xSemaphoreTake(s_lock, portMAX_DELAY);
            s_connected = false;
            s_connecting = false;
            xSemaphoreGive(s_lock);
          }
        }
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_last_apply_error = err;
        s_pending_valid = false;
        s_applying = false;
        xSemaphoreGive(s_lock);
        if (err != ESP_OK)
          ESP_LOGE(TAG, "Network apply failed: %s", esp_err_to_name(err));
      }
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool connect = s_config.sta_enabled && !s_connected && !s_connecting && !s_scanning && !s_pending_valid;
    if (connect)
      s_connecting = true;
    xSemaphoreGive(s_lock);
    if (connect) {
      esp_err_t err = esp_wifi_connect();
      if (err != ESP_OK) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_connecting = false;
        xSemaphoreGive(s_lock);
        ESP_LOGD(TAG, "STA connect deferred: %s", esp_err_to_name(err));
      }
    }
  }
}

esp_err_t magiclink_network_init(void) {
  if (s_lock != NULL)
    return ESP_ERR_INVALID_STATE;
  uint8_t mac[6];
  esp_err_t err = esp_read_mac(mac, ESP_MAC_WIFI_STA);
  if (err != ESP_OK)
    return err;
  snprintf(s_device_id, sizeof(s_device_id), "%02X%02X%02X", mac[3], mac[4], mac[5]);
  defaults(&s_config);
  nvs_handle_t handle;
  if (nvs_open("magiclink_wifi", NVS_READONLY, &handle) == ESP_OK) {
    network_config_t saved;
    size_t length = sizeof(saved);
    if (nvs_get_blob(handle, "config", &saved, &length) == ESP_OK && length == sizeof(saved) && config_valid(&saved))
      s_config = saved;
    nvs_close(handle);
  }
  s_lock = xSemaphoreCreateMutex();
  if (s_lock == NULL)
    return ESP_ERR_NO_MEM;
  err = esp_netif_init();
  if (err != ESP_OK)
    return err;
  err = esp_event_loop_create_default();
  if (err != ESP_OK)
    return err;
  s_ap = esp_netif_create_default_wifi_ap();
  s_sta = esp_netif_create_default_wifi_sta();
  if (s_ap == NULL || s_sta == NULL)
    return ESP_ERR_NO_MEM;
  wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  err = esp_wifi_init(&init);
  if (err != ESP_OK)
    return err;
  err = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL);
  if (err != ESP_OK)
    return err;
  err = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL);
  if (err != ESP_OK)
    return err;
  err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if (err == ESP_OK)
    err = esp_wifi_set_mode(WIFI_MODE_APSTA);
  if (err == ESP_OK)
    err = apply(&s_config);
  if (err == ESP_OK)
    err = esp_wifi_start();
  if (err == ESP_OK)
    esp_wifi_set_ps(WIFI_PS_NONE);
  if (err != ESP_OK)
    return err;
  if (xTaskCreate(worker, "ml_network", 4096, NULL, 4, &s_worker) != pdPASS)
    return ESP_ERR_NO_MEM;
  xTaskNotify(s_worker, CONNECT_BIT, eSetBits);
  ESP_LOGI(TAG, "AP %s started; STA configuration %s", s_config.ap_ssid, s_config.sta_enabled ? "enabled" : "disabled");
  return ESP_OK;
}

static void ip_string(esp_netif_t *netif, char *text, size_t length) {
  esp_netif_ip_info_t info = {0};
  esp_netif_get_ip_info(netif, &info);
  snprintf(text, length, IPSTR, IP2STR(&info.ip));
}

esp_err_t magiclink_network_get(cJSON **result) {
  if (result == NULL || s_lock == NULL)
    return ESP_ERR_INVALID_ARG;
  *result = NULL;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  network_config_t config = s_config;
  bool connected = s_connected;
  bool pending = s_pending_valid;
  esp_err_t error = s_last_apply_error;
  xSemaphoreGive(s_lock);
  char ap_ip[16], sta_ip[16];
  ip_string(s_ap, ap_ip, sizeof(ap_ip));
  ip_string(s_sta, sta_ip, sizeof(sta_ip));
  cJSON *root = cJSON_CreateObject();
  if (root == NULL)
    return ESP_ERR_NO_MEM;
  cJSON *ap = cJSON_AddObjectToObject(root, "ap");
  cJSON *sta = cJSON_AddObjectToObject(root, "sta");
  if (ap == NULL || sta == NULL) {
    cJSON_Delete(root);
    return ESP_ERR_NO_MEM;
  }
  cJSON_AddStringToObject(root, "device_id", s_device_id);
  cJSON_AddBoolToObject(root, "pending", pending);
  cJSON_AddStringToObject(root, "last_apply_error", esp_err_to_name(error));
  cJSON_AddStringToObject(ap, "ssid", config.ap_ssid);
  cJSON_AddStringToObject(ap, "ip", ap_ip);
  cJSON_AddBoolToObject(ap, "password_set", config.ap_password[0] != 0);
  cJSON_AddBoolToObject(sta, "enabled", config.sta_enabled);
  cJSON_AddBoolToObject(sta, "connected", connected);
  cJSON_AddStringToObject(sta, "ssid", config.sta_ssid);
  cJSON_AddStringToObject(sta, "ip", connected ? sta_ip : "0.0.0.0");
  cJSON_AddBoolToObject(sta, "password_set", config.sta_password[0] != 0);
  *result = root;
  return ESP_OK;
}

static bool update_text(const cJSON *obj, const char *key, char *dest, size_t capacity) {
  const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
  if (item == NULL)
    return true;
  if (!cJSON_IsString(item) || strlen(item->valuestring) >= capacity)
    return false;
  strcpy(dest, item->valuestring);
  return true;
}

esp_err_t magiclink_network_set(const cJSON *body) {
  if (!cJSON_IsObject(body) || s_lock == NULL)
    return ESP_ERR_INVALID_ARG;
  const cJSON *ap = cJSON_GetObjectItemCaseSensitive(body, "ap");
  const cJSON *sta = cJSON_GetObjectItemCaseSensitive(body, "sta");
  if ((ap == NULL && sta == NULL) || (ap && !cJSON_IsObject(ap)) || (sta && !cJSON_IsObject(sta)))
    return ESP_ERR_INVALID_ARG;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  if (s_pending_valid || s_applying || s_scanning) {
    xSemaphoreGive(s_lock);
    return ESP_ERR_INVALID_STATE;
  }
  network_config_t config = s_config;
  bool valid = true;
  if (ap)
    valid = update_text(ap, "ssid", config.ap_ssid, sizeof(config.ap_ssid)) &&
            update_text(ap, "password", config.ap_password, sizeof(config.ap_password));
  if (sta) {
    const cJSON *enabled = cJSON_GetObjectItemCaseSensitive(sta, "enabled");
    const cJSON *forget = cJSON_GetObjectItemCaseSensitive(sta, "forget");
    if ((enabled && !cJSON_IsBool(enabled)) || (forget && !cJSON_IsBool(forget)))
      valid = false;
    if (cJSON_IsTrue(forget)) {
      config.sta_enabled = false;
      memset(config.sta_ssid, 0, sizeof(config.sta_ssid));
      memset(config.sta_password, 0, sizeof(config.sta_password));
    } else {
      valid = valid && update_text(sta, "ssid", config.sta_ssid, sizeof(config.sta_ssid)) &&
              update_text(sta, "password", config.sta_password, sizeof(config.sta_password));
      if (enabled)
        config.sta_enabled = cJSON_IsTrue(enabled);
    }
  }
  if (!valid || !config_valid(&config)) {
    xSemaphoreGive(s_lock);
    return ESP_ERR_INVALID_ARG;
  }
  s_pending = config;
  s_pending_valid = true;
  xSemaphoreGive(s_lock);
  xTaskNotify(s_worker, APPLY_BIT, eSetBits);
  return ESP_OK;
}

esp_err_t magiclink_network_restore_defaults(void) {
  if (s_lock == NULL)
    return ESP_ERR_INVALID_STATE;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  if (s_pending_valid || s_applying || s_scanning) {
    xSemaphoreGive(s_lock);
    return ESP_ERR_INVALID_STATE;
  }
  defaults(&s_pending);
  s_pending_valid = true;
  xSemaphoreGive(s_lock);
  xTaskNotify(s_worker, APPLY_BIT, eSetBits);
  return ESP_OK;
}

esp_err_t magiclink_network_scan(cJSON **result) {
  if (result == NULL || s_lock == NULL)
    return ESP_ERR_INVALID_ARG;
  *result = NULL;
  xSemaphoreTake(s_lock, portMAX_DELAY);
  if (s_pending_valid || s_applying || s_scanning || s_connecting) {
    xSemaphoreGive(s_lock);
    return ESP_ERR_INVALID_STATE;
  }
  s_scanning = true;
  xSemaphoreGive(s_lock);
  wifi_scan_config_t scan = {.show_hidden = false};
  esp_err_t err = esp_wifi_scan_start(&scan, true);
  wifi_ap_record_t *records = NULL;
  uint16_t count = MAX_SCAN_RESULTS;
  if (err == ESP_OK) {
    records = calloc(MAX_SCAN_RESULTS, sizeof(*records));
    err = records ? esp_wifi_scan_get_ap_records(&count, records) : ESP_ERR_NO_MEM;
    if (!records)
      esp_wifi_clear_ap_list();
  }
  cJSON *root = NULL;
  if (err == ESP_OK) {
    root = cJSON_CreateObject();
    cJSON *networks = root ? cJSON_AddArrayToObject(root, "networks") : NULL;
    if (!networks)
      err = ESP_ERR_NO_MEM;
    for (uint16_t i = 0; err == ESP_OK && i < count; ++i) {
      cJSON *item = cJSON_CreateObject();
      if (!item) {
        err = ESP_ERR_NO_MEM;
        break;
      }
      char ssid[33];
      memcpy(ssid, records[i].ssid, 32);
      ssid[32] = 0;
      cJSON_AddStringToObject(item, "ssid", ssid);
      cJSON_AddNumberToObject(item, "rssi", records[i].rssi);
      cJSON_AddNumberToObject(item, "channel", records[i].primary);
      cJSON_AddNumberToObject(item, "authmode", records[i].authmode);
      cJSON_AddItemToArray(networks, item);
    }
  }
  free(records);
  xSemaphoreTake(s_lock, portMAX_DELAY);
  s_scanning = false;
  xSemaphoreGive(s_lock);
  if (err != ESP_OK) {
    cJSON_Delete(root);
    return err;
  }
  *result = root;
  return ESP_OK;
}

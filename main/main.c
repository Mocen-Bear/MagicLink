#include "esp_log.h"
#include "mdns.h"
#include "magiclink_debug.h"
#include "magiclink_network.h"
#include "magiclink_ota.h"
#include "magiclink_services.h"
#include "magiclink_web.h"
#include "nvs_flash.h"

void app_main(void) {
  ESP_ERROR_CHECK(magiclink_ota_boot_guard());
  /* Never erase saved Wi-Fi credentials implicitly on an NVS error. */
  ESP_ERROR_CHECK(nvs_flash_init());
  ESP_ERROR_CHECK(magiclink_network_init());
  /* SoftAP discovery: every client connected to this board's hotspot can open
   * http://magiclink.local/ (Apple/Android/Windows/Linux all resolve .local). */
  esp_err_t mdns_err = mdns_init();
  if (mdns_err == ESP_OK) {
    mdns_err = mdns_hostname_set("magiclink");
    if (mdns_err == ESP_OK)
      mdns_instance_name_set("MagicLink");
    ESP_LOGI("magiclink", "mDNS hostname magiclink.local ready (%s)", esp_err_to_name(mdns_err));
  } else {
    ESP_LOGW("magiclink", "mDNS init failed: %s", esp_err_to_name(mdns_err));
  }
  ESP_ERROR_CHECK(magiclink_debug_init());
  const magiclink_network_ops_t network = {
      .get = magiclink_network_get,
      .scan = magiclink_network_scan,
      .set = magiclink_network_set,
  };
  ESP_ERROR_CHECK(magiclink_services_start(&network));
  ESP_ERROR_CHECK(magiclink_web_register(magiclink_services_httpd()));
  ESP_ERROR_CHECK(magiclink_ota_ready(magiclink_services_httpd()));
  ESP_LOGI("magiclink", "HTTP/WS port 80 ready; hardware pins require explicit configuration");
}

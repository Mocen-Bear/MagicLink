#include "esp_log.h"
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

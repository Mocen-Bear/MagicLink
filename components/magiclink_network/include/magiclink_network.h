#pragma once

#include "cJSON.h"
#include "esp_err.h"

/* Call after nvs_flash_init(). Returned JSON belongs to the caller. */
esp_err_t magiclink_network_init(void);
esp_err_t magiclink_network_get(cJSON **result);
esp_err_t magiclink_network_scan(cJSON **result);
/* Validates and queues a change. Application is deferred so HTTP can reply. */
esp_err_t magiclink_network_set(const cJSON *body);
esp_err_t magiclink_network_restore_defaults(void);

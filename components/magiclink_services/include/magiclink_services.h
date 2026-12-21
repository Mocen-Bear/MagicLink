#pragma once
#include "cJSON.h"
#include "esp_err.h"

typedef struct {
  esp_err_t (*get)(cJSON **result);
  esp_err_t (*scan)(cJSON **result);
  esp_err_t (*set)(const cJSON *body);
} magiclink_network_ops_t;

esp_err_t magiclink_services_start(const magiclink_network_ops_t *ops);

#include "esp_http_server.h"
httpd_handle_t magiclink_services_httpd(void);

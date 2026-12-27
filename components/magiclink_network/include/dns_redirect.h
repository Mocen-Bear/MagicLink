#pragma once

#include "esp_err.h"
#include "esp_netif.h"

/* Start a tiny DNS responder on UDP/53 that answers MAGICLINK_DNS_HOST with the
 * SoftAP's IP. Also points the SoftAP DHCP server's DNS option at the board so
 * connected clients use it automatically. Safe to call once after AP start. */
void magiclink_dns_server_start(esp_netif_t *ap_netif);

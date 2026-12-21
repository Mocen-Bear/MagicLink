idf_component_register(SRCS "magiclink_services.c" "magiclink_dedup.c" INCLUDE_DIRS "include" REQUIRES esp_http_server cjson magiclink_debug esp_timer esp_driver_uart esp_driver_gpio mbedtls)


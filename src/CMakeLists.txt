idf_component_register(SRCS "main.c" "network.c" "profile.c" "opto.c"
                       INCLUDE_DIRS "." EMBED_FILES "status.html"
                       REQUIRES esp_driver_uart esp_wifi esp_netif esp_event esp_timer
                                esp_http_server esp_app_format mqtt nvs_flash mbedtls)

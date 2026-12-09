# Wi-Fi en modo estación y punto de acceso, portal web de configuración
# y credenciales guardadas en SPIFFS.
idf_component_register(SRCS "wifi_sta_conection.c"
                            "wifi_softap_conection.c"
                            "wifi_config_storage.c"
                            "web_server.c"
                    INCLUDE_DIRS "include"
                    REQUIRES esp_http_server esp_event
                    PRIV_REQUIRES esp_wifi esp_netif spiffs nvs_flash)

# ThingsBoard (MQTT: telemetría, atributos y RPC), OTA y SNTP.
# Van en el mismo componente porque se llaman entre sí.
idf_component_register(SRCS "thingsboard_client.c"
                            "ota_manager.c"
                            "sntp_service.c"
                    INCLUDE_DIRS "include"
                    REQUIRES app_state
                    PRIV_REQUIRES actuators esp_wifi esp_timer esp_http_client app_update esp_pm esp_netif)

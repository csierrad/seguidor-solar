# Aplicación: solo el arranque. El resto del código está en components/
# (app_state, connectivity, cloud, sensors, actuators, tracker; más adelante display).
idf_component_register(SRCS "main.c"
                    INCLUDE_DIRS "."
                    PRIV_REQUIRES app_state connectivity cloud sensors actuators tracker
                                  nvs_flash esp_netif esp_event esp_pm)

spiffs_create_partition_image(storage ../spiffs_data FLASH_IN_PROJECT)

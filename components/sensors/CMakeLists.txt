# Lectura de las 4 LDR y de los 2 paneles solares por ADC1 (calibrado, filtrado).
idf_component_register(SRCS "sensors.c"
                    INCLUDE_DIRS "include"
                    PRIV_REQUIRES app_state esp_adc freertos log)

# Servos SG90 de azimut y elevación (PWM LEDC a 50 Hz).
idf_component_register(SRCS "servo.c"
                    INCLUDE_DIRS "include"
                    PRIV_REQUIRES app_state esp_driver_ledc esp_pm freertos log nvs_flash)

# Algoritmo de seguimiento solar en dos ejes y gestión de modos.
idf_component_register(SRCS "tracker.c"
                    INCLUDE_DIRS "include"
                    PRIV_REQUIRES app_state actuators cloud freertos log)

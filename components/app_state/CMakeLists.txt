# Estado compartido del sistema (lecturas, ángulos, modo) protegido con mutex.
idf_component_register(SRCS "system_state.c"
                    INCLUDE_DIRS "include")

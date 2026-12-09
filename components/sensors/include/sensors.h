/*
 * sensors.h
 *
 * Lectura de las 4 LDR (esquinas del panel) y de la tensión de los 2 paneles
 * solares (móvil y fijo) por ADC1, con calibración a mV, sobremuestreo y media
 * móvil. Los resultados se publican en system_state.
 *
 * Conexión esperada:
 *  - LDR: 3V3 -> LDR -> pin ADC -> 10 kOhm -> GND  (más luz = más tensión).
 *  - Panel: carga R_LOAD en paralelo con el panel y divisor R_TOP/R_BOTTOM
 *    hacia el pin ADC (GND del panel común con el ESP32).
 */
#ifndef SENSORS_H
#define SENSORS_H

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Inicializa ADC1, los 6 canales y la calibración. */
esp_err_t sensors_init(void);

/** Inicializa (si hace falta) y arranca la tarea de muestreo. */
esp_err_t start_sensors_task(void);

#ifdef __cplusplus
}
#endif

#endif /* SENSORS_H */

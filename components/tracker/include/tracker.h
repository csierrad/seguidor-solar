/*
 * tracker.h
 *
 * Seguimiento del sol en dos ejes a partir de las 4 LDR:
 *   error azimut    = (SI + II) - (SD + ID)   (> 0: más luz a la izquierda)
 *   error elevación = (SI + SD) - (II + ID)   (> 0: más luz arriba)
 * Si un error supera la zona muerta, el servo de ese eje gira un paso
 * proporcional al error hacia el lado con más luz.
 *
 * Modos (system_state):
 *   AUTO   -> sigue la luz; si es de noche durante un rato, pasa a PARKED.
 *   MANUAL -> no hace nada (los ángulos los fija ThingsBoard).
 *   PARKED -> lleva el panel a la posición de aparcado; si se aparcó por la
 *             noche, vuelve a AUTO cuando hay luz de nuevo.
 */
#ifndef TRACKER_H
#define TRACKER_H

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Arranca la tarea de seguimiento. Requiere servo_init() y los sensores en marcha. */
esp_err_t start_tracker_task(void);

#ifdef __cplusplus
}
#endif

#endif /* TRACKER_H */

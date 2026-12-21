/*
 * tracker.h
 *
 * Seguimiento del sol en dos ejes a partir de las 4 LDR:
 *   error azimut    = (SI + II) - (SD + ID)   (> 0: más luz a la izquierda)
 *   error elevación = (SI + SD) - (II + ID)   (> 0: más luz arriba)
 * Cada error se compara con la luz media de un lado (en %). Si alguno supera
 * el margen, se mueve SOLO el eje con mayor diferencia relativa, un paso
 * proporcional al error hacia el lado con más luz. Cuando el otro eje pasa a
 * tener más diferencia, se cambia de eje. Si los dos están dentro del margen
 * (con histéresis: se para por debajo de la mitad), el panel no se mueve.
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

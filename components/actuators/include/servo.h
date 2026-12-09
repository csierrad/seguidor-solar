/*
 * servo.h
 *
 * Driver de los dos servos SG90 del seguidor (azimut en la base y elevación
 * en el soporte). Se fija un ángulo objetivo y una tarea mueve el servo hacia
 * él a velocidad limitada, respetando los límites de cada eje configurados en
 * menuconfig. Los ángulos actuales se publican en system_state.
 */
#ifndef SERVO_H
#define SERVO_H

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SERVO_AXIS_AZ = 0,   /* Azimut: izquierda/derecha (base) */
    SERVO_AXIS_EL,       /* Elevación: arriba/abajo (soporte) */
    SERVO_AXIS_COUNT
} servo_axis_t;

/**
 * @brief Configura LEDC, coloca los servos en la posición inicial
 *        (la de aparcado) y arranca la tarea de movimiento.
 */
esp_err_t servo_init(void);

/** Fija el ángulo objetivo de un eje (se recorta a sus límites). */
esp_err_t servo_set_target(servo_axis_t axis, float deg);

/** Fija los dos objetivos a la vez. */
esp_err_t servo_set_targets(float az_deg, float el_deg);

/** Suma "delta" grados al objetivo actual de un eje. */
esp_err_t servo_step(servo_axis_t axis, float delta_deg);

/** Ángulo actual (el que se está enviando al servo). */
float servo_get_angle(servo_axis_t axis);

/** Ángulo objetivo. */
float servo_get_target(servo_axis_t axis);

/** true si algún eje no ha llegado a su objetivo. */
bool servo_is_moving(void);

/** Límites del eje en grados. */
void servo_get_limits(servo_axis_t axis, float *min_deg, float *max_deg);

/**
 * @brief Barrido de prueba: cada eje de mínimo a máximo y al centro.
 *        Bloquea hasta terminar (varios segundos).
 */
void servo_sweep_test(void);

#ifdef __cplusplus
}
#endif

#endif /* SERVO_H */

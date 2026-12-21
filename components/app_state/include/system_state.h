/*
 * system_state.h
 *
 * Estado compartido del seguidor solar. Lo escriben las tareas de sensores y
 * de seguimiento, y lo leen ThingsBoard y la pantalla. Todo el acceso pasa por
 * un mutex: las demás tareas trabajan siempre con una copia.
 */
#ifndef SYSTEM_STATE_H
#define SYSTEM_STATE_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Índices de las LDR (superior/inferior, izquierda/derecha) */
typedef enum {
    LDR_SI = 0,
    LDR_SD,
    LDR_II,
    LDR_ID,
    LDR_COUNT
} ldr_index_t;

typedef enum {
    TRACKER_MODE_AUTO = 0,   /* Sigue la luz con las LDR */
    TRACKER_MODE_MANUAL,     /* Ángulos fijados desde ThingsBoard */
    TRACKER_MODE_PARKED,     /* Aparcado (noche, OTA o comando park) */
} tracker_mode_t;

typedef struct {
    /* Sensores (fase 2) */
    int   ldr_mv[LDR_COUNT];    /* Tensión filtrada de cada LDR (mV en el pin) */
    float v_movil;              /* Tensión real del panel móvil (V) */
    float v_fijo;               /* Tensión real del panel fijo (V) */
    float p_movil_mw;           /* Potencia del panel móvil (mW) */
    float p_fijo_mw;            /* Potencia del panel fijo (mW) */
    float ganancia_pct;         /* (P móvil - P fijo) / P fijo * 100 */
    bool  sensors_valid;        /* true cuando hay al menos una lectura */

    /* Seguimiento (fases 3 y 4) */
    float az_deg;               /* Ángulo actual del servo de azimut */
    float el_deg;               /* Ángulo actual del servo de elevación */
    tracker_mode_t mode;
    int   err_az_mv;            /* (SI + II) - (SD + ID) */
    int   err_el_mv;            /* (SI + SD) - (II + ID) */

    /* Parámetros ajustables desde ThingsBoard */
    int margin_pct;             /* Margen de parada del seguimiento (% de la luz media) */
    int max_step_deg;
} system_state_t;

/** Crea el mutex y carga los valores por defecto de Kconfig. Llamar una vez al arrancar. */
esp_err_t system_state_init(void);

/** Copia el estado completo en *out. */
void system_state_get(system_state_t *out);

/** Actualiza las lecturas de sensores (lo usará la tarea de sensores). */
void system_state_set_sensors(const int ldr_mv[LDR_COUNT],
                              float v_movil, float v_fijo,
                              float p_movil_mw, float p_fijo_mw, float ganancia_pct);

/** Actualiza los ángulos actuales de los servos. */
void system_state_set_angles(float az_deg, float el_deg);

/** Errores de seguimiento calculados por el tracker (para telemetría). */
void system_state_set_tracker_errors(int err_az_mv, int err_el_mv);

void system_state_set_mode(tracker_mode_t mode);
tracker_mode_t system_state_get_mode(void);

/** margin_pct: 1-50 (otro valor se ignora). max_step_deg >= 1 (otro valor se ignora). */
void system_state_set_tracker_params(int margin_pct, int max_step_deg);

/** "auto", "manual" o "parked". */
const char *tracker_mode_to_str(tracker_mode_t mode);

/** Acepta "auto", "manual", "park"/"parked". Devuelve false si no lo reconoce. */
bool tracker_mode_from_str(const char *str, tracker_mode_t *out);

#ifdef __cplusplus
}
#endif

#endif /* SYSTEM_STATE_H */

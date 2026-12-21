/*
 * tracker.c
 */
#include <stdbool.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "sdkconfig.h"

#include "tracker.h"
#include "system_state.h"
#include "servo.h"
#include "ota_manager.h"

static const char *TAG = "TRACKER";

#define MIN_STEP_DEG   0.5f    /* Pasos más pequeños no los nota un SG90 */

#if CONFIG_TRACKER_AZ_REVERSE
#define AZ_SIGN (-1.0f)
#else
#define AZ_SIGN (1.0f)
#endif

#if CONFIG_TRACKER_EL_REVERSE
#define EL_SIGN (-1.0f)
#else
#define EL_SIGN (1.0f)
#endif

/* Estado de la histéresis de cada eje: un eje pasa a "fuera de margen" cuando
 * su diferencia relativa supera el margen y vuelve a estar "centrado" cuando
 * baja de la mitad del margen. */
static bool s_az_correcting = false;
static bool s_el_correcting = false;

/* Diferencia entre lados en % de la luz media de un lado.
 * total = suma de las 4 LDR; cada lado (2 LDR) tiene de media total / 2.
 * Ej.: izq 1100 mV, der 900 mV -> 200 / 1000 = 20 %. */
static float rel_error_pct(int err_mv, int total_mv)
{
    if (total_mv <= 0) {
        return 0.0f;
    }
    return 200.0f * (float)abs(err_mv) / (float)total_mv;
}

/* Actualiza la histéresis de un eje. Devuelve true si hay que corregirlo. */
static bool axis_out_of_margin(float err_pct, int margin_pct, bool *correcting)
{
    if (*correcting) {
        if (err_pct < (float)margin_pct / 2.0f) {
            *correcting = false;
        }
    } else if (err_pct > (float)margin_pct) {
        *correcting = true;
    }
    return *correcting;
}

/* Paso proporcional al error en mV, limitado entre MIN_STEP_DEG y max_step_deg. */
static float axis_step(int err_mv, int max_step_deg)
{
    float step = (float)err_mv / 1000.0f * CONFIG_TRACKER_GAIN_DEG_PER_V;
    if (step > max_step_deg) {
        step = max_step_deg;
    } else if (step < -max_step_deg) {
        step = -max_step_deg;
    }
    if (step > 0 && step < MIN_STEP_DEG) {
        step = MIN_STEP_DEG;
    } else if (step < 0 && step > -MIN_STEP_DEG) {
        step = -MIN_STEP_DEG;
    }
    return step;
}

/* true si el eje está en un tope y el paso lo empujaría más allá */
static bool axis_blocked(servo_axis_t axis, float step)
{
    float min, max;
    servo_get_limits(axis, &min, &max);
    float pos = servo_get_target(axis);
    return (step > 0 && pos >= max) || (step < 0 && pos <= min);
}

static void go_to_park(void)
{
    servo_set_targets(CONFIG_TRACKER_PARK_AZ_DEG, CONFIG_TRACKER_PARK_EL_DEG);
}

static void tracker_task(void *arg)
{
    const TickType_t period = pdMS_TO_TICKS(CONFIG_TRACKER_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();

    tracker_mode_t prev_mode = system_state_get_mode();
    bool parked_by_night = false;
    TickType_t dark_since = 0, light_since = 0;
    bool was_dark = false, was_light = false;
    TickType_t last_move = xTaskGetTickCount();
    TickType_t last_log = 0;

    ESP_LOGI(TAG, "Seguimiento iniciado (margen %d %%, un eje cada vez, paso máx. %d grados, ganancia %d grados/V)",
             CONFIG_TRACKER_MARGIN_PCT, CONFIG_TRACKER_MAX_STEP_DEG, CONFIG_TRACKER_GAIN_DEG_PER_V);

    while (1) {
        vTaskDelayUntil(&last_wake, period);
        TickType_t now = xTaskGetTickCount();

        system_state_t st;
        system_state_get(&st);
        if (!st.sensors_valid) {
            continue;
        }

        /* --- Errores entre lados --- */
        int left   = st.ldr_mv[LDR_SI] + st.ldr_mv[LDR_II];
        int right  = st.ldr_mv[LDR_SD] + st.ldr_mv[LDR_ID];
        int top    = st.ldr_mv[LDR_SI] + st.ldr_mv[LDR_SD];
        int bottom = st.ldr_mv[LDR_II] + st.ldr_mv[LDR_ID];
        int err_az = left - right;
        int err_el = top - bottom;
        int total  = left + right;
        int avg    = total / 4;
        float pct_az = rel_error_pct(err_az, total);
        float pct_el = rel_error_pct(err_el, total);
        system_state_set_tracker_errors(err_az, err_el);

        /* --- Detección de noche / día (con retardo para no reaccionar a una nube) --- */
        bool dark = avg < CONFIG_TRACKER_NIGHT_THRESHOLD_MV;
        bool light = avg > CONFIG_TRACKER_NIGHT_THRESHOLD_MV * 3 / 2;   /* histéresis */
        if (dark && !was_dark) {
            dark_since = now;
        }
        if (light && !was_light) {
            light_since = now;
        }
        was_dark = dark;
        was_light = light;

        tracker_mode_t mode = st.mode;

        if (mode == TRACKER_MODE_AUTO && dark &&
            (now - dark_since) >= pdMS_TO_TICKS(CONFIG_TRACKER_NIGHT_DELAY_S * 1000)) {
            ESP_LOGI(TAG, "Poca luz durante %d s: aparcando el panel", CONFIG_TRACKER_NIGHT_DELAY_S);
            system_state_set_mode(TRACKER_MODE_PARKED);
            parked_by_night = true;
            mode = TRACKER_MODE_PARKED;
        } else if (mode == TRACKER_MODE_PARKED && parked_by_night && light &&
                   (now - light_since) >= pdMS_TO_TICKS(CONFIG_TRACKER_WAKE_DELAY_S * 1000)) {
            ESP_LOGI(TAG, "Vuelve a haber luz: reanudando el seguimiento");
            system_state_set_mode(TRACKER_MODE_AUTO);
            parked_by_night = false;
            mode = TRACKER_MODE_AUTO;
        }

        /* --- Cambios de modo --- */
        if (mode != prev_mode) {
            if (mode == TRACKER_MODE_PARKED) {
                go_to_park();
            } else {
                parked_by_night = false;   /* El usuario ha cambiado de modo a mano */
            }
            s_az_correcting = false;
            s_el_correcting = false;
            last_move = now;
            prev_mode = mode;
        }

#if CONFIG_TRACKER_LOG_PERIOD_MS > 0
        if ((now - last_log) >= pdMS_TO_TICKS(CONFIG_TRACKER_LOG_PERIOD_MS)) {
            last_log = now;
            ESP_LOGI(TAG, "[%s] err_az=%+5d mV (%4.1f %%) err_el=%+5d mV (%4.1f %%) | margen %d %% | luz media %4d mV | az=%.1f el=%.1f",
                     tracker_mode_to_str(mode), err_az, pct_az, err_el, pct_el, st.margin_pct, avg,
                     servo_get_angle(SERVO_AXIS_AZ), servo_get_angle(SERVO_AXIS_EL));
        }
#else
        (void)last_log;
#endif

        if (mode != TRACKER_MODE_AUTO || ota_manager_is_running()) {
            continue;
        }

        /* --- Esperar a que el panel esté quieto y los filtros se hayan renovado --- */
        if (servo_is_moving()) {
            last_move = now;
            continue;
        }
        if ((now - last_move) < pdMS_TO_TICKS(CONFIG_TRACKER_SETTLE_MS)) {
            continue;
        }

        /* --- Corrección de un solo eje por ciclo ---
         * 1. Cada eje decide, con su histéresis, si está fuera del margen.
         * 2. De los que están fuera, se mueve solo el de mayor diferencia
         *    relativa. Cuando el otro pase a ser mayor, se cambia de eje.
         * 3. Si los dos están dentro del margen, el panel se queda quieto. */
        bool az_out = axis_out_of_margin(pct_az, st.margin_pct, &s_az_correcting);
        bool el_out = axis_out_of_margin(pct_el, st.margin_pct, &s_el_correcting);

        float step_az = az_out ? AZ_SIGN * axis_step(err_az, st.max_step_deg) : 0.0f;
        float step_el = el_out ? EL_SIGN * axis_step(err_el, st.max_step_deg) : 0.0f;

        /* En un tope no tiene sentido seguir "corrigiendo" ese eje */
        if (step_az != 0.0f && axis_blocked(SERVO_AXIS_AZ, step_az)) {
            step_az = 0.0f;
        }
        if (step_el != 0.0f && axis_blocked(SERVO_AXIS_EL, step_el)) {
            step_el = 0.0f;
        }

        if (step_az != 0.0f && step_el != 0.0f) {
            if (pct_az >= pct_el) {
                step_el = 0.0f;
            } else {
                step_az = 0.0f;
            }
        }

        if (step_az != 0.0f) {
            servo_step(SERVO_AXIS_AZ, step_az);
            ESP_LOGD(TAG, "Paso az %+.1f (%.1f %% > el %.1f %%)", step_az, pct_az, pct_el);
            last_move = now;
        } else if (step_el != 0.0f) {
            servo_step(SERVO_AXIS_EL, step_el);
            ESP_LOGD(TAG, "Paso el %+.1f (%.1f %% > az %.1f %%)", step_el, pct_el, pct_az);
            last_move = now;
        }
    }
}

esp_err_t start_tracker_task(void)
{
    if (xTaskCreate(tracker_task, "tracker_task", 4096, NULL, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "No se pudo crear la tarea de seguimiento");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

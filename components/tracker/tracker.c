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

/* Estado de la histéresis de cada eje: se empieza a corregir al pasar la zona
 * muerta y se deja de corregir al bajar de la mitad. */
static bool s_az_correcting = false;
static bool s_el_correcting = false;

/* Calcula el paso de un eje. Devuelve 0 si no hay que moverlo. */
static float axis_step(int err_mv, int deadband_mv, int max_step_deg, bool *correcting)
{
    int abs_err = abs(err_mv);

    if (*correcting) {
        if (abs_err < deadband_mv / 2) {
            *correcting = false;
        }
    } else if (abs_err > deadband_mv) {
        *correcting = true;
    }
    if (!*correcting) {
        return 0.0f;
    }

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

    ESP_LOGI(TAG, "Seguimiento iniciado (zona muerta %d mV, paso máx. %d grados, ganancia %d grados/V)",
             CONFIG_TRACKER_DEADBAND_MV, CONFIG_TRACKER_MAX_STEP_DEG, CONFIG_TRACKER_GAIN_DEG_PER_V);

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
        int avg    = (left + right) / 4;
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
            ESP_LOGI(TAG, "[%s] err_az=%+5d err_el=%+5d mV | luz media %4d mV | az=%.1f el=%.1f",
                     tracker_mode_to_str(mode), err_az, err_el, avg,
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

        /* --- Corrección proporcional con zona muerta --- */
        float step_az = AZ_SIGN * axis_step(err_az, st.deadband_mv, st.max_step_deg, &s_az_correcting);
        float step_el = EL_SIGN * axis_step(err_el, st.deadband_mv, st.max_step_deg, &s_el_correcting);

        if (step_az != 0.0f || step_el != 0.0f) {
            float az_min, az_max, el_min, el_max;
            servo_get_limits(SERVO_AXIS_AZ, &az_min, &az_max);
            servo_get_limits(SERVO_AXIS_EL, &el_min, &el_max);
            float az = servo_get_target(SERVO_AXIS_AZ);
            float el = servo_get_target(SERVO_AXIS_EL);

            /* En un tope no tiene sentido seguir "corrigiendo" */
            if ((step_az > 0 && az >= az_max) || (step_az < 0 && az <= az_min)) {
                step_az = 0.0f;
            }
            if ((step_el > 0 && el >= el_max) || (step_el < 0 && el <= el_min)) {
                step_el = 0.0f;
            }

            if (step_az != 0.0f) {
                servo_step(SERVO_AXIS_AZ, step_az);
            }
            if (step_el != 0.0f) {
                servo_step(SERVO_AXIS_EL, step_el);
            }
            if (step_az != 0.0f || step_el != 0.0f) {
                ESP_LOGD(TAG, "Paso az %+.1f, el %+.1f", step_az, step_el);
                last_move = now;
            }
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

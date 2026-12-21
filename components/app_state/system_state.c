/*
 * system_state.c
 */
#include <string.h>
#include <strings.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "sdkconfig.h"

#include "system_state.h"

static const char *TAG = "SYSTEM_STATE";

static system_state_t s_state;
static SemaphoreHandle_t s_mutex = NULL;

#define LOCK()   xSemaphoreTake(s_mutex, portMAX_DELAY)
#define UNLOCK() xSemaphoreGive(s_mutex)

esp_err_t system_state_init(void)
{
    if (s_mutex != NULL) {
        return ESP_OK;
    }
    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        ESP_LOGE(TAG, "No se pudo crear el mutex del estado");
        return ESP_ERR_NO_MEM;
    }

    memset(&s_state, 0, sizeof(s_state));
    s_state.mode         = TRACKER_MODE_AUTO;
    s_state.az_deg       = CONFIG_TRACKER_PARK_AZ_DEG;
    s_state.el_deg       = CONFIG_TRACKER_PARK_EL_DEG;
    s_state.margin_pct   = CONFIG_TRACKER_MARGIN_PCT;
    s_state.max_step_deg = CONFIG_TRACKER_MAX_STEP_DEG;
    return ESP_OK;
}

void system_state_get(system_state_t *out)
{
    if (out == NULL || s_mutex == NULL) {
        return;
    }
    LOCK();
    *out = s_state;
    UNLOCK();
}

void system_state_set_sensors(const int ldr_mv[LDR_COUNT],
                              float v_movil, float v_fijo,
                              float p_movil_mw, float p_fijo_mw, float ganancia_pct)
{
    if (s_mutex == NULL) {
        return;
    }
    LOCK();
    memcpy(s_state.ldr_mv, ldr_mv, sizeof(s_state.ldr_mv));
    s_state.v_movil       = v_movil;
    s_state.v_fijo        = v_fijo;
    s_state.p_movil_mw    = p_movil_mw;
    s_state.p_fijo_mw     = p_fijo_mw;
    s_state.ganancia_pct  = ganancia_pct;
    s_state.sensors_valid = true;
    UNLOCK();
}

void system_state_set_angles(float az_deg, float el_deg)
{
    if (s_mutex == NULL) {
        return;
    }
    LOCK();
    s_state.az_deg = az_deg;
    s_state.el_deg = el_deg;
    UNLOCK();
}

void system_state_set_tracker_errors(int err_az_mv, int err_el_mv)
{
    if (s_mutex == NULL) {
        return;
    }
    LOCK();
    s_state.err_az_mv = err_az_mv;
    s_state.err_el_mv = err_el_mv;
    UNLOCK();
}

void system_state_set_mode(tracker_mode_t mode)
{
    if (s_mutex == NULL) {
        return;
    }
    LOCK();
    if (s_state.mode != mode) {
        ESP_LOGI(TAG, "Modo: %s -> %s", tracker_mode_to_str(s_state.mode), tracker_mode_to_str(mode));
        s_state.mode = mode;
    }
    UNLOCK();
}

tracker_mode_t system_state_get_mode(void)
{
    tracker_mode_t mode = TRACKER_MODE_AUTO;
    if (s_mutex == NULL) {
        return mode;
    }
    LOCK();
    mode = s_state.mode;
    UNLOCK();
    return mode;
}

void system_state_set_tracker_params(int margin_pct, int max_step_deg)
{
    if (s_mutex == NULL) {
        return;
    }
    LOCK();
    if (margin_pct >= 1 && margin_pct <= 50) {
        s_state.margin_pct = margin_pct;
    }
    if (max_step_deg >= 1) {
        s_state.max_step_deg = max_step_deg;
    }
    UNLOCK();
}

const char *tracker_mode_to_str(tracker_mode_t mode)
{
    switch (mode) {
        case TRACKER_MODE_AUTO:   return "auto";
        case TRACKER_MODE_MANUAL: return "manual";
        case TRACKER_MODE_PARKED: return "parked";
        default:                  return "unknown";
    }
}

bool tracker_mode_from_str(const char *str, tracker_mode_t *out)
{
    if (str == NULL || out == NULL) {
        return false;
    }
    /* "true"/"on"/"1" y "false"/"off"/"0" vienen de interruptores del dashboard */
    if (strcasecmp(str, "auto") == 0 || strcasecmp(str, "true") == 0 ||
        strcasecmp(str, "on") == 0 || strcmp(str, "1") == 0) {
        *out = TRACKER_MODE_AUTO;
    } else if (strcasecmp(str, "manual") == 0 || strcasecmp(str, "false") == 0 ||
               strcasecmp(str, "off") == 0 || strcmp(str, "0") == 0) {
        *out = TRACKER_MODE_MANUAL;
    } else if (strcasecmp(str, "park") == 0 || strcasecmp(str, "parked") == 0) {
        *out = TRACKER_MODE_PARKED;
    } else {
        return false;
    }
    return true;
}

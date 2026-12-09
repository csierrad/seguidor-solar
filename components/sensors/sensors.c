/*
 * sensors.c
 *
 * Basado en LDR_sensor_controler.c de la entrega6 (adc_oneshot + media móvil
 * protegida con mutex), ampliado a 6 canales con calibración en mV.
 */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "sdkconfig.h"

#include "sensors.h"
#include "system_state.h"

static const char *TAG = "SENSORS";

/* Orden de los canales: 4 LDR (mismo orden que ldr_index_t) + 2 paneles */
enum {
    CH_LDR_SI = 0,
    CH_LDR_SD,
    CH_LDR_II,
    CH_LDR_ID,
    CH_PANEL_MOVIL,
    CH_PANEL_FIJO,
    CH_COUNT
};

static const adc_channel_t s_channels[CH_COUNT] = {
    [CH_LDR_SI]      = (adc_channel_t)CONFIG_LDR_SI_ADC_CHANNEL,
    [CH_LDR_SD]      = (adc_channel_t)CONFIG_LDR_SD_ADC_CHANNEL,
    [CH_LDR_II]      = (adc_channel_t)CONFIG_LDR_II_ADC_CHANNEL,
    [CH_LDR_ID]      = (adc_channel_t)CONFIG_LDR_ID_ADC_CHANNEL,
    [CH_PANEL_MOVIL] = (adc_channel_t)CONFIG_PANEL_MOVIL_ADC_CHANNEL,
    [CH_PANEL_FIJO]  = (adc_channel_t)CONFIG_PANEL_FIJO_ADC_CHANNEL,
};

static const char *s_names[CH_COUNT] = {
    "LDR_SI", "LDR_SD", "LDR_II", "LDR_ID", "PANEL_MOVIL", "PANEL_FIJO"
};

#define ADC_ATTEN       ADC_ATTEN_DB_12     /* Rango ~0-3,1 V en el ESP32-S3 */
#define FILTER_WINDOW   CONFIG_SENSORS_FILTER_WINDOW

/* Factor del divisor: V_panel = V_pin * (R_TOP + R_BOTTOM) / R_BOTTOM */
#define PANEL_DIV_FACTOR ((float)(CONFIG_PANEL_DIV_R_TOP_OHM + CONFIG_PANEL_DIV_R_BOTTOM_OHM) / \
                          (float)CONFIG_PANEL_DIV_R_BOTTOM_OHM)

static adc_oneshot_unit_handle_t s_adc = NULL;
static adc_cali_handle_t s_cali = NULL;   /* NULL si no hay calibración en eFuse */

/* Media móvil por canal (ventana circular) */
static int s_window[CH_COUNT][FILTER_WINDOW];
static int s_win_sum[CH_COUNT];
static int s_win_idx = 0;
static int s_win_count = 0;

/* ------------------------------------------------------------------------- */

static bool init_calibration(void)
{
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cfg = {
        .unit_id = ADC_UNIT_1,
        .atten = ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cfg, &s_cali) == ESP_OK) {
        ESP_LOGI(TAG, "Calibración ADC: curve fitting");
        return true;
    }
#endif
#if ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    adc_cali_line_fitting_config_t lcfg = {
        .unit_id = ADC_UNIT_1,
        .atten = ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_line_fitting(&lcfg, &s_cali) == ESP_OK) {
        ESP_LOGI(TAG, "Calibración ADC: line fitting");
        return true;
    }
#endif
    ESP_LOGW(TAG, "Sin calibración ADC: se usará una conversión lineal aproximada");
    s_cali = NULL;
    return false;
}

/* Lee un canal N veces y devuelve la media en mV */
static int read_channel_mv(adc_channel_t ch)
{
    int sum = 0;
    int valid = 0;
    for (int i = 0; i < CONFIG_SENSORS_OVERSAMPLING; i++) {
        int raw = 0;
        if (adc_oneshot_read(s_adc, ch, &raw) == ESP_OK) {
            sum += raw;
            valid++;
        }
    }
    if (valid == 0) {
        return 0;
    }
    int raw_avg = sum / valid;

    int mv = 0;
    if (s_cali != NULL && adc_cali_raw_to_voltage(s_cali, raw_avg, &mv) == ESP_OK) {
        return mv;
    }
    /* Aproximación sin calibración: 12 bits -> ~3100 mV a 12 dB */
    return (raw_avg * 3100) / 4095;
}

static void filter_push(int ch, int mv)
{
    if (s_win_count == FILTER_WINDOW) {
        s_win_sum[ch] -= s_window[ch][s_win_idx];
    }
    s_window[ch][s_win_idx] = mv;
    s_win_sum[ch] += mv;
}

static int filter_value(int ch)
{
    return (s_win_count > 0) ? s_win_sum[ch] / s_win_count : 0;
}

/* ------------------------------------------------------------------------- */

esp_err_t sensors_init(void)
{
    if (s_adc != NULL) {
        return ESP_OK;
    }

    adc_oneshot_unit_init_cfg_t unit_cfg = {
        .unit_id = ADC_UNIT_1,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    esp_err_t err = adc_oneshot_new_unit(&unit_cfg, &s_adc);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo inicializar ADC1: %s", esp_err_to_name(err));
        return err;
    }

    adc_oneshot_chan_cfg_t ch_cfg = {
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .atten = ADC_ATTEN,
    };
    for (int i = 0; i < CH_COUNT; i++) {
        err = adc_oneshot_config_channel(s_adc, s_channels[i], &ch_cfg);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Error configurando %s (canal %d): %s",
                     s_names[i], s_channels[i], esp_err_to_name(err));
            return err;
        }
        int gpio = -1;
        adc_oneshot_channel_to_io(ADC_UNIT_1, s_channels[i], &gpio);
        ESP_LOGI(TAG, "%-11s -> ADC1 canal %d (GPIO %d)", s_names[i], s_channels[i], gpio);
    }

    init_calibration();

    memset(s_window, 0, sizeof(s_window));
    memset(s_win_sum, 0, sizeof(s_win_sum));
    s_win_idx = 0;
    s_win_count = 0;

    ESP_LOGI(TAG, "Divisor de paneles: x%.2f, carga %d ohm",
             PANEL_DIV_FACTOR, CONFIG_PANEL_LOAD_R_OHM);
    return ESP_OK;
}

static void sensors_task(void *arg)
{
    const TickType_t period = pdMS_TO_TICKS(CONFIG_SENSORS_SAMPLE_PERIOD_MS);
    TickType_t last_wake = xTaskGetTickCount();
    int64_t last_log_ms = 0;

    while (1) {
        /* 1. Leer los 6 canales y meterlos en la media móvil */
        for (int i = 0; i < CH_COUNT; i++) {
            filter_push(i, read_channel_mv(s_channels[i]));
        }
        s_win_idx = (s_win_idx + 1) % FILTER_WINDOW;
        if (s_win_count < FILTER_WINDOW) {
            s_win_count++;
        }

        /* 2. Valores filtrados */
        int ldr_mv[LDR_COUNT];
        ldr_mv[LDR_SI] = filter_value(CH_LDR_SI);
        ldr_mv[LDR_SD] = filter_value(CH_LDR_SD);
        ldr_mv[LDR_II] = filter_value(CH_LDR_II);
        ldr_mv[LDR_ID] = filter_value(CH_LDR_ID);

        float v_movil = filter_value(CH_PANEL_MOVIL) * PANEL_DIV_FACTOR / 1000.0f;
        float v_fijo  = filter_value(CH_PANEL_FIJO)  * PANEL_DIV_FACTOR / 1000.0f;

        /* 3. Potencia en la resistencia de carga: P = V^2 / R */
        float p_movil_mw = (v_movil * v_movil) / CONFIG_PANEL_LOAD_R_OHM * 1000.0f;
        float p_fijo_mw  = (v_fijo * v_fijo)   / CONFIG_PANEL_LOAD_R_OHM * 1000.0f;

        /* 4. Ganancia del panel móvil frente al fijo */
        float ganancia_pct = 0.0f;
        if (p_fijo_mw * 1000.0f >= CONFIG_SENSORS_MIN_P_FIJO_UW) {
            ganancia_pct = (p_movil_mw - p_fijo_mw) / p_fijo_mw * 100.0f;
        }

        system_state_set_sensors(ldr_mv, v_movil, v_fijo, p_movil_mw, p_fijo_mw, ganancia_pct);

#if CONFIG_SENSORS_LOG_PERIOD_MS > 0
        int64_t now_ms = (int64_t)pdTICKS_TO_MS(xTaskGetTickCount());
        if (now_ms - last_log_ms >= CONFIG_SENSORS_LOG_PERIOD_MS) {
            last_log_ms = now_ms;
            ESP_LOGI(TAG, "LDR SI=%4d SD=%4d II=%4d ID=%4d mV | movil %.2f V %.1f mW | fijo %.2f V %.1f mW | ganancia %+.1f %%",
                     ldr_mv[LDR_SI], ldr_mv[LDR_SD], ldr_mv[LDR_II], ldr_mv[LDR_ID],
                     v_movil, p_movil_mw, v_fijo, p_fijo_mw, ganancia_pct);
        }
#else
        (void)last_log_ms;
#endif

        vTaskDelayUntil(&last_wake, period);
    }
}

esp_err_t start_sensors_task(void)
{
    esp_err_t err = sensors_init();
    if (err != ESP_OK) {
        return err;
    }
    if (xTaskCreate(sensors_task, "sensors_task", 4096, NULL, 6, NULL) != pdPASS) {
        ESP_LOGE(TAG, "No se pudo crear la tarea de sensores");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

/*
 * servo.c
 *
 * - PWM con LEDC a 50 Hz y 14 bits, reloj XTAL (no cambia con el DFS de 40/160 MHz).
 * - Ángulo 0-180 grados -> pulso SERVO_MIN_PULSE_US..SERVO_MAX_PULSE_US.
 * - Tarea cada 20 ms que acerca el ángulo actual al objetivo a SERVO_SPEED_DEG_S.
 * - Ejes escalonados opcionales y corte del pulso en reposo.
 * - Mientras hay pulso se bloquea el light sleep (el LEDC se pararía).
 */
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_pm.h"
#include "driver/ledc.h"
#include "sdkconfig.h"

#include "servo.h"
#include "system_state.h"

static const char *TAG = "SERVO";

#define SERVO_FREQ_HZ      50
#define SERVO_PERIOD_US    (1000000 / SERVO_FREQ_HZ)
#define SERVO_RES          LEDC_TIMER_14_BIT
#define SERVO_RES_MAX      ((1 << 14) - 1)
#define SERVO_MODE         LEDC_LOW_SPEED_MODE
#define SERVO_TIMER        LEDC_TIMER_0
#define SERVO_TASK_MS      20
#define ANGLE_EPS          0.05f

typedef struct {
    const char     *name;
    int             gpio;
    ledc_channel_t  channel;
    float           min_deg;
    float           max_deg;
    bool            invert;
    float           current;     /* Ángulo lógico enviado al servo */
    float           target;      /* Ángulo lógico objetivo */
    bool            active;      /* true si hay pulso PWM */
    TickType_t      idle_since;  /* Momento en que llegó al objetivo */
} servo_t;

static servo_t s_servo[SERVO_AXIS_COUNT] = {
    [SERVO_AXIS_AZ] = {
        .name = "azimut", .gpio = CONFIG_SERVO_AZ_GPIO, .channel = LEDC_CHANNEL_0,
        .min_deg = CONFIG_SERVO_AZ_MIN_DEG, .max_deg = CONFIG_SERVO_AZ_MAX_DEG,
#if CONFIG_SERVO_AZ_INVERT
        .invert = true,
#endif
    },
    [SERVO_AXIS_EL] = {
        .name = "elevacion", .gpio = CONFIG_SERVO_EL_GPIO, .channel = LEDC_CHANNEL_1,
        .min_deg = CONFIG_SERVO_EL_MIN_DEG, .max_deg = CONFIG_SERVO_EL_MAX_DEG,
#if CONFIG_SERVO_EL_INVERT
        .invert = true,
#endif
    },
};

static SemaphoreHandle_t s_mutex = NULL;
static bool s_initialized = false;
#if CONFIG_PM_ENABLE
static esp_pm_lock_handle_t s_pm_lock = NULL;
static bool s_pm_locked = false;
#endif

/* ------------------------------------------------------------------------- */

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static uint32_t angle_to_duty(const servo_t *s, float logical_deg)
{
    float phys = s->invert ? (180.0f - logical_deg) : logical_deg;
    phys = clampf(phys, 0.0f, 180.0f);
    float us = CONFIG_SERVO_MIN_PULSE_US +
               (CONFIG_SERVO_MAX_PULSE_US - CONFIG_SERVO_MIN_PULSE_US) * phys / 180.0f;
    return (uint32_t)lroundf(us * SERVO_RES_MAX / SERVO_PERIOD_US);
}

static void write_pulse(servo_t *s)
{
    ledc_set_duty(SERVO_MODE, s->channel, angle_to_duty(s, s->current));
    ledc_update_duty(SERVO_MODE, s->channel);
    s->active = true;
}

static void release_pulse(servo_t *s)
{
    ledc_set_duty(SERVO_MODE, s->channel, 0);   /* Sin pulso: el SG90 deja de empujar */
    ledc_update_duty(SERVO_MODE, s->channel);
    s->active = false;
}

/* Bloquea el light sleep mientras algún servo tiene pulso */
static void update_pm_lock(void)
{
#if CONFIG_PM_ENABLE
    bool any_active = s_servo[SERVO_AXIS_AZ].active || s_servo[SERVO_AXIS_EL].active;
    if (s_pm_lock == NULL) {
        return;
    }
    if (any_active && !s_pm_locked) {
        esp_pm_lock_acquire(s_pm_lock);
        s_pm_locked = true;
    } else if (!any_active && s_pm_locked) {
        esp_pm_lock_release(s_pm_lock);
        s_pm_locked = false;
    }
#endif
}

static void publish_angles(void)
{
    system_state_set_angles(s_servo[SERVO_AXIS_AZ].current, s_servo[SERVO_AXIS_EL].current);
}

/* ------------------------------------------------------------------------- */

static void servo_task(void *arg)
{
    const float max_step = (float)CONFIG_SERVO_SPEED_DEG_S * SERVO_TASK_MS / 1000.0f;
    TickType_t last_wake = xTaskGetTickCount();

    while (1) {
        xSemaphoreTake(s_mutex, portMAX_DELAY);

        bool changed = false;
        for (int i = 0; i < SERVO_AXIS_COUNT; i++) {
            servo_t *s = &s_servo[i];
            float diff = s->target - s->current;

            if (fabsf(diff) > ANGLE_EPS) {
#if CONFIG_SERVO_STAGGER_AXES
                /* La elevación espera a que el azimut termine */
                if (i == SERVO_AXIS_EL &&
                    fabsf(s_servo[SERVO_AXIS_AZ].target - s_servo[SERVO_AXIS_AZ].current) > ANGLE_EPS) {
                    continue;
                }
#endif
                s->current += clampf(diff, -max_step, max_step);
                if (!s->active) {
                    s->active = true;
                    update_pm_lock();   /* Antes de generar el pulso */
                }
                write_pulse(s);
                s->idle_since = xTaskGetTickCount();
                changed = true;
            }
#if CONFIG_SERVO_RELEASE_WHEN_IDLE
            else if (s->active &&
                     (xTaskGetTickCount() - s->idle_since) >= pdMS_TO_TICKS(CONFIG_SERVO_RELEASE_DELAY_MS)) {
                release_pulse(s);
                update_pm_lock();
            }
#endif
        }

        xSemaphoreGive(s_mutex);

        if (changed) {
            publish_angles();
        }
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SERVO_TASK_MS));
    }
}

/* ------------------------------------------------------------------------- */

esp_err_t servo_init(void)
{
    if (s_initialized) {
        return ESP_OK;
    }

    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }

#if CONFIG_PM_ENABLE
    esp_err_t perr = esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "servo", &s_pm_lock);
    if (perr != ESP_OK) {
        ESP_LOGW(TAG, "No se pudo crear el lock de energía: %s", esp_err_to_name(perr));
        s_pm_lock = NULL;
    }
#endif

    ledc_timer_config_t timer_cfg = {
        .speed_mode = SERVO_MODE,
        .duty_resolution = SERVO_RES,
        .timer_num = SERVO_TIMER,
        .freq_hz = SERVO_FREQ_HZ,
        .clk_cfg = LEDC_USE_XTAL_CLK,
    };
    esp_err_t err = ledc_timer_config(&timer_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Error configurando el timer LEDC: %s", esp_err_to_name(err));
        return err;
    }

    /* Posición inicial: la de aparcado (no se sabe dónde estaba el servo) */
    s_servo[SERVO_AXIS_AZ].target = clampf(CONFIG_TRACKER_PARK_AZ_DEG,
                                           s_servo[SERVO_AXIS_AZ].min_deg, s_servo[SERVO_AXIS_AZ].max_deg);
    s_servo[SERVO_AXIS_EL].target = clampf(CONFIG_TRACKER_PARK_EL_DEG,
                                           s_servo[SERVO_AXIS_EL].min_deg, s_servo[SERVO_AXIS_EL].max_deg);

    for (int i = 0; i < SERVO_AXIS_COUNT; i++) {
        servo_t *s = &s_servo[i];
        s->current = s->target;

        ledc_channel_config_t ch_cfg = {
            .gpio_num = s->gpio,
            .speed_mode = SERVO_MODE,
            .channel = s->channel,
            .timer_sel = SERVO_TIMER,
            .duty = angle_to_duty(s, s->current),
            .hpoint = 0,
        };
        err = ledc_channel_config(&ch_cfg);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Error configurando el servo de %s (GPIO %d): %s",
                     s->name, s->gpio, esp_err_to_name(err));
            return err;
        }
        s->active = true;
        s->idle_since = xTaskGetTickCount();
        ESP_LOGI(TAG, "Servo %-9s GPIO %d, límites %.0f-%.0f grados%s, inicio %.0f",
                 s->name, s->gpio, s->min_deg, s->max_deg, s->invert ? " (invertido)" : "", s->current);
    }
    update_pm_lock();
    publish_angles();

    if (xTaskCreate(servo_task, "servo_task", 3072, NULL, 7, NULL) != pdPASS) {
        ESP_LOGE(TAG, "No se pudo crear la tarea de servos");
        return ESP_ERR_NO_MEM;
    }

    s_initialized = true;
    return ESP_OK;
}

esp_err_t servo_set_target(servo_axis_t axis, float deg)
{
    if (!s_initialized || axis >= SERVO_AXIS_COUNT) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    servo_t *s = &s_servo[axis];
    s->target = clampf(deg, s->min_deg, s->max_deg);
    xSemaphoreGive(s_mutex);
    return ESP_OK;
}

esp_err_t servo_set_targets(float az_deg, float el_deg)
{
    esp_err_t err = servo_set_target(SERVO_AXIS_AZ, az_deg);
    if (err == ESP_OK) {
        err = servo_set_target(SERVO_AXIS_EL, el_deg);
    }
    return err;
}

esp_err_t servo_step(servo_axis_t axis, float delta_deg)
{
    if (!s_initialized || axis >= SERVO_AXIS_COUNT) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    servo_t *s = &s_servo[axis];
    s->target = clampf(s->target + delta_deg, s->min_deg, s->max_deg);
    xSemaphoreGive(s_mutex);
    return ESP_OK;
}

float servo_get_angle(servo_axis_t axis)
{
    if (axis >= SERVO_AXIS_COUNT || s_mutex == NULL) {
        return 0.0f;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    float v = s_servo[axis].current;
    xSemaphoreGive(s_mutex);
    return v;
}

float servo_get_target(servo_axis_t axis)
{
    if (axis >= SERVO_AXIS_COUNT || s_mutex == NULL) {
        return 0.0f;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    float v = s_servo[axis].target;
    xSemaphoreGive(s_mutex);
    return v;
}

bool servo_is_moving(void)
{
    if (s_mutex == NULL) {
        return false;
    }
    bool moving = false;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    for (int i = 0; i < SERVO_AXIS_COUNT; i++) {
        if (fabsf(s_servo[i].target - s_servo[i].current) > ANGLE_EPS) {
            moving = true;
        }
    }
    xSemaphoreGive(s_mutex);
    return moving;
}

void servo_get_limits(servo_axis_t axis, float *min_deg, float *max_deg)
{
    if (axis >= SERVO_AXIS_COUNT) {
        return;
    }
    if (min_deg) {
        *min_deg = s_servo[axis].min_deg;
    }
    if (max_deg) {
        *max_deg = s_servo[axis].max_deg;
    }
}

static void wait_until_stopped(void)
{
    while (servo_is_moving()) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    vTaskDelay(pdMS_TO_TICKS(300));
}

void servo_sweep_test(void)
{
    if (!s_initialized) {
        return;
    }
    ESP_LOGI(TAG, "Barrido de prueba: inicio");
    for (int i = 0; i < SERVO_AXIS_COUNT; i++) {
        float lo, hi;
        servo_get_limits((servo_axis_t)i, &lo, &hi);
        ESP_LOGI(TAG, "  %s -> %.0f", s_servo[i].name, lo);
        servo_set_target((servo_axis_t)i, lo);
        wait_until_stopped();
        ESP_LOGI(TAG, "  %s -> %.0f", s_servo[i].name, hi);
        servo_set_target((servo_axis_t)i, hi);
        wait_until_stopped();
        ESP_LOGI(TAG, "  %s -> %.0f (centro)", s_servo[i].name, (lo + hi) / 2);
        servo_set_target((servo_axis_t)i, (lo + hi) / 2);
        wait_until_stopped();
    }
    ESP_LOGI(TAG, "Barrido de prueba: fin");
}

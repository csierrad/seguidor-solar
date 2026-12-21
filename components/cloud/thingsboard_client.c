/*
 * thingsboard_client.c
 *
 * Cliente MQTT de ThingsBoard del seguidor solar.
 *  - Telemetría periódica con el estado completo (system_state).
 *  - Atributos compartidos: periodo_envio_s, margen_pct, paso_max, fw_title, fw_version.
 *  - RPC con un dispatcher por nombre de método.
 *
 * Basado en el cliente de la entrega6 (OTA, atributos y ahorro de energía del Wi-Fi).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "mqtt_client.h"
#include "cJSON.h"

#include "thingsboard_client.h"
#include "system_state.h"
#include "ota_manager.h"
#include "servo.h"

static const char *TAG = "THINGSBOARD";

#define TB_SERVER CONFIG_THINGSBOARD_SERVER
#define TB_TOKEN  CONFIG_THINGSBOARD_ACCESS_TOKEN

#define TOPIC_TELEMETRY      "v1/devices/me/telemetry"
#define TOPIC_ATTRIBUTES     "v1/devices/me/attributes"
#define TOPIC_ATTR_REQUEST   "v1/devices/me/attributes/request/1"
#define TOPIC_ATTR_RESPONSE  "v1/devices/me/attributes/response/+"
#define TOPIC_RPC_REQUEST    "v1/devices/me/rpc/request/"
#define TOPIC_RPC_RESPONSE   "v1/devices/me/rpc/response/"

#define SEND_PERIOD_MIN_S 1
#define SEND_PERIOD_MAX_S 60

static esp_mqtt_client_handle_t mqtt_client = NULL;
static volatile bool mqtt_connected = false;
static volatile uint32_t g_periodo_envio_ms = CONFIG_TB_DEFAULT_SEND_PERIOD_S * 1000;

/* ------------------------------------------------------------------------- */
/* Utilidades                                                                 */
/* ------------------------------------------------------------------------- */

static void publish_json(const char *topic, cJSON *obj)
{
    if (!mqtt_connected || mqtt_client == NULL || obj == NULL) {
        return;
    }
    char *txt = cJSON_PrintUnformatted(obj);
    if (txt != NULL) {
        esp_mqtt_client_publish(mqtt_client, topic, txt, 0, 1, 0);
        ESP_LOGI(TAG, "-> %s: %s", topic, txt);
        cJSON_free(txt);
    }
}

/* Devuelve una copia terminada en '\0' de un buffer MQTT (hay que liberarla). */
static char *dup_mqtt_buffer(const char *data, int len)
{
    char *s = malloc(len + 1);
    if (s != NULL) {
        memcpy(s, data, len);
        s[len] = '\0';
    }
    return s;
}

/* Añade un número redondeado a "decimals" decimales (evita 3.2999999523 en ThingsBoard) */
static void add_rounded(cJSON *obj, const char *key, double value, int decimals)
{
    double f = pow(10.0, decimals);
    cJSON_AddNumberToObject(obj, key, round(value * f) / f);
}

/* Construye el JSON de telemetría con el estado actual del sistema. */
static cJSON *build_state_json(void)
{
    system_state_t st;
    system_state_get(&st);

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return NULL;
    }

    if (st.sensors_valid) {
        cJSON_AddNumberToObject(root, "ldr_si", st.ldr_mv[LDR_SI]);
        cJSON_AddNumberToObject(root, "ldr_sd", st.ldr_mv[LDR_SD]);
        cJSON_AddNumberToObject(root, "ldr_ii", st.ldr_mv[LDR_II]);
        cJSON_AddNumberToObject(root, "ldr_id", st.ldr_mv[LDR_ID]);
        add_rounded(root, "v_movil", st.v_movil, 2);
        add_rounded(root, "v_fijo", st.v_fijo, 2);
        add_rounded(root, "p_movil_mw", st.p_movil_mw, 2);
        add_rounded(root, "p_fijo_mw", st.p_fijo_mw, 2);
        add_rounded(root, "ganancia_pct", st.ganancia_pct, 1);
        cJSON_AddNumberToObject(root, "err_az", st.err_az_mv);
        cJSON_AddNumberToObject(root, "err_el", st.err_el_mv);
    }
    add_rounded(root, "az_deg", st.az_deg, 1);
    add_rounded(root, "el_deg", st.el_deg, 1);
    cJSON_AddStringToObject(root, "modo", tracker_mode_to_str(st.mode));

    /* Diagnóstico */
    wifi_ap_record_t ap;
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        cJSON_AddNumberToObject(root, "rssi", ap.rssi);
    }
    cJSON_AddNumberToObject(root, "uptime_s", (double)(esp_timer_get_time() / 1000000));
    cJSON_AddNumberToObject(root, "heap_libre", esp_get_free_heap_size());

    return root;
}

/* ------------------------------------------------------------------------- */
/* API pública usada por OTA y SNTP                                           */
/* ------------------------------------------------------------------------- */

bool thingsboard_is_connected(void)
{
    return mqtt_connected;
}

void thingsboard_send_client_attributes(const char *title, const char *version)
{
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddStringToObject(obj, "current_fw_title", title ? title : "");
    cJSON_AddStringToObject(obj, "current_fw_version", version ? version : "");
    publish_json(TOPIC_ATTRIBUTES, obj);
    cJSON_Delete(obj);
}

void thingsboard_send_ota_telemetry(const char *state, const char *error_msg)
{
    if (!mqtt_connected) {
        ESP_LOGW(TAG, "MQTT desconectado. No se pudo enviar el estado OTA: %s", state);
        return;
    }
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddStringToObject(obj, "fw_state", state);
    if (error_msg) {
        cJSON_AddStringToObject(obj, "fw_error", error_msg);
    }
    publish_json(TOPIC_TELEMETRY, obj);
    cJSON_Delete(obj);
}

void thingsboard_request_firmware_info(void)
{
    if (!mqtt_connected || mqtt_client == NULL) {
        ESP_LOGW(TAG, "No se pueden solicitar atributos: MQTT desconectado");
        return;
    }
    const char *req = "{\"sharedKeys\":\"fw_title,fw_version,periodo_envio_s,margen_pct,paso_max\"}";
    esp_mqtt_client_publish(mqtt_client, TOPIC_ATTR_REQUEST, req, 0, 1, 0);
    ESP_LOGI(TAG, "Solicitud de atributos compartidos enviada");
}

/* ------------------------------------------------------------------------- */
/* RPC                                                                        */
/* ------------------------------------------------------------------------- */

/*
 * Cada manejador recibe los "params" del RPC (puede ser NULL) y rellena
 * "resp" con la respuesta que se devolverá a ThingsBoard.
 */
typedef void (*rpc_handler_t)(const cJSON *params, cJSON *resp);

static void move_to_park(void);

static void rpc_check_firmware(const cJSON *params, cJSON *resp)
{
    (void)params;
    thingsboard_request_firmware_info();
    cJSON_AddStringToObject(resp, "status", "OTA check initiated");
    cJSON_AddStringToObject(resp, "current_version", ota_manager_get_current_version());
}

static void rpc_get_state(const cJSON *params, cJSON *resp)
{
    (void)params;
    cJSON *state = build_state_json();
    if (state) {
        cJSON_AddItemToObject(resp, "state", state);
    }
}

/* params: "auto" | "manual" | "park"  o  {"mode": "..."} */
static void rpc_set_mode(const cJSON *params, cJSON *resp)
{
    const char *mode_str = NULL;
    if (cJSON_IsBool(params)) {
        /* Interruptor del dashboard: true = auto, false = manual */
        mode_str = cJSON_IsTrue(params) ? "auto" : "manual";
    } else if (cJSON_IsNumber(params)) {
        mode_str = (params->valuedouble != 0) ? "auto" : "manual";
    } else if (cJSON_IsString(params)) {
        mode_str = params->valuestring;
    } else if (cJSON_IsObject(params)) {
        const cJSON *m = cJSON_GetObjectItem(params, "mode");
        if (cJSON_IsString(m)) {
            mode_str = m->valuestring;
        }
    }

    tracker_mode_t mode;
    if (!tracker_mode_from_str(mode_str, &mode)) {
        cJSON_AddStringToObject(resp, "error", "modo no válido (auto, manual o park)");
        return;
    }
    system_state_set_mode(mode);
    if (mode == TRACKER_MODE_PARKED) {
        move_to_park();
    }
    cJSON_AddStringToObject(resp, "mode", tracker_mode_to_str(mode));
}

/* Lleva los servos a la posición de aparcado */
static void move_to_park(void)
{
    servo_set_targets(CONFIG_TRACKER_PARK_AZ_DEG, CONFIG_TRACKER_PARK_EL_DEG);
}

static void rpc_park(const cJSON *params, cJSON *resp)
{
    (void)params;
    system_state_set_mode(TRACKER_MODE_PARKED);
    move_to_park();
    cJSON_AddStringToObject(resp, "mode", tracker_mode_to_str(TRACKER_MODE_PARKED));
}

static void add_targets(cJSON *resp)
{
    add_rounded(resp, "az_objetivo", servo_get_target(SERVO_AXIS_AZ), 1);
    add_rounded(resp, "el_objetivo", servo_get_target(SERVO_AXIS_EL), 1);
}

/* params: {"az": 90, "el": 45}  (se puede enviar solo uno de los dos). Pasa a modo manual. */
static void rpc_set_angles(const cJSON *params, cJSON *resp)
{
    const cJSON *az = cJSON_IsObject(params) ? cJSON_GetObjectItem(params, "az") : NULL;
    const cJSON *el = cJSON_IsObject(params) ? cJSON_GetObjectItem(params, "el") : NULL;
    if (!cJSON_IsNumber(az) && !cJSON_IsNumber(el)) {
        cJSON_AddStringToObject(resp, "error", "parámetros esperados: {\"az\": n, \"el\": n}");
        return;
    }
    system_state_set_mode(TRACKER_MODE_MANUAL);
    if (cJSON_IsNumber(az)) {
        servo_set_target(SERVO_AXIS_AZ, (float)az->valuedouble);
    }
    if (cJSON_IsNumber(el)) {
        servo_set_target(SERVO_AXIS_EL, (float)el->valuedouble);
    }
    cJSON_AddStringToObject(resp, "mode", tracker_mode_to_str(TRACKER_MODE_MANUAL));
    add_targets(resp);
}

/*
 * Lee un número de los params de un widget: 42, "42" o {"value": 42}.
 * Devuelve false si no hay número.
 */
static bool params_to_number(const cJSON *params, double *out)
{
    if (cJSON_IsObject(params)) {
        params = cJSON_GetObjectItem(params, "value");
    }
    if (cJSON_IsNumber(params)) {
        *out = params->valuedouble;
        return true;
    }
    if (cJSON_IsString(params) && params->valuestring != NULL) {
        char *end = NULL;
        double v = strtod(params->valuestring, &end);
        if (end != params->valuestring) {
            *out = v;
            return true;
        }
    }
    return false;
}

/* setAz / setEl: para sliders y mandos del dashboard. params = número. Pasa a manual. */
static void set_single_axis(servo_axis_t axis, const cJSON *params, cJSON *resp)
{
    double v;
    if (!params_to_number(params, &v)) {
        cJSON_AddStringToObject(resp, "error", "se esperaba un número de grados");
        return;
    }
    system_state_set_mode(TRACKER_MODE_MANUAL);
    servo_set_target(axis, (float)v);
    cJSON_AddStringToObject(resp, "mode", tracker_mode_to_str(TRACKER_MODE_MANUAL));
    add_targets(resp);
}

static void rpc_set_az(const cJSON *params, cJSON *resp)
{
    set_single_axis(SERVO_AXIS_AZ, params, resp);
}

static void rpc_set_el(const cJSON *params, cJSON *resp)
{
    set_single_axis(SERVO_AXIS_EL, params, resp);
}

/*
 * params: {"eje": "az"|"el", "delta": 5}  o  {"az": 5, "el": -5}
 * Mueve el objetivo los grados indicados (para botones izquierda/derecha/arriba/abajo).
 */
static void rpc_step(const cJSON *params, cJSON *resp)
{
    float d_az = 0.0f, d_el = 0.0f;
    if (cJSON_IsObject(params)) {
        const cJSON *eje = cJSON_GetObjectItem(params, "eje");
        const cJSON *delta = cJSON_GetObjectItem(params, "delta");
        if (cJSON_IsString(eje) && cJSON_IsNumber(delta)) {
            if (strcmp(eje->valuestring, "az") == 0) {
                d_az = (float)delta->valuedouble;
            } else if (strcmp(eje->valuestring, "el") == 0) {
                d_el = (float)delta->valuedouble;
            }
        }
        const cJSON *az = cJSON_GetObjectItem(params, "az");
        const cJSON *el = cJSON_GetObjectItem(params, "el");
        if (cJSON_IsNumber(az)) {
            d_az = (float)az->valuedouble;
        }
        if (cJSON_IsNumber(el)) {
            d_el = (float)el->valuedouble;
        }
    }
    if (d_az == 0.0f && d_el == 0.0f) {
        cJSON_AddStringToObject(resp, "error", "parámetros esperados: {\"eje\": \"az\"|\"el\", \"delta\": n}");
        return;
    }
    system_state_set_mode(TRACKER_MODE_MANUAL);
    servo_step(SERVO_AXIS_AZ, d_az);
    servo_step(SERVO_AXIS_EL, d_el);
    cJSON_AddStringToObject(resp, "mode", tracker_mode_to_str(TRACKER_MODE_MANUAL));
    add_targets(resp);
}

typedef struct {
    const char *method;
    rpc_handler_t handler;
} rpc_entry_t;

static const rpc_entry_t s_rpc_table[] = {
    { "checkFirmware",         rpc_check_firmware },
    { "check_firmware_update", rpc_check_firmware },
    { "update_firmware",       rpc_check_firmware },
    { "ota_update",            rpc_check_firmware },
    { "getState",              rpc_get_state },
    { "setMode",               rpc_set_mode },
    { "park",                  rpc_park },
    { "setAngles",             rpc_set_angles },
    { "step",                  rpc_step },
    { "setAz",                 rpc_set_az },
    { "setEl",                 rpc_set_el },
};

static void handle_rpc_request(const char *topic, int topic_len, const char *data, int data_len)
{
    const size_t prefix_len = strlen(TOPIC_RPC_REQUEST);
    if (topic_len <= (int)prefix_len) {
        return;
    }

    char request_id[32] = {0};
    int id_len = topic_len - prefix_len;
    if (id_len >= (int)sizeof(request_id)) {
        id_len = sizeof(request_id) - 1;
    }
    memcpy(request_id, topic + prefix_len, id_len);

    char *payload = dup_mqtt_buffer(data, data_len);
    if (payload == NULL) {
        return;
    }
    cJSON *root = cJSON_Parse(payload);
    free(payload);

    cJSON *resp = cJSON_CreateObject();
    const cJSON *method_item = root ? cJSON_GetObjectItem(root, "method") : NULL;
    const cJSON *params = root ? cJSON_GetObjectItem(root, "params") : NULL;

    if (!cJSON_IsString(method_item)) {
        cJSON_AddStringToObject(resp, "error", "RPC sin método");
    } else {
        const char *method = method_item->valuestring;
        char *ptxt = params ? cJSON_PrintUnformatted(params) : NULL;
        ESP_LOGI(TAG, "RPC %s: '%s' params=%s", request_id, method, ptxt ? ptxt : "(ninguno)");
        if (ptxt) {
            cJSON_free(ptxt);
        }

        rpc_handler_t handler = NULL;
        for (size_t i = 0; i < sizeof(s_rpc_table) / sizeof(s_rpc_table[0]); i++) {
            if (strcmp(method, s_rpc_table[i].method) == 0) {
                handler = s_rpc_table[i].handler;
                break;
            }
        }
        if (handler) {
            handler(params, resp);
        } else {
            ESP_LOGW(TAG, "Método RPC desconocido: '%s'", method);
            cJSON_AddStringToObject(resp, "error", "método desconocido");
        }
    }

    char resp_topic[64];
    snprintf(resp_topic, sizeof(resp_topic), TOPIC_RPC_RESPONSE "%s", request_id);
    publish_json(resp_topic, resp);

    /* Enviar el estado al momento para que los widgets se actualicen sin esperar al periodo */
    cJSON *state = build_state_json();
    if (state) {
        publish_json(TOPIC_TELEMETRY, state);
        cJSON_Delete(state);
    }

    cJSON_Delete(resp);
    cJSON_Delete(root);
}

/* ------------------------------------------------------------------------- */
/* Atributos compartidos                                                      */
/* ------------------------------------------------------------------------- */

static void handle_attributes_data(const char *data, int data_len)
{
    char *payload = dup_mqtt_buffer(data, data_len);
    if (payload == NULL) {
        return;
    }
    ESP_LOGI(TAG, "Atributos recibidos: %s", payload);

    cJSON *root = cJSON_Parse(payload);
    free(payload);
    if (root == NULL) {
        ESP_LOGE(TAG, "Error parseando JSON de atributos");
        return;
    }

    /* Puede venir como objeto directo (actualización) o dentro de "shared" (respuesta) */
    cJSON *shared = cJSON_GetObjectItem(root, "shared");
    cJSON *c = shared ? shared : root;

    /* 1. Periodo de envío */
    cJSON *periodo = cJSON_GetObjectItem(c, "periodo_envio_s");
    if (cJSON_IsNumber(periodo)) {
        int p = periodo->valueint;
        if (p >= SEND_PERIOD_MIN_S && p <= SEND_PERIOD_MAX_S) {
            g_periodo_envio_ms = (uint32_t)p * 1000;
            ESP_LOGI(TAG, "Nuevo periodo de envío: %d s", p);
        } else {
            ESP_LOGW(TAG, "periodo_envio_s fuera de rango (%d-%d): %d", SEND_PERIOD_MIN_S, SEND_PERIOD_MAX_S, p);
        }
    }

    /* 2. Parámetros del seguimiento */
    cJSON *margen = cJSON_GetObjectItem(c, "margen_pct");
    cJSON *paso = cJSON_GetObjectItem(c, "paso_max");
    if (cJSON_IsNumber(margen) || cJSON_IsNumber(paso)) {
        int m = cJSON_IsNumber(margen) ? margen->valueint : -1;
        int s = cJSON_IsNumber(paso) ? paso->valueint : -1;
        if (cJSON_IsNumber(margen) && (m < 1 || m > 50)) {
            ESP_LOGW(TAG, "margen_pct fuera de rango (1-50): %d", m);
        }
        system_state_set_tracker_params(m, s);
        ESP_LOGI(TAG, "Parámetros de seguimiento actualizados (margen_pct=%d, paso_max=%d)", m, s);
    }

    /* 3. Firmware OTA */
    cJSON *fw_title_item = cJSON_GetObjectItem(c, "fw_title");
    cJSON *fw_version_item = cJSON_GetObjectItem(c, "fw_version");

    char ver_buf[32] = {0};
    const char *fw_version = NULL;
    if (cJSON_IsString(fw_version_item)) {
        fw_version = fw_version_item->valuestring;
    } else if (cJSON_IsNumber(fw_version_item)) {
        snprintf(ver_buf, sizeof(ver_buf), "%g", fw_version_item->valuedouble);
        fw_version = ver_buf;
    }
    const char *fw_title = cJSON_IsString(fw_title_item) ? fw_title_item->valuestring : NULL;

    if (fw_version != NULL && fw_version[0] != '\0') {
        ESP_LOGI(TAG, "Firmware asignado en ThingsBoard: '%s' v%s",
                 fw_title ? fw_title : "(por defecto)", fw_version);
        ota_manager_check_and_update(fw_title, fw_version);
    }

    cJSON_Delete(root);
}

/* ------------------------------------------------------------------------- */
/* MQTT                                                                       */
/* ------------------------------------------------------------------------- */

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data)
{
    esp_mqtt_event_handle_t event = event_data;

    switch ((esp_mqtt_event_id_t)event_id) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "Conectado a ThingsBoard");
            mqtt_connected = true;

            esp_mqtt_client_subscribe(mqtt_client, TOPIC_ATTRIBUTES, 1);
            esp_mqtt_client_subscribe(mqtt_client, TOPIC_ATTR_RESPONSE, 1);
            esp_mqtt_client_subscribe(mqtt_client, TOPIC_RPC_REQUEST "+", 1);

            thingsboard_send_client_attributes(ota_manager_get_current_title(),
                                               ota_manager_get_current_version());

            /* Si arrancamos tras una OTA, confirmar la imagen (anti-rollback) */
            ota_manager_validate_app();

            /* Traer firmware asignado y configuración guardada en ThingsBoard */
            thingsboard_request_firmware_info();
            break;

        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "Desconectado de ThingsBoard");
            mqtt_connected = false;
            break;

        case MQTT_EVENT_DATA:
            if (event->current_data_offset != 0 || event->data_len != event->total_data_len) {
                ESP_LOGW(TAG, "Mensaje MQTT fragmentado (%d bytes), se ignora", event->total_data_len);
                break;
            }
            if (strncmp(event->topic, TOPIC_RPC_REQUEST, strlen(TOPIC_RPC_REQUEST)) == 0) {
                handle_rpc_request(event->topic, event->topic_len, event->data, event->data_len);
            } else if (strncmp(event->topic, TOPIC_ATTRIBUTES, strlen(TOPIC_ATTRIBUTES)) == 0) {
                handle_attributes_data(event->data, event->data_len);
            }
            break;

        default:
            break;
    }
}

static void thingsboard_task(void *pvParameters)
{
    char mqtt_uri[128];
    snprintf(mqtt_uri, sizeof(mqtt_uri), "mqtt://%s", TB_SERVER);

    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = mqtt_uri,
        .credentials.username = TB_TOKEN,
    };

    mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    if (mqtt_client == NULL) {
        ESP_LOGE(TAG, "No se pudo crear el cliente MQTT");
        vTaskDelete(NULL);
        return;
    }
    esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(mqtt_client);

    while (1) {
        /* Durante la espera el Wi-Fi está en WIFI_PS_MAX_MODEM */
        vTaskDelay(pdMS_TO_TICKS(g_periodo_envio_ms));

        if (ota_manager_is_running() || !mqtt_connected) {
            continue;
        }

        cJSON *telemetry = build_state_json();
        if (telemetry == NULL) {
            continue;
        }

        esp_wifi_set_ps(WIFI_PS_NONE);
        publish_json(TOPIC_TELEMETRY, telemetry);
        cJSON_Delete(telemetry);

        if (!ota_manager_is_running()) {
            esp_wifi_set_ps(WIFI_PS_MAX_MODEM);
        }
    }
}

void start_thingsboard_task(void)
{
    if (strlen(TB_TOKEN) == 0) {
        ESP_LOGE(TAG, "Falta el access token de ThingsBoard (menuconfig > ThingsBoard)");
    }
    xTaskCreate(thingsboard_task, "thingsboard_task", 6144, NULL, 5, NULL);
}

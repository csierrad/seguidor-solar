#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_ota_ops.h"
#include "esp_app_format.h"
#include "esp_http_client.h"
#include "esp_wifi.h"
#include "esp_pm.h"

#include "ota_manager.h"
#include "thingsboard_client.h"

static const char *TAG = "OTA_MANAGER";

#ifndef CONFIG_FIRMWARE_TITLE
#define CONFIG_FIRMWARE_TITLE "seguidor_solar"
#endif

#ifndef CONFIG_FIRMWARE_VERSION
#define CONFIG_FIRMWARE_VERSION "1.0.0"
#endif

#define TB_SERVER CONFIG_THINGSBOARD_SERVER
#define TB_TOKEN  CONFIG_THINGSBOARD_ACCESS_TOKEN

#define OTA_BUFF_SIZE 4096

static bool s_ota_in_progress = false;
static bool s_pending_verify = false;
static esp_pm_lock_handle_t s_ota_pm_lock = NULL;

typedef struct {
    char title[64];
    char version[64];
} ota_task_params_t;

const char* ota_manager_get_current_version(void)
{
    return CONFIG_FIRMWARE_VERSION;
}

const char* ota_manager_get_current_title(void)
{
    return CONFIG_FIRMWARE_TITLE;
}

bool ota_manager_is_running(void)
{
    return s_ota_in_progress;
}

esp_err_t ota_manager_init(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (!running) {
        ESP_LOGE(TAG, "No se pudo obtener la partición activa");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Ejecutando desde la partición: %s (offset: 0x%08lx, tamaño: %lu bytes)",
             running->label, running->address, running->size);
    ESP_LOGI(TAG, "Firmware actual -> Título: '%s', Versión: '%s'",
             ota_manager_get_current_title(), ota_manager_get_current_version());

    esp_ota_img_states_t ota_state;
    if (esp_ota_get_state_partition(running, &ota_state) == ESP_OK) {
        if (ota_state == ESP_OTA_IMG_PENDING_VERIFY) {
            s_pending_verify = true;
            ESP_LOGW(TAG, "¡Partición recién arrancada en estado PENDING_VERIFY! Esperando confirmación de conectividad...");
        } else if (ota_state == ESP_OTA_IMG_VALID) {
            ESP_LOGI(TAG, "Partición en estado VALID.");
        }
    }

#if CONFIG_PM_ENABLE
    esp_err_t lock_err = esp_pm_lock_create(ESP_PM_CPU_FREQ_MAX, 0, "ota_pm_lock", &s_ota_pm_lock);
    if (lock_err != ESP_OK) {
        ESP_LOGW(TAG, "No se pudo crear el bloqueo PM para OTA: %s", esp_err_to_name(lock_err));
    }
#endif

    return ESP_OK;
}

esp_err_t ota_manager_validate_app(void)
{
    if (s_pending_verify) {
        esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
        if (err == ESP_OK) {
            s_pending_verify = false;
            ESP_LOGI(TAG, "¡Nuevo firmware validado correctamente! Rollback cancelado.");
            thingsboard_send_ota_telemetry("UPDATED", NULL);
            return ESP_OK;
        } else {
            ESP_LOGE(TAG, "Error al validar la aplicación: %s", esp_err_to_name(err));
            return err;
        }
    }
    return ESP_OK;
}

static void ota_download_task(void *pvParameters)
{
    ota_task_params_t *params = (ota_task_params_t *)pvParameters;
    char target_title[64];
    char target_version[64];
    strncpy(target_title, params->title, sizeof(target_title) - 1);
    target_title[sizeof(target_title) - 1] = '\0';
    strncpy(target_version, params->version, sizeof(target_version) - 1);
    target_version[sizeof(target_version) - 1] = '\0';
    free(params);

    ESP_LOGI(TAG, "Iniciando proceso de descarga OTA para %s v%s", target_title, target_version);

    // 1. Política de consumo: desactivar ahorro de módem Wi-Fi y fijar CPU al máximo
    esp_wifi_set_ps(WIFI_PS_NONE);
#if CONFIG_PM_ENABLE
    if (s_ota_pm_lock) {
        esp_pm_lock_acquire(s_ota_pm_lock);
    }
#endif

    // Notificar a ThingsBoard que la descarga comienza
    thingsboard_send_ota_telemetry("DOWNLOADING", NULL);

    char url[300];
    snprintf(url, sizeof(url), "http://%s/api/v1/%s/firmware?title=%s&version=%s",
             TB_SERVER, TB_TOKEN, target_title, target_version);

    ESP_LOGI(TAG, "URL OTA: %s", url);

    esp_http_client_config_t http_config = {
        .url = url,
        .timeout_ms = 20000,
        .buffer_size = OTA_BUFF_SIZE,
        .buffer_size_tx = 1024,
        .keep_alive_enable = true,
    };

    esp_http_client_handle_t client = esp_http_client_init(&http_config);
    if (!client) {
        ESP_LOGE(TAG, "No se pudo inicializar el cliente HTTP");
        thingsboard_send_ota_telemetry("FAILED", "Error inicializando HTTP");
        goto cleanup;
    }

    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Fallo al conectar con el servidor HTTP de Thingsboard: %s", esp_err_to_name(err));
        thingsboard_send_ota_telemetry("FAILED", "Fallo de conexión HTTP");
        esp_http_client_cleanup(client);
        goto cleanup;
    }

    int content_length = esp_http_client_fetch_headers(client);
    int status_code = esp_http_client_get_status_code(client);
    ESP_LOGI(TAG, "Respuesta HTTP -> Código: %d, Tamaño contenido: %d bytes", status_code, content_length);

    if (status_code != 200) {
        ESP_LOGE(TAG, "Respuesta de ThingsBoard inválida (%d)", status_code);
        char err_msg[64];
        snprintf(err_msg, sizeof(err_msg), "HTTP status code: %d", status_code);
        thingsboard_send_ota_telemetry("FAILED", err_msg);
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        goto cleanup;
    }

    const esp_partition_t *update_partition = esp_ota_get_next_update_partition(NULL);
    if (!update_partition) {
        ESP_LOGE(TAG, "No se encontró partición OTA de destino");
        thingsboard_send_ota_telemetry("FAILED", "Sin particion OTA de destino");
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        goto cleanup;
    }

    ESP_LOGI(TAG, "Escribiendo en partición: %s (offset: 0x%08lx)",
             update_partition->label, update_partition->address);

    esp_ota_handle_t update_handle = 0;
    err = esp_ota_begin(update_partition, OTA_WITH_SEQUENTIAL_WRITES, &update_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_begin falló: %s", esp_err_to_name(err));
        thingsboard_send_ota_telemetry("FAILED", "esp_ota_begin fallo");
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        goto cleanup;
    }

    char *ota_write_data = malloc(OTA_BUFF_SIZE);
    if (!ota_write_data) {
        ESP_LOGE(TAG, "Fallo al reservar memoria para el búfer OTA");
        esp_ota_abort(update_handle);
        thingsboard_send_ota_telemetry("FAILED", "Memoria insuficiente para bufer");
        esp_http_client_close(client);
        esp_http_client_cleanup(client);
        goto cleanup;
    }

    int binary_file_len = 0;
    bool write_success = true;

    while (1) {
        int data_read = esp_http_client_read(client, ota_write_data, OTA_BUFF_SIZE);
        if (data_read < 0) {
            ESP_LOGE(TAG, "Error durante la lectura del flujo HTTP");
            write_success = false;
            break;
        } else if (data_read > 0) {
            err = esp_ota_write(update_handle, (const void *)ota_write_data, data_read);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "esp_ota_write falló: %s", esp_err_to_name(err));
                write_success = false;
                break;
            }
            binary_file_len += data_read;
            if (binary_file_len % (64 * 1024) < OTA_BUFF_SIZE) {
                ESP_LOGI(TAG, "Escritos %d bytes...", binary_file_len);
            }
        } else if (data_read == 0) {
            ESP_LOGI(TAG, "Descarga completada. Total bytes leídos: %d", binary_file_len);
            break;
        }
    }

    free(ota_write_data);
    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    if (!write_success || binary_file_len == 0) {
        ESP_LOGE(TAG, "Actualización fallida durante la transferencia");
        esp_ota_abort(update_handle);
        thingsboard_send_ota_telemetry("FAILED", "Descarga incompleta o corrupta");
        goto cleanup;
    }

    err = esp_ota_end(update_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_end falló: %s", esp_err_to_name(err));
        thingsboard_send_ota_telemetry("FAILED", "Error validando imagen OTA");
        goto cleanup;
    }

    err = esp_ota_set_boot_partition(update_partition);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_set_boot_partition falló: %s", esp_err_to_name(err));
        thingsboard_send_ota_telemetry("FAILED", "Fallo al configurar particion de arranque");
        goto cleanup;
    }

    ESP_LOGI(TAG, "¡Actualización escrita correctamente en %s! Notificando y reiniciando...", update_partition->label);
    thingsboard_send_ota_telemetry("UPDATING", NULL);

    // Pausa breve para garantizar que el paquete MQTT de telemetría salga a la red
    vTaskDelay(pdMS_TO_TICKS(2000));

    esp_restart();

cleanup:
    // Restaurar política de consumo si la descarga no completó
    esp_wifi_set_ps(WIFI_PS_MAX_MODEM);
#if CONFIG_PM_ENABLE
    if (s_ota_pm_lock) {
        esp_pm_lock_release(s_ota_pm_lock);
    }
#endif
    s_ota_in_progress = false;
    vTaskDelete(NULL);
}

esp_err_t ota_manager_start_update(const char *title, const char *version)
{
    if (s_ota_in_progress) {
        ESP_LOGW(TAG, "Ya existe una actualización OTA en curso");
        return ESP_ERR_INVALID_STATE;
    }

    ota_task_params_t *params = malloc(sizeof(ota_task_params_t));
    if (!params) {
        return ESP_ERR_NO_MEM;
    }

    if (title && strlen(title) > 0) {
        strncpy(params->title, title, sizeof(params->title) - 1);
    } else {
        strncpy(params->title, CONFIG_FIRMWARE_TITLE, sizeof(params->title) - 1);
    }
    params->title[sizeof(params->title) - 1] = '\0';

    strncpy(params->version, version, sizeof(params->version) - 1);
    params->version[sizeof(params->version) - 1] = '\0';

    s_ota_in_progress = true;

    BaseType_t ret = xTaskCreate(ota_download_task, "ota_download_task", 8192, params, 5, NULL);
    if (ret != pdPASS) {
        free(params);
        s_ota_in_progress = false;
        ESP_LOGE(TAG, "No se pudo crear la tarea ota_download_task");
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t ota_manager_check_and_update(const char *target_title, const char *target_version)
{
    if (s_ota_in_progress) {
        ESP_LOGW(TAG, "Comprobación omitida: OTA ya en curso");
        return ESP_OK;
    }

    if (!target_version || strlen(target_version) == 0) {
        ESP_LOGD(TAG, "No hay versión de firmware asignada en ThingsBoard");
        return ESP_OK;
    }

    const char *current_version = ota_manager_get_current_version();

    if (strcmp(target_version, current_version) != 0) {
        ESP_LOGI(TAG, "Nueva versión detectada en ThingsBoard. Actual: '%s', Destino: '%s'",
                 current_version, target_version);
        return ota_manager_start_update(target_title, target_version);
    } else {
        ESP_LOGI(TAG, "Dispositivo al día. Versión actual: '%s', Versión ThingsBoard: '%s'",
                 current_version, target_version);
        return ESP_OK;
    }
}


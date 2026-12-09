#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"

#include "sntp_service.h"
#include "thingsboard_client.h"

static const char *TAG = "SNTP_SCHEDULER";

#ifndef CONFIG_NTP_SERVER
#define CONFIG_NTP_SERVER "pool.ntp.org"
#endif

#ifndef CONFIG_TIMEZONE_SPEC
#define CONFIG_TIMEZONE_SPEC "CET-1CEST,M3.5.0,M10.5.0/3"
#endif

#ifndef CONFIG_OTA_SCHEDULE_HOUR
#define CONFIG_OTA_SCHEDULE_HOUR 3
#endif

#ifndef CONFIG_OTA_SCHEDULE_MINUTE
#define CONFIG_OTA_SCHEDULE_MINUTE 0
#endif

static bool s_time_synced = false;

bool sntp_service_is_time_synced(void)
{
    return s_time_synced;
}

static void time_sync_notification_cb(struct timeval *tv)
{
    ESP_LOGI(TAG, "Notificación de sincronización de tiempo recibida desde el servidor NTP");
    s_time_synced = true;
}

static void sntp_scheduler_task(void *pvParameters)
{
    ESP_LOGI(TAG, "Tarea de programación horaria iniciada. Esperando sincronización NTP...");

    // Esperar sincronización del reloj
    while (!s_time_synced) {
        time_t now = 0;
        struct tm timeinfo = { 0 };
        time(&now);
        localtime_r(&now, &timeinfo);

        // Si el año es posterior a 2020, ya tenemos hora válida
        if (timeinfo.tm_year >= (2020 - 1900)) {
            s_time_synced = true;
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(2000));
    }

    // Configurar zona horaria (España / Europa Central con cambio de hora automático)
    setenv("TZ", CONFIG_TIMEZONE_SPEC, 1);
    tzset();

    time_t now = 0;
    struct tm timeinfo = { 0 };
    time(&now);
    localtime_r(&now, &timeinfo);

    char strftime_buf[64];
    strftime(strftime_buf, sizeof(strftime_buf), "%c", &timeinfo);
    ESP_LOGI(TAG, "Hora del sistema sincronizada: %s", strftime_buf);
    ESP_LOGI(TAG, "Comprobación OTA programada diariamente a las %02d:%02d (hora local)",
             CONFIG_OTA_SCHEDULE_HOUR, CONFIG_OTA_SCHEDULE_MINUTE);

    int last_checked_day = -1;

    while (1) {
        // Verificar hora cada 15 segundos
        vTaskDelay(pdMS_TO_TICKS(15000));

        time(&now);
        localtime_r(&now, &timeinfo);

        if (timeinfo.tm_hour == CONFIG_OTA_SCHEDULE_HOUR &&
            timeinfo.tm_min == CONFIG_OTA_SCHEDULE_MINUTE) {

            if (last_checked_day != timeinfo.tm_yday) {
                last_checked_day = timeinfo.tm_yday;
                ESP_LOGI(TAG, "Hora programada alcanzada (%02d:%02d). Ejecutando comprobación OTA periódica sin reiniciar...",
                         timeinfo.tm_hour, timeinfo.tm_min);

                // Solicitar atributos compartidos de firmware a ThingsBoard
                thingsboard_request_firmware_info();
            }
        }
    }
}

esp_err_t sntp_service_init(void)
{
    ESP_LOGI(TAG, "Inicializando cliente SNTP con servidor: %s", CONFIG_NTP_SERVER);

    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG(CONFIG_NTP_SERVER);
    config.sync_cb = time_sync_notification_cb;

    esp_err_t err = esp_netif_sntp_init(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Fallo al inicializar esp_netif_sntp: %s", esp_err_to_name(err));
        return err;
    }

    BaseType_t ret = xTaskCreate(sntp_scheduler_task, "sntp_scheduler", 4096, NULL, 4, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "No se pudo crear la tarea sntp_scheduler");
        return ESP_FAIL;
    }

    return ESP_OK;
}


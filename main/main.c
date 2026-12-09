/*
 * main.c
 *
 * Seguidor solar de dos ejes con ESP32-S3 (grupo SBC26T08).
 *
 * Arranque (reutilizado de la entrega6):
 *  1. NVS, OTA (rollback) y SPIFFS.
 *  2. Credenciales Wi-Fi en SPIFFS: si existen y conecta, modo normal;
 *     si no, punto de acceso "ESP32_Config" con portal web en 192.168.4.1.
 *  3. En modo normal: gestión de energía, SNTP, ThingsBoard y las tareas
 *     del seguidor (sensores y seguimiento, en las fases 2-4).
 */

#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_err.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_pm.h"

#include "system_state.h"
#include "wifi_sta_conection.h"
#include "wifi_softap_conection.h"
#include "wifi_config_storage.h"
#include "web_server.h"
#include "thingsboard_client.h"
#include "ota_manager.h"
#include "sntp_service.h"
#include "sensors.h"
#include "servo.h"
#include "tracker.h"

static const char *TAG = "main";

static void init_nvs(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
}

static void configure_power_management(void)
{
#if CONFIG_PM_ENABLE
    esp_pm_config_t pm_config = {
        .max_freq_mhz = 160,          // Frecuencia máxima durante procesamiento/envío
        .min_freq_mhz = 40,           // Frecuencia mínima (XTAL) en reposo (DFS)
#if CONFIG_FREERTOS_USE_TICKLESS_IDLE
        .light_sleep_enable = true    // Light Sleep automático en vTaskDelay()
#endif
    };
    esp_err_t err = esp_pm_configure(&pm_config);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Política de ahorro energético (DFS + Light Sleep) activada");
    } else {
        ESP_LOGW(TAG, "No se pudo configurar esp_pm: %s", esp_err_to_name(err));
    }
#endif
}

static void start_ap_with_webserver(bool wifi_already_initialized)
{
    ESP_LOGW(TAG, "Arrancando punto de acceso + servidor web de configuración...");
    start_wifi_ap(wifi_already_initialized);
    start_webserver();
    ESP_LOGI(TAG, "Conéctate a la red 'ESP32_Config' y abre http://192.168.4.1");
}

static void start_tracker_services(void)
{
    configure_power_management();

    /* Hora real y comprobación OTA diaria */
    sntp_service_init();

    /* Lectura de las 4 LDR y los 2 paneles (cada 100 ms, filtrada) */
    esp_err_t err = start_sensors_task();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudieron iniciar los sensores: %s", esp_err_to_name(err));
    }

    /* Servos de azimut y elevación (arrancan en la posición de aparcado) */
    err = servo_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudieron iniciar los servos: %s", esp_err_to_name(err));
    }

    /* Telemetría, atributos, RPC y OTA */
    start_thingsboard_task();

    /* Fase 7: start_display_task();   (solo si CONFIG_USE_OLED)      */

#if CONFIG_SERVO_SELFTEST_ON_BOOT
    /* Prueba de conexionado y límites: recorre cada eje (bloquea unos segundos) */
    servo_sweep_test();
#endif

    /* Seguimiento del sol en dos ejes (después del barrido para no interferir) */
    err = start_tracker_task();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No se pudo iniciar el seguimiento: %s", esp_err_to_name(err));
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Seguidor solar %s v%s", ota_manager_get_current_title(), ota_manager_get_current_version());

    init_nvs();
    ESP_ERROR_CHECK(system_state_init());

    /* Estado de la partición OTA (rollback) */
    ESP_ERROR_CHECK(ota_manager_init());

    /* SPIFFS con la configuración Wi-Fi */
    ESP_ERROR_CHECK(init_spiffs());

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    char ssid[WIFI_SSID_MAX_LEN + 1] = {0};
    char password[WIFI_PASS_MAX_LEN + 1] = {0};

    if (read_wifi_config(ssid, password) != ESP_OK) {
        ESP_LOGW(TAG, "No hay credenciales Wi-Fi. Arrancando en modo AP...");
        start_ap_with_webserver(false);
        return;
    }

    ESP_LOGI(TAG, "Credenciales encontradas para '%s'. Conectando...", ssid);
    EventBits_t bits = start_wifi_sta(ssid, password);

    if (bits & WIFI_CONNECTED_BIT) {
        ESP_LOGI(TAG, "Conectado al Wi-Fi. Arrancando servicios del seguidor...");
        start_tracker_services();
    } else if (bits & WIFI_FAIL_BIT) {
        ESP_LOGW(TAG, "No se pudo conectar a '%s'. Pasando a modo AP...", ssid);
        start_ap_with_webserver(true);
    } else {
        ESP_LOGE(TAG, "Evento Wi-Fi inesperado");
    }
}

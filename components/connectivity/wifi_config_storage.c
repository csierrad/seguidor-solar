/*
 * wifi_config_storage.c
 *
 *  Created on: Sep 27, 2026
 *      Author: carlos
 */

#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_spiffs.h"
#include "wifi_config_storage.h"

static const char *TAG = "wifi_config_storage";

#define CONFIG_FILE_PATH "/spiffs/wifi_config.txt"

esp_err_t init_spiffs(void)
{
    ESP_LOGI(TAG, "Initializing SPIFFS");

    esp_vfs_spiffs_conf_t conf = {
        .base_path = "/spiffs",
        .partition_label = NULL,
        .max_files = 5,
        .format_if_mount_failed = true
    };

    esp_err_t ret = esp_vfs_spiffs_register(&conf);

    if (ret != ESP_OK) {
        if (ret == ESP_FAIL) {
            ESP_LOGE(TAG, "Failed to mount or format filesystem");
        } else if (ret == ESP_ERR_NOT_FOUND) {
            ESP_LOGE(TAG, "Failed to find SPIFFS partition");
        } else {
            ESP_LOGE(TAG, "Failed to initialize SPIFFS (%s)", esp_err_to_name(ret));
        }
        return ret;
    }

    size_t total = 0, used = 0;
    ret = esp_spiffs_info(conf.partition_label, &total, &used);
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Partition size: total: %d, used: %d", total, used);
    }

    return ESP_OK;
}

esp_err_t read_wifi_config(char *ssid, char *password)
{
    FILE *f = fopen(CONFIG_FILE_PATH, "r");
    if (f == NULL) {
        ESP_LOGW(TAG, "Config file not found");
        return ESP_ERR_NOT_FOUND;
    }

    char line[128];
    bool ssid_found = false;
    bool pass_found = false;

    while (fgets(line, sizeof(line), f) != NULL) {
        // Remove trailing newline/carriage return
        char *newline = strchr(line, '\n');
        if (newline) *newline = '\0';
        newline = strchr(line, '\r');
        if (newline) *newline = '\0';

        if (strncmp(line, "SSID=", 5) == 0) {
            strncpy(ssid, line + 5, WIFI_SSID_MAX_LEN);
            ssid[WIFI_SSID_MAX_LEN] = '\0';
            ssid_found = true;
        } else if (strncmp(line, "PASSWORD=", 9) == 0) {
            strncpy(password, line + 9, WIFI_PASS_MAX_LEN);
            password[WIFI_PASS_MAX_LEN] = '\0';
            pass_found = true;
        }
    }

    fclose(f);

    if (!ssid_found || strlen(ssid) == 0) {
#ifdef CONFIG_ESP_WIFI_STA_SSID
        ESP_LOGI(TAG, "SSID not found in config file, falling back to sdkconfig");
        strncpy(ssid, CONFIG_ESP_WIFI_STA_SSID, WIFI_SSID_MAX_LEN);
        strncpy(password, CONFIG_ESP_WIFI_STA_PASSWORD, WIFI_PASS_MAX_LEN);
#else
        ESP_LOGW(TAG, "SSID not found or empty in config file");
        return ESP_ERR_NOT_FOUND;
#endif
    }

    if (!pass_found && strlen(password) == 0) {
        // Password can be empty for open networks
        password[0] = '\0';
    }

    ESP_LOGI(TAG, "Config read: SSID=%s", ssid);
    return ESP_OK;
}

esp_err_t write_wifi_config(const char *ssid, const char *password)
{
    FILE *f = fopen(CONFIG_FILE_PATH, "w");
    if (f == NULL) {
        ESP_LOGE(TAG, "Failed to open config file for writing");
        return ESP_FAIL;
    }

    fprintf(f, "SSID=%s\n", ssid);
    fprintf(f, "PASSWORD=%s\n", password);

    fclose(f);

    ESP_LOGI(TAG, "Config written: SSID=%s", ssid);
    return ESP_OK;
}

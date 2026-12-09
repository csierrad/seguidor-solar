/*
 * wifi_config_storage.h
 *
 *  Created on: Sep 27, 2026
 *      Author: carlos
 */

#ifndef WIFI_CONFIG_STORAGE_H
#define WIFI_CONFIG_STORAGE_H

#include "esp_err.h"

#define WIFI_SSID_MAX_LEN 32
#define WIFI_PASS_MAX_LEN 64

/**
 * @brief Initialize the SPIFFS filesystem
 * @return ESP_OK on success
 */
esp_err_t init_spiffs(void);

/**
 * @brief Read WiFi credentials from config file
 * @param ssid Buffer to store SSID (at least WIFI_SSID_MAX_LEN + 1 bytes)
 * @param password Buffer to store password (at least WIFI_PASS_MAX_LEN + 1 bytes)
 * @return ESP_OK if credentials were read successfully, ESP_ERR_NOT_FOUND if file doesn't exist
 */
esp_err_t read_wifi_config(char *ssid, char *password);

/**
 * @brief Write WiFi credentials to config file
 * @param ssid SSID string to save
 * @param password Password string to save
 * @return ESP_OK on success
 */
esp_err_t write_wifi_config(const char *ssid, const char *password);

#endif // WIFI_CONFIG_STORAGE_H

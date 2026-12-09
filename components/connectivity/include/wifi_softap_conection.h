#ifndef WIFI_SOFTAP_CONECTION_H
#define WIFI_SOFTAP_CONECTION_H

/**
 * @brief Start WiFi in SoftAP mode
 * @param wifi_already_initialized Set to true if esp_wifi_init() was already called (e.g. after a failed STA attempt)
 */
void start_wifi_ap(bool wifi_already_initialized);

#endif // WIFI_SOFTAP_CONECTION_H

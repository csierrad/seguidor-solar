#ifndef WIFI_STA_CONECTION_H
#define WIFI_STA_CONECTION_H

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1

/**
 * @brief Start WiFi in Station mode with the given credentials
 * @param ssid SSID of the network to connect to
 * @param password Password of the network
 * @return EventBits_t with WIFI_CONNECTED_BIT or WIFI_FAIL_BIT set
 */
EventBits_t start_wifi_sta(const char *ssid, const char *password);

#endif // WIFI_STA_CONECTION_H

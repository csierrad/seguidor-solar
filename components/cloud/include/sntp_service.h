#ifndef SNTP_SERVICE_H_
#define SNTP_SERVICE_H_

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Inicializa el servicio SNTP y crea la tarea programadora diaria (03:00).
 */
esp_err_t sntp_service_init(void);

/**
 * @brief Comprueba si la hora del sistema ya ha sido sincronizada con el servidor NTP.
 */
bool sntp_service_is_time_synced(void);

#ifdef __cplusplus
}
#endif

#endif /* SNTP_SERVICE_H_ */


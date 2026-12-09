#ifndef THINGSBOARD_CLIENT_H_
#define THINGSBOARD_CLIENT_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Arranca el cliente MQTT y la tarea que envía la telemetría del seguidor.
 */
void start_thingsboard_task(void);

/**
 * @brief Comprueba si el cliente MQTT está conectado con ThingsBoard.
 */
bool thingsboard_is_connected(void);

/**
 * @brief Solicita a ThingsBoard los atributos compartidos (firmware y configuración).
 */
void thingsboard_request_firmware_info(void);

/**
 * @brief Publica a ThingsBoard los atributos del cliente con el título y versión activa.
 */
void thingsboard_send_client_attributes(const char *title, const char *version);

/**
 * @brief Envía telemetría de estado del proceso OTA (DOWNLOADING, UPDATING, UPDATED, FAILED).
 */
void thingsboard_send_ota_telemetry(const char *state, const char *error_msg);

#ifdef __cplusplus
}
#endif

#endif /* THINGSBOARD_CLIENT_H_ */

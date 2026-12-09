#ifndef OTA_MANAGER_H_
#define OTA_MANAGER_H_

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Inicializa el subsistema OTA, evalúa el estado del bootloader (rollback)
 *        y prepara los bloqueos de gestión de consumo energético.
 */
esp_err_t ota_manager_init(void);

/**
 * @brief Valida la aplicación actual si se encontraba en estado PENDING_VERIFY
 *        y cancela el rollback automático en el bootloader.
 */
esp_err_t ota_manager_validate_app(void);

/**
 * @brief Comprueba si el firmware asignado en ThingsBoard es diferente al actual.
 *        Si lo es, lanza la tarea asíncrona de descarga e instalación OTA.
 *
 * @param target_title Título del paquete reportado por ThingsBoard
 * @param target_version Versión del paquete reportada por ThingsBoard
 * @return ESP_OK si la comprobación se procesó correctamente
 */
esp_err_t ota_manager_check_and_update(const char *target_title, const char *target_version);

/**
 * @brief Inicia de forma explícita la tarea de descarga e instalación OTA.
 *
 * @param title Título del firmware en ThingsBoard
 * @param version Versión del firmware a descargar
 */
esp_err_t ota_manager_start_update(const char *title, const char *version);

/**
 * @brief Indica si hay un proceso de actualización OTA en curso.
 */
bool ota_manager_is_running(void);

/**
 * @brief Devuelve la versión actual del firmware en ejecución.
 */
const char* ota_manager_get_current_version(void);

/**
 * @brief Devuelve el título o nombre del firmware en ejecución.
 */
const char* ota_manager_get_current_title(void);

#ifdef __cplusplus
}
#endif

#endif /* OTA_MANAGER_H_ */


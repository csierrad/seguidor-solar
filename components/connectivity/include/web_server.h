/*
 * web_server.h
 *
 *  Created on: Sep 27, 2026
 *      Author: carlos
 */

#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include "esp_http_server.h"

/**
 * @brief Start the configuration web server on port 80
 * @return Handle to the HTTP server, or NULL on failure
 */
httpd_handle_t start_webserver(void);

/**
 * @brief Stop the configuration web server
 * @param server Handle returned by start_webserver
 */
void stop_webserver(httpd_handle_t server);

#endif // WEB_SERVER_H

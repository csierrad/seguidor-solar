/*
 * web_server.c
 *
 *  Created on: Sep 27, 2026
 *      Author: carlos
 *
 *  Embedded HTTP server for WiFi configuration via browser
 */

#include <string.h>
#include "esp_log.h"
#include "esp_http_server.h"
#include "esp_system.h"
#include "wifi_config_storage.h"

static const char *TAG = "web_server";

/* HTML page with configuration form */
static const char config_page_html[] =
    "<!DOCTYPE html>"
    "<html>"
    "<head>"
    "<meta charset='UTF-8'>"
    "<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
    "<title>Configuración WiFi</title>"
    "<style>"
    "body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; "
    "background: #ffffff; color: #111111; display: flex; justify-content: center; "
    "align-items: center; min-height: 100vh; margin: 0; padding: 20px; box-sizing: border-box; }"
    ".container { width: 100%%; max-width: 360px; }"
    "h1 { font-size: 1.4em; font-weight: 600; margin-bottom: 24px; color: #111; text-align: left; }"
    "label { display: block; margin-bottom: 6px; font-size: 0.85em; font-weight: 500; color: #555; }"
    "input[type=text], input[type=password] { width: 100%%; padding: 10px 12px; margin-bottom: 16px; "
    "border: 1px solid #ccc; border-radius: 6px; background: #fff; color: #111; "
    "font-size: 0.95em; box-sizing: border-box; transition: border 0.2s; }"
    "input[type=text]:focus, input[type=password]:focus { outline: none; border-color: #111; }"
    "button { width: 100%%; padding: 12px; background: #111111; color: #ffffff; border: none; "
    "border-radius: 6px; font-size: 0.95em; font-weight: 500; cursor: pointer; transition: background 0.2s; }"
    "button:hover { background: #333333; }"
    ".info { color: #777; font-size: 0.8em; margin-top: 16px; line-height: 1.4; }"
    "</style>"
    "</head>"
    "<body>"
    "<div class='container'>"
    "<h1>Configuracion WiFi</h1>"
    "<form action='/configure' method='POST'>"
    "<label for='ssid'>Nombre de la red (SSID)</label>"
    "<input type='text' id='ssid' name='ssid' placeholder='SSID' required>"
    "<label for='password'>Contraseña</label>"
    "<input type='password' id='password' name='password' placeholder='Contraseña'>"
    "<button type='submit'>Guardar y Reiniciar</button>"
    "</form>"
    "<p class='info'>El ESP32 se reiniciara e intentara conectarse a la red configurada.</p>"
    "</div>"
    "</body>"
    "</html>";

/* HTML success page */
static const char success_page_html[] =
    "<!DOCTYPE html>"
    "<html>"
    "<head>"
    "<meta charset='UTF-8'>"
    "<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
    "<title>Configuración guardada</title>"
    "<style>"
    "body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif; "
    "background: #ffffff; color: #111111; display: flex; justify-content: center; "
    "align-items: center; min-height: 100vh; margin: 0; padding: 20px; box-sizing: border-box; }"
    ".container { width: 100%%; max-width: 360px; text-align: left; }"
    "h1 { font-size: 1.4em; font-weight: 600; color: #111; margin-bottom: 12px; }"
    "p { color: #555; font-size: 0.9em; line-height: 1.5; }"
    "</style>"
    "</head>"
    "<body>"
    "<div class='container'>"
    "<h1>Configuración guardada</h1>"
    "<p>El ESP32 se reiniciara en unos segundos e intentara conectarse a la red WiFi configurada.</p>"
    "</div>"
    "</body>"
    "</html>";

/* Handler for GET / — serves the config form */
static esp_err_t root_get_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, config_page_html, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

/**
 * @brief Decode a URL-encoded string in place
 */
static void url_decode(char *str)
{
    char *src = str;
    char *dst = str;
    while (*src) {
        if (*src == '+') {
            *dst++ = ' ';
            src++;
        } else if (*src == '%' && src[1] && src[2]) {
            char hex[3] = { src[1], src[2], '\0' };
            *dst++ = (char)strtol(hex, NULL, 16);
            src += 3;
        } else {
            *dst++ = *src++;
        }
    }
    *dst = '\0';
}

/**
 * @brief Extract a value for a given key from URL-encoded form data
 */
static esp_err_t extract_form_value(const char *data, const char *key, char *value, size_t max_len)
{
    char search_key[64];
    snprintf(search_key, sizeof(search_key), "%s=", key);

    const char *start = strstr(data, search_key);
    if (start == NULL) {
        value[0] = '\0';
        return ESP_ERR_NOT_FOUND;
    }

    start += strlen(search_key);
    const char *end = strchr(start, '&');

    size_t len;
    if (end) {
        len = end - start;
    } else {
        len = strlen(start);
    }

    if (len >= max_len) {
        len = max_len - 1;
    }

    strncpy(value, start, len);
    value[len] = '\0';

    url_decode(value);

    return ESP_OK;
}

/* Handler for POST /configure — receives credentials and restarts */
static esp_err_t configure_post_handler(httpd_req_t *req)
{
    char buf[256];
    int ret, remaining = req->content_len;

    if (remaining >= sizeof(buf)) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Content too long");
        return ESP_FAIL;
    }

    ret = httpd_req_recv(req, buf, remaining);
    if (ret <= 0) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to receive data");
        return ESP_FAIL;
    }
    buf[ret] = '\0';

    ESP_LOGI(TAG, "Received form data: %s", buf);

    char ssid[WIFI_SSID_MAX_LEN + 1] = {0};
    char password[WIFI_PASS_MAX_LEN + 1] = {0};

    extract_form_value(buf, "ssid", ssid, sizeof(ssid));
    extract_form_value(buf, "password", password, sizeof(password));

    if (strlen(ssid) == 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "SSID cannot be empty");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "New config: SSID=%s", ssid);

    /* Save credentials to SPIFFS */
    esp_err_t err = write_wifi_config(ssid, password);
    if (err != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to save config");
        return ESP_FAIL;
    }

    /* Send success page */
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, success_page_html, HTTPD_RESP_USE_STRLEN);

    /* Restart after a short delay so the response is sent */
    ESP_LOGI(TAG, "Restarting in 2 seconds...");
    vTaskDelay(pdMS_TO_TICKS(2000));
    esp_restart();

    return ESP_OK;
}

httpd_handle_t start_webserver(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;

    ESP_LOGI(TAG, "Starting web server on port %d", config.server_port);

    if (httpd_start(&server, &config) == ESP_OK) {
        /* Register GET / */
        httpd_uri_t root = {
            .uri = "/",
            .method = HTTP_GET,
            .handler = root_get_handler,
        };
        httpd_register_uri_handler(server, &root);

        /* Register POST /configure */
        httpd_uri_t configure = {
            .uri = "/configure",
            .method = HTTP_POST,
            .handler = configure_post_handler,
        };
        httpd_register_uri_handler(server, &configure);

        ESP_LOGI(TAG, "Web server started successfully");
        return server;
    }

    ESP_LOGE(TAG, "Error starting web server");
    return NULL;
}

void stop_webserver(httpd_handle_t server)
{
    if (server) {
        httpd_stop(server);
        ESP_LOGI(TAG, "Web server stopped");
    }
}

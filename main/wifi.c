//
// Created by as on 2026-06-16.
//

#include "wifi.h"

#include <esp_http_server.h>
#include <esp_log.h>
#include <esp_wifi.h>
#include <esp_wifi_default.h>
#include <string.h>
#include <driver/i2s_common.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "mic.h"

static const char *TAG = "wifi";

static void wifi_event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data){
    printf("Event nr: %ld!\n", event_id);
}

void init_wifi(void) {

    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));
    wifi_config_t wifi_config = {
        .ap = {
            .ssid = WLAN_SSID,
            .ssid_len = strlen(WLAN_SSID),
            .channel = 0,
            .password = "Lnq10Y9TLiv52Jow",
            .max_connection = 10,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {.required = true}
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

}

//This handler downloads the last recorded audio buffer
static esp_err_t get_root_handler(httpd_req_t *req) {

    //Stop the i2s task, so mic stops recording
    //This is so we're not writing in the buffer we're currently downloading
    vTaskSuspend(i2s_task);

    httpd_resp_set_type(req, "text/plain");

    //Use the audio buffer that is currently not written
    const uint8_t buf_to_use = current_aud_buf ? 0 : 1;

    //Download audio as chunks of 1s
    for (uint8_t c = 0; c<M_TIME_SEC; c++) {
        ESP_ERROR_CHECK(httpd_resp_send_chunk(req, (char*) &aud_buf[buf_to_use][c*M_SAMPLE_RATE*M_SAMPLE_SIZE], M_SAMPLE_RATE*M_SAMPLE_SIZE));
    }

    //Close the http connection
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send_chunk(req, NULL, 0));

    //Resume mic recording
    vTaskResume(i2s_task);

    //httpd_resp_send(req, resp_str, HTTPD_RESP_USE_STRLEN);

    return ESP_OK;

}

static const httpd_uri_t hello_world_uri= {
    .uri       = "/",
    .method    = HTTP_GET,
    .handler   = get_root_handler,
    .user_ctx  = NULL
};

httpd_handle_t start_webserver(){
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    //config.lru_purge_enable = true;

    if (httpd_start(&server, &config) == ESP_OK) {
        ESP_LOGI(TAG, "Server ok, registering the URI handlers...");
        httpd_register_uri_handler(server, &hello_world_uri);
        // To add additional route:
        // httpd_register_uri_handler(server, &handler_function);
        return server;
    }
    ESP_LOGI(TAG, "Error starting server");
    return NULL;
}
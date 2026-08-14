//
// Created by as on 2026-08-11.
//

#include "http.h"

#include <esp_log.h>
#include <sys/stat.h>

#include "freertos/task.h"

#include "ai_input.h"
#include "mel_spectrogram.h"


static const char *TAG = "http";

mic_t* mic = nullptr;
ai_input_t* http_ai_in = nullptr;

typedef struct {
    bool is_recording;
    bool is_ready_to_download;
} http_state_t;
http_state_t state = {.is_recording = false, .is_ready_to_download = false};

//This handler downloads the last recorded audio buffer
static esp_err_t get_aud_buf_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/plain");

    //Download audio as chunks of 1s
    for (uint8_t c = 0; c<M_TIME_SEC; c++) {
        ESP_ERROR_CHECK(httpd_resp_send_chunk(req, (char*) &http_ai_in->aud_buf[c*M_SAMPLE_RATE*M_SAMPLE_SIZE], M_SAMPLE_RATE*M_SAMPLE_SIZE));
    }

    //Close the http connection
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send_chunk(req, NULL, 0));

    return ESP_OK;
}

static esp_err_t get_mel_buf_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/plain");

    //Download audio as chunks of 1s
    for (int c = 0; c < http_ai_in->mel_num_of_frames; c++) {
        //TODO: check download with some kind of check sum
        ESP_ERROR_CHECK(httpd_resp_send_chunk(req, (char*) &http_ai_in->mel_spec[c*MEL_NUM_FILTERS], MEL_NUM_FILTERS*sizeof(float)));
    }

    //Close the http connection
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send_chunk(req, NULL, 0));

    return ESP_OK;
}

static esp_err_t get_status_handler(httpd_req_t *req) {
    char res[2048];
    snprintf(res, 2048, ""
                        "{\n"
                        "\t\"is_recording\": %s\n"
                        "\t\"is_ready_to_download\": %s\n"
                        "}\n",
                        state.is_recording ? "true" : "false",
                        state.is_ready_to_download ? "true" : "false");
    httpd_resp_send(req, res, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static esp_err_t get_start_record_handler(httpd_req_t *req) {
    http_ai_in = record_ai_input(mic);
    state.is_recording = true;
    state.is_ready_to_download = false;
    httpd_resp_send(req, "ok", HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static void done_processing_handler(ai_input_t* res) {
    state.is_recording = false;
    state.is_ready_to_download = true;
}

static esp_err_t get_stop_record_handler(httpd_req_t *req) {
    if(http_ai_in == nullptr) {
        httpd_resp_send(req, "err", HTTPD_RESP_USE_STRLEN);
        ESP_LOGE(TAG, "Called get_stop_record_handler when http_ai_in == nullptr");
        return ESP_FAIL;
    }

    state.is_recording = false;
    state.is_ready_to_download = false;
    http_ai_in->stop_recording(done_processing_handler);
    httpd_resp_send(req, "ok", HTTPD_RESP_USE_STRLEN);

    return ESP_OK;
}

static esp_err_t get_root_handler(httpd_req_t *req) {
    return ESP_OK;
}

static const httpd_uri_t stop_record_handler= {
    .uri       = "/stop",
    .method    = HTTP_GET,
    .handler   = get_stop_record_handler,
    .user_ctx  = NULL
};

static const httpd_uri_t start_record_handler= {
    .uri       = "/start",
    .method    = HTTP_GET,
    .handler   = get_start_record_handler,
    .user_ctx  = NULL
};

static const httpd_uri_t status_handler= {
    .uri       = "/status",
    .method    = HTTP_GET,
    .handler   = get_status_handler,
    .user_ctx  = NULL
};

static const httpd_uri_t aud_buf_handler= {
    .uri       = "/aud_buf",
    .method    = HTTP_GET,
    .handler   = get_aud_buf_handler,
    .user_ctx  = NULL
};

static const httpd_uri_t mel_buf_handler= {
    .uri       = "/mel_buf",
    .method    = HTTP_GET,
    .handler   = get_mel_buf_handler,
    .user_ctx  = NULL
};

httpd_handle_t start_webserver(mic_t* _mic){
    mic = _mic;
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    //config.lru_purge_enable = true;

    if (httpd_start(&server, &config) == ESP_OK) {
        ESP_LOGI(TAG, "Server ok, registering the URI handlers...");
        httpd_register_uri_handler(server, &aud_buf_handler);
        httpd_register_uri_handler(server, &mel_buf_handler);
        httpd_register_uri_handler(server, &status_handler);
        httpd_register_uri_handler(server, &start_record_handler);
        httpd_register_uri_handler(server, &stop_record_handler);
        return server;
    }
    ESP_LOGI(TAG, "Error starting server");
    return NULL;
}
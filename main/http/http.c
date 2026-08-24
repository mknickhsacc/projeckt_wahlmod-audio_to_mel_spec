//
// Created by as on 2026-08-11.
//

#include "http.h"

#include <esp_log.h>
#include <sys/stat.h>

#include "freertos/task.h"

#include "../ai_input.h"
#include "mel_spectrogram.h"
#include "serv_file.h"


/*
 * Provides endpoints to
 * - start/stop a recording
 * - get information about the recording and the following processing of the recorded data
 * - download the audio data and the processed mel spectrum
 * - a web page for recording/downloading in a browser
 */

static const char *TAG = "http";

///Holds the microphone interface
mic_t* mic = nullptr;
///Holds the recorded audio and processed mel buf
ai_input_t* http_ai_in = nullptr;

///Is provided in the status endpoint as json
typedef struct {
    bool is_recording;
    bool is_ready_to_download;
} http_state_t;
http_state_t state = {.is_recording = false, .is_ready_to_download = false};

///File holding the html document served on /
http_file_t* root_file = nullptr;

///This handler downloads the last recorded audio buffer
static esp_err_t get_aud_buf_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/plain");

    //The audio buf is downloaded in parts, 1s each
    size_t remaining_size = http_ai_in->aud_buf_size;
    //Iterate as long as there is some remaining size to download
    for (uint16_t c = 0; remaining_size>0; c++) {
        //On each iteration the user downloads one chunk (sample rate * sample size = 1s of audio data)
        constexpr uint32_t chunk = M_SAMPLE_RATE*M_SAMPLE_SIZE;
        //If the remaining size is smaller than one chunk, we're only downloading the remaining size
        const size_t size_to_send = (remaining_size < chunk) ? remaining_size : chunk;
        //Send one chunk of audio data to the user
        ESP_ERROR_CHECK(httpd_resp_send_chunk(req, (char*) &http_ai_in->aud_buf[c*chunk], size_to_send));
        //Subtract the send data from the remaining data
        remaining_size -= size_to_send;
    }

    //Close the http connection
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send_chunk(req, NULL, 0));

    return ESP_OK;
}

///Download the processed mel buffer
static esp_err_t get_mel_buf_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/plain");

    //Download audio as chunks of 1s
    for (int c = 0; c < http_ai_in->mel_num_of_frames; c++) {
        ESP_ERROR_CHECK(httpd_resp_send_chunk(req, (char*) &http_ai_in->mel_spec[c*MEL_NUM_FILTERS], MEL_NUM_FILTERS*sizeof(float)));
    }

    //Close the http connection
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send_chunk(req, NULL, 0));

    return ESP_OK;
}

///Get the status json from state var
static esp_err_t get_status_handler(httpd_req_t *req) {
    //1024b for the json answer, should be more than enough
    constexpr size_t buf_s = 1024;
    char res[buf_s];
    //Format the answer as json and print to the stack buf
    snprintf(res, buf_s, ""
                        "{\n"
                        "\t\"is_recording\": %s,\n"
                        "\t\"is_ready_to_download\": %s,\n"
                        "\t\"frames\": %d,\n"
                        "\t\"filters\": %d\n"
                        "}\n",
                        state.is_recording ? "true" : "false",
                        state.is_ready_to_download ? "true" : "false",
                        //The http_ai_in result may be unset by now, in this case print 0
                        http_ai_in ? http_ai_in->mel_num_of_frames : 0,
                        http_ai_in ? MEL_NUM_FILTERS : 0);
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send(req, res, HTTPD_RESP_USE_STRLEN));
    return ESP_OK;
}

///Endpoint to start the audio recording
static esp_err_t get_start_record_handler(httpd_req_t *req) {
    //Use the ai_input sys to start the recording
    http_ai_in = record_ai_input(mic);
    //Set the state presented in the /state endpoint
    state.is_recording = true;
    state.is_ready_to_download = false;
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send(req, "ok", HTTPD_RESP_USE_STRLEN));
    return ESP_OK;
}

///This handler is called when the audio recording is stopped
///and the audio buf has been processed to a mel spectrum
static void done_processing_handler(ai_input_t* res) {
    state.is_recording = false;
    state.is_ready_to_download = true;
}

///Stops the recording and starts processing the audio buf to a mel spec
static esp_err_t get_stop_record_handler(httpd_req_t *req) {
    if(http_ai_in == nullptr) {
        httpd_resp_send(req, "err", HTTPD_RESP_USE_STRLEN);
        ESP_LOGE(TAG, "Called get_stop_record_handler when http_ai_in == nullptr");
        return ESP_FAIL;
    }

    state.is_recording = false;
    state.is_ready_to_download = false;
    //Stop the recording and pass a callback to signal that
    //the processing is done and the mel spec can be downloaded using the /status page
    http_ai_in->stop_recording(done_processing_handler);
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send(req, "ok", HTTPD_RESP_USE_STRLEN));
    return ESP_OK;
}

///Serve a html/js page that allows to use the other endpoints in a browser
static esp_err_t get_root_handler(httpd_req_t *req) {
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send(req, root_file->file, root_file->len));
    return ESP_OK;
}

static const httpd_uri_t stop_record_handler = {
    .uri       = "/stop",
    .method    = HTTP_GET,
    .handler   = get_stop_record_handler,
    .user_ctx  = NULL
};

static const httpd_uri_t start_record_handler = {
    .uri       = "/start",
    .method    = HTTP_GET,
    .handler   = get_start_record_handler,
    .user_ctx  = NULL
};

static const httpd_uri_t status_handler = {
    .uri       = "/status",
    .method    = HTTP_GET,
    .handler   = get_status_handler,
    .user_ctx  = NULL
};

static const httpd_uri_t aud_buf_handler = {
    .uri       = "/aud_buf",
    .method    = HTTP_GET,
    .handler   = get_aud_buf_handler,
    .user_ctx  = NULL
};

static const httpd_uri_t mel_buf_handler = {
    .uri       = "/mel_buf",
    .method    = HTTP_GET,
    .handler   = get_mel_buf_handler,
    .user_ctx  = NULL
};

static const httpd_uri_t root_handler = {
    .uri       = "/",
    .method    = HTTP_GET,
    .handler   = get_root_handler,
    .user_ctx  = NULL
};

///Starts the web server and register the urls to their handlers
httpd_handle_t start_webserver(mic_t* _mic){
    mic = _mic;

    ///Load the html file for /
    mount();
    root_file = init_file("/mnt/index.html");
    umount();

    //Create the http server
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    //Remove open sockets if we hit the limit
    config.lru_purge_enable = true;
    config.max_open_sockets = 7;

    //Start the server end register all handlers
    if (httpd_start(&server, &config) == ESP_OK) {
        ESP_LOGI(TAG, "Server ok, registering the URI handlers...");
        httpd_register_uri_handler(server, &root_handler);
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
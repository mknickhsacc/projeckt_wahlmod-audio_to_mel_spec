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
#include "../../../../../tools/esp-idf/v6.0.1/esp-idf/components/esp_timer/include/esp_timer.h"


/*
 * Provides endpoints to
 * - start/stop a recording
 * - get information about the recording and the following processing of the recorded data
 * - download the audio data and the processed mel spectrum
 * - a web page for recording/downloading in a browser
 */

static const char *TAG = "http";

static void process_mel(void* arg);

atomic_bool mel_ready = true;

size_t upload_buf_size = 0;
char* upload_buf = nullptr;

float* mel_buff = nullptr;
size_t mel_buff_size = 0;

TaskHandle_t process_mel_task = nullptr;

///File holding the html document served on /
http_file_t* root_file = nullptr;

///This handler downloads the last recorded audio buffer
static esp_err_t get_aud_buf_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/plain");

    //The audio buf is downloaded in parts, 1s each
    size_t remaining_size = upload_buf_size;
    //Iterate as long as there is some remaining size to download
    for (uint16_t c = 0; remaining_size>0; c++) {
        //On each iteration the user downloads one chunk (sample rate * sample size = 1s of audio data)
        constexpr uint32_t chunk = M_SAMPLE_RATE*M_SAMPLE_SIZE;
        //If the remaining size is smaller than one chunk, we're only downloading the remaining size
        const size_t size_to_send = (remaining_size < chunk) ? remaining_size : chunk;
        //Send one chunk of audio data to the user
        ESP_ERROR_CHECK(httpd_resp_send_chunk(req, (char*) &upload_buf[c*chunk], size_to_send));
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

    int mel_frames = mel_spectrogram_num_frames(M_SINGLE_BUF_SIZE);
    ESP_LOGI(TAG, "Downloading mel frames: %d", mel_frames);
    //Download audio as chunks of 1s
    for (int c = 0; c < mel_frames; c++) {
        ESP_ERROR_CHECK(httpd_resp_send_chunk(req, (char*) &mel_buff[c*MEL_NUM_FILTERS], MEL_NUM_FILTERS*sizeof(float)));
    }

    //Close the http connection
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send_chunk(req, NULL, 0));

    return ESP_OK;
}

esp_err_t upload_post_handler(httpd_req_t *req) {

    mel_ready = false;

    if(upload_buf == nullptr) {
        //sizeof(float) * MEL_NUM_FILTERS *  mel_spectrogram_num_frames(M_SINGLE_BUF_SIZE)
        upload_buf_size = M_SINGLE_BUF_SIZE;
        upload_buf = malloc(upload_buf_size);
        if(upload_buf == nullptr) {
            ESP_LOGE(TAG, "Failed to alloc upload buf");
            return ESP_FAIL;
        }
    }


    ESP_LOGI(TAG, "Receiving file, content length: %d", req->content_len);

    int received = 0;
    int remaining_upload_size = req->content_len;
    char* upload_buf_pos = upload_buf;
    size_t remaining_space_in_buffer = upload_buf_size;

    // Stream the data from the socket into the file in chunks
    while (remaining_upload_size > 0) {
        // Read from the request buffer safely

        if(remaining_space_in_buffer < remaining_upload_size) {
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Upload buffer to small");
            return ESP_FAIL;
        }

        size_t chunk_size = remaining_space_in_buffer > 1024 ? 1024 : remaining_space_in_buffer;
        if(chunk_size > remaining_upload_size)
            chunk_size = remaining_upload_size;

        if ((received = httpd_req_recv(req, upload_buf_pos, chunk_size)) <= 0) {
            if (received == HTTPD_SOCK_ERR_TIMEOUT) {
                // Retry if it's just a temporary socket timeout
                continue;
            }
            ESP_LOGE(TAG, "File reception failed!");

            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to receive file");
            return ESP_FAIL;
        }

        upload_buf_pos += received;
        remaining_space_in_buffer -= received;
        remaining_upload_size -= received;
    }

    ESP_LOGI(TAG, "File reception complete");

    // Send success response
    httpd_resp_set_status(req, "200 OK");
    httpd_resp_sendstr(req, "File uploaded successfully!");


    xTaskCreate(process_mel, "process_mel", 2048, NULL, 5, &process_mel_task);

    return ESP_OK;
}

static void process_mel(void* arg) {

    int number_of_mel_frames = 0;

    if(mel_buff == nullptr) {
        mel_buff_size = sizeof(float) * MEL_NUM_FILTERS *  mel_spectrogram_num_frames(M_SINGLE_BUF_SIZE);
        mel_buff = malloc(mel_buff_size);
        if(mel_buff == nullptr)
            ESP_LOGE(TAG, "Failed to alloc mel buf");
    }

    uint64_t start_time = esp_timer_get_time();
    //Create mel spectrogram
    const esp_err_t err = mel_spectrogram_compute((const uint8_t*) upload_buf, upload_buf_size, mel_buff, &number_of_mel_frames);
    uint64_t end_time = esp_timer_get_time();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mel_spectrogram_compute failed: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "Mel spec generation took: %lldµs", end_time - start_time);
    ESP_LOGI(TAG, "Mel frames: %d", number_of_mel_frames);

    mel_ready = true;

    vTaskDelete(nullptr);
}

///Get the status json from state var
static esp_err_t get_status_handler(httpd_req_t *req) {
    //1024b for the json answer, should be more than enough
    constexpr size_t buf_s = 1024;
    char res[buf_s];
    //Format the answer as json and print to the stack buf
    snprintf(res, buf_s, "%s\n", mel_ready ? "true" : "false");
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send(req, res, HTTPD_RESP_USE_STRLEN));
    return ESP_OK;
}


///Serve a html/js page that allows to use the other endpoints in a browser
static esp_err_t get_root_handler(httpd_req_t *req) {
    ESP_ERROR_CHECK(httpd_resp_set_hdr(req, "Connection", "close"));
    ESP_ERROR_CHECK(httpd_resp_send(req, root_file->file, root_file->len));
    return ESP_OK;
}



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

static const httpd_uri_t upload_handler = {
    .uri = "/upload",
    .method = HTTP_POST,
    .handler = upload_post_handler,
    .user_ctx = NULL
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
httpd_handle_t start_webserver(){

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
        httpd_register_uri_handler(server, &mel_buf_handler);
        httpd_register_uri_handler(server, &status_handler);
        httpd_register_uri_handler(server, &upload_handler);
        httpd_register_uri_handler(server, &aud_buf_handler);
        return server;
    }
    ESP_LOGI(TAG, "Error starting server");
    return NULL;
}
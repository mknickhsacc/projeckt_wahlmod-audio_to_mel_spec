#include <esp_event.h>
#include <esp_http_server.h>
#include <esp_wifi_default.h>
#include <mel_spectrogram.h>
#include <nvs_flash.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "sdkconfig.h"

#include "esp_vfs.h"
#include "esp_vfs_fat.h"


#include "mic.h"
#include "wifi.h"
#include "http/http.h"

///home/as/tools/esp-idf/v6.0.1/esp-idf/export.sh

static const char *TAG = "main";

void process_aud_buf(void *args);

float* mel_buf;


void app_main(void) {





    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    ESP_ERROR_CHECK(mel_spectrogram_init());

    init_wifi();
    mic_t* mic = mic_init();
    start_webserver(mic);

    /*
    mel_buf = malloc(sizeof(float) * MEL_NUM_FILTERS *  mel_spectrogram_num_frames(M_SINGLE_BUF_SIZE));
    if (!mel_buf)
        ESP_LOGE(TAG, "Can't alloc mel buf");

    i2s_init(process_aud_buf);
*/


    while(1)
        vTaskDelay(500 / portTICK_PERIOD_MS);

}

/*
void process_aud_buf(void *args) {
    bool *done_processing = args;



    int num_frames = 0;
    esp_err_t err = mel_spectrogram_compute(aud_buf[current_aud_buf], M_SINGLE_BUF_SIZE, mel_buf, &num_frames);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mel_spectrogram_compute failed: %s", esp_err_to_name(err));
        return;
    }

    ESP_LOGI(TAG, "Got %d frames x %u mel bands", num_frames, MEL_NUM_FILTERS);

    // mel[f * MEL_NUM_FILTERS + m] = log-mel energy of frame f, band m
    for (int f = 0; f < 3 && f < num_frames; f++) {
        char line[256];
        int pos = 0;
        for (unsigned m = 0; m < MEL_NUM_FILTERS; m++) {
            pos += snprintf(line + pos, sizeof(line) - pos, "%6.1f ", mel_buf[f * MEL_NUM_FILTERS + m]);
        }
        ESP_LOGI(TAG, "frame %d: %s", f, line);
    }


    ESP_LOGI(TAG, "Processed 10s");


    *done_processing = true;
    vTaskDelete(nullptr);
}*/
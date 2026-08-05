//
// Created by as on 2026-06-16.
//

#include "mic.h"

#include <esp_err.h>
#include <esp_log.h>
#include <stddef.h>
#include <driver/i2s_common.h>
#include <driver/i2s_std.h>
#include <hal/i2s_types.h>

static const char *TAG = "mic";

static void i2s_read_task(void *args);

//I2S connection to the mic
static i2s_chan_handle_t chan;
//Two audio buffers, one will be filled, if it's full the other one gets filled, if it is full the first buffer gets overwritten agagin
uint8_t* aud_buf[2];
//That is the audio buf index that is currently been written to
uint8_t current_aud_buf = 0;
TaskHandle_t i2s_task;

void (*_audio_buffer_ready)(void*);
TaskHandle_t process_audio_buf_task;
bool done_processing_audio_buf = true;

//Init audio buffer and start i2s read
void i2s_init(void (*audio_buffer_ready)(void*)) {
    _audio_buffer_ready = audio_buffer_ready;


    //Alloc both audio buffers and fill them with a patter, so its visible (in gdb) if no audio data has been written to them
    for (int8_t i = 0; i<2; i++) {
        aud_buf[i] = malloc(M_SINGLE_BUF_SIZE);

        if (aud_buf[i] == NULL) {
            ESP_LOGE(TAG, "Buf == 0: i %d can't alloc audio buf", i);
            ESP_ERROR_CHECK(1);
        }

        //Write 5678567... to the buffer
        for (uint32_t c = 0; c<M_SINGLE_BUF_SIZE; c++) {
            switch (c%4) {
                case 0:
                    aud_buf[i][c] = 5;
                    break;
                case 1:
                    aud_buf[i][c] = 6;
                    break;
                case 2:
                    aud_buf[i][c] = 7;
                    break;
                case 3:
                    aud_buf[i][c] = 8;
                    break;
                default:
                    aud_buf[i][c] = 9;
                    break;
            }
        }
    }

    //Init the i2s connection
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO,I2S_ROLE_MASTER);
    ESP_ERROR_CHECK(i2s_new_channel(&chan_cfg, NULL, &chan));
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(M_SAMPLE_RATE),
        .slot_cfg = I2S_STD_MSB_SLOT_DEFAULT_CONFIG(
            //Sample size is in bit here, so we're multiplying the byte size by 8
            M_SAMPLE_SIZE*8,
            I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .ws = GPIO_NUM_10,
            .din = GPIO_NUM_11,
            .bclk = GPIO_NUM_12,
            .dout = I2S_GPIO_UNUSED,
            .mclk = I2S_GPIO_UNUSED,
            .invert_flags = {
                .ws_inv = false,
                .bclk_inv = false,
                .mclk_inv = false
            }
        }
    };

    std_cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_384;

    ESP_ERROR_CHECK(i2s_channel_init_std_mode(chan, &std_cfg));

    //Start the task that reads the mic/writes the buffers
    xTaskCreate(i2s_read_task, "i2s_read_task", 8192, NULL, 5, &i2s_task);
}

//Writes to the audio buffer
//In one buffer is full, switch to the other
static void i2s_read_task(void *args) {
    printf("i2s_read_task started\n");

    //Enable i2s channel
    ESP_ERROR_CHECK(i2s_channel_enable(chan));

    //First one sec of audio data gets read into this buffer, than it gets copied to the "real" audio buffers
    char* buf = malloc(M_TMP_BUF_SIZE);

    //This points to the position in the "real" audio buffer we're currently writing
    size_t aud_buf_wp = 0;

    while (1) {

        //The size in bytes that got read from the i2s connection
        size_t n;
        //Read from the i2s chan into buf, 1s of audio gets read, so timeout is 1.2s
        if (i2s_channel_read(chan, buf, M_TMP_BUF_SIZE, &n, 1200) == ESP_OK) {
            //We requested M_TMP_BUF_SIZE bytes, when a different amount got read this is an error
            if (n != M_TMP_BUF_SIZE)
                ESP_LOGI(TAG, "Error: read wrong num of bytes");
            else {

                //The data we read is in two channel format, so alternating samples from the right and left channel
                //Meaning 3Bytes (24Bit sample size) are valid, the next 3Byte are from a non-existing channel (will be of 0 value)
                //and the next 3Bytes are valid again, and so on
                //Iterate over all read bytes
                for (size_t c = 0; c<n; c++) {

                    //We've one sample from the left and one from the right channel, so 6Bytes in total
                    //Index 0,1,2 are valid (first channel), 3,4,5 aren't (second, non-existing channel)
                    //So read only if index of mod 6 <= 2
                    if (c%6 <= 2 && aud_buf_wp < M_SINGLE_BUF_SIZE) {
                        //We're writing in the current audio buf
                        aud_buf[current_aud_buf][aud_buf_wp++] = buf[c];
                    } else if (aud_buf_wp >= M_SINGLE_BUF_SIZE) {
                        //If the current audio buf is full, switch buffers
                        current_aud_buf = current_aud_buf ? 0 : 1;
                        aud_buf_wp = 0;
                        //
                        if (!done_processing_audio_buf) {
                            ESP_LOGI(TAG, "Error: Next audio buf is ready but previous has not been processed");
                        }
                        done_processing_audio_buf = false;
                        xTaskCreate(_audio_buffer_ready, "process_aud_buf", 4096, &done_processing_audio_buf, 5, &process_audio_buf_task);
                    } else if (buf[c] != 0) {
                        //If there is a byte that is != 0 in one of the bytes we're skipped because they belong to the non-existing channel
                        //we did something wrong and probably skipped the wrong bytes
                        ESP_LOGI(TAG, "Error: One of the skipped bytes from the other lr audio channel hods a value");
                        ESP_ERROR_CHECK(1);
                    }

                }

            }
        } else
            printf("Read Task: i2s read failed\n");
        //We've to have a small wait (10 ticks) in this case, to give the rtos an option to schedule
        vTaskDelay(10);
    }
}

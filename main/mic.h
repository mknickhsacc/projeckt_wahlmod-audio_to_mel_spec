//
// Created by as on 2026-06-16.
//

#ifndef BLINK_MIC_H
#define BLINK_MIC_H

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdint.h>

#include <hal/i2s_types.h>

//Audio sample rate for recording, should be a normal sample rate 8k, 16k, 22.05k, 48k
#define M_SAMPLE_RATE 22050u
//Size of one audio sample in bytes
#define M_SAMPLE_SIZE (I2S_DATA_BIT_WIDTH_24BIT / 8)
//The size of one audio buffer in seconds
#define M_TIME_SEC 10
//The size of one audio buffer
#define M_SINGLE_BUF_SIZE (M_SAMPLE_RATE * M_SAMPLE_SIZE * M_TIME_SEC)
//This is the size of the temp audio buf, this buf is used to receive data from i2s and then write it to the "real" buf
//This is needed because the i2s channel sends data for two channels (left and reight) and only one of the is valid
//Meaning we've to copy 3Bytes/1Sample (when 24Bit sample size) and that skip the next 3Bytes/1Sample
#define M_TMP_BUF_SIZE (M_SAMPLE_RATE * M_SAMPLE_SIZE * 2)


extern uint8_t* aud_buf[];
extern uint8_t current_aud_buf;
extern TaskHandle_t i2s_task;

void i2s_init(void (*audio_buffer_ready)(void*));

#endif //BLINK_MIC_H
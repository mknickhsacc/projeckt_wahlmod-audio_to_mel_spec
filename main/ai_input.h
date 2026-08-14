//
// Created by as on 2026-08-11.
//

#ifndef BLINK_AI_INPUT_H
#define BLINK_AI_INPUT_H

#include <stdatomic.h>
#include <stdint.h>

#include "mic.h"

struct ai_input_s {
    mic_t* mic;
    uint8_t* aud_buf;
    size_t aud_buf_size;
    float* mel_spec;
    int mel_num_of_frames;
    TaskHandle_t process_mel_task;

    void (*stop_recording)(void (*finished_processing_handler)(struct ai_input_s*));
};

typedef struct ai_input_s ai_input_t;

ai_input_t* record_ai_input(mic_t* mic);

#endif //BLINK_AI_INPUT_H
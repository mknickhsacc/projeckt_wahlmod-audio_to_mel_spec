//
// Created by as on 2026-08-11.
//

#include "ai_input.h"

#include <esp_log.h>
#include <stdlib.h>

#include "mic.h"
#include "mel_freq_spec/mel_spectrogram.h"

const char* TAG = "ai_input";

ai_input_t* ai_in = nullptr;

/**
 * Will be called as part of ai_in.stop_recording(handler)
 * Stops the audio recording and starts the mel processing
 * calls handler when mel processing finished
 * @param arg handler to receive the aud buf and mel data
 */
static void stop_aud_and_process_mel(void* arg) {

    void(*finished_processing_handler)(struct ai_input_s*) = arg;

    if(ai_in == nullptr)
        ESP_LOGE(TAG, "Called stop_recording when ai_in was null");

    //Stop audio recording
    const aud_buf_info_t aud = mic_stop_recording(ai_in->mic);
    ai_in->aud_buf = ai_in->mic->aud_buf;
    ai_in->aud_buf_size = ai_in->mic->aud_buf_size;

    //Create mel spectrogram
    const esp_err_t err = mel_spectrogram_compute(aud.aud_buf, aud.aud_buf_size, ai_in->mel_spec, &ai_in->mel_num_of_frames);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mel_spectrogram_compute failed: %s", esp_err_to_name(err));
        return;
    }

    //Return results
    finished_processing_handler(ai_in);
    vTaskDelete(nullptr);
}

///Just calls stop_aud_and_process_mel in a new task
void stop_recording(void (*finished_processing_handler)(struct ai_input_s*)) {
    xTaskCreate(stop_aud_and_process_mel, "process_mel", 2048, finished_processing_handler, 5, &ai_in->process_mel_task);
}

/**
 * Starts audio recording on mic and returns ai_input_t that can be used to stop audio recording
 * and set an eventhandler for the processed data
 * @param mic mic_t used to record audio
 * @return ai_input_t->stop_recording(result_handler) used to end audio recording and start processing audio data to mel spectrum
 */
ai_input_t* record_ai_input(mic_t* mic) {
    if(ai_in == nullptr) {
        ai_in = malloc(sizeof(ai_input_t));
        if(ai_in == nullptr)
            ESP_LOGE(TAG, "Can't alloc ai_input_t");
        else
            ai_in->mel_spec = nullptr;
    }

    ai_in->mic = mic;

    if(ai_in->mel_spec == nullptr)
        ai_in->mel_spec = malloc(sizeof(float) * MEL_NUM_FILTERS *  mel_spectrogram_num_frames(M_SINGLE_BUF_SIZE));
    if(ai_in->mel_spec == nullptr)
        ESP_LOGE(TAG, "Can't alloc ai_input_t.mel_spec");

    if(mic_start_recording(mic)) {
        ai_in->stop_recording = stop_recording;
        return ai_in;
    }
    return nullptr;
}


/*Use like the following

void handle_result(ai_input_t* res) {
    res->mel_spec;
    res->mel_num_of_frames;

    res->aud_buf;
    res->aud_buf_size;
}

void test() {
    mic_t* mic = mic_init();
    ai_input_t* a = record_ai_input(mic);
    a->stop_recording(handle_result);
}
*/





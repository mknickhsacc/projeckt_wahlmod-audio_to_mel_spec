idf_component_register(SRCS "main.c" "wifi.c" "mic.c" mel_freq_spec/mel_spectrogram.c mel_freq_spec/mel_spectrogram.h
                       INCLUDE_DIRS "." "mel_freq_spec"
                       REQUIRES esp_psram esp_driver_i2s esp_driver_uart esp_driver_gpio esp_event nvs_flash esp_wifi esp_http_server)

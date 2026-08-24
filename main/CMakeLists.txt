idf_component_register(SRCS "main.c" "wifi.c" mic.c ai_input.c ai_input.h http/http.c http/serv_file.c mel_freq_spec/mel_spectrogram.c
                       INCLUDE_DIRS "." "mel_freq_spec"
                       REQUIRES vfs fatfs esp_psram esp_driver_i2s esp_driver_uart esp_driver_gpio esp_event nvs_flash esp_wifi esp_http_server)

fatfs_create_rawflash_image(storage ../fatfs FLASH_IN_PROJECT PRESERVE_TIME)


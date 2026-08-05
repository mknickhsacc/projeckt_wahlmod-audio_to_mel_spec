//
// Created by as on 2026-06-16.
//

#ifndef BLINK_WIFI_H
#define BLINK_WIFI_H

#define WLAN_SSID "DWTEST"

#include <esp_http_server.h>

void init_wifi(void);
httpd_handle_t start_webserver();


#endif //BLINK_WIFI_H
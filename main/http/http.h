//
// Created by as on 2026-08-11.
//

#ifndef BLINK_HTTP_H
#define BLINK_HTTP_H

#include <esp_http_server.h>
#include "../mic.h"

httpd_handle_t start_webserver(mic_t* mic);

#endif //BLINK_HTTP_H
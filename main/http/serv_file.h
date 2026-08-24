//
// Created by as on 2026-08-16.
//

#ifndef BLINK_SERV_FILE_H
#define BLINK_SERV_FILE_H
#include <esp_log.h>
#include <stddef.h>

///Represents a file that will be served over http
typedef struct {
    ///Path to the file
    char* file;
    ///Actual file content
    char* buf;
    ///Length of the file/buf
    size_t len;
} http_file_t;

http_file_t* init_file(const char* path);

void mount();

void umount();

#endif //BLINK_SERV_FILE_H
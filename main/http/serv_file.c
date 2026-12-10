//
// Created by as on 2026-08-16.
//

#include "serv_file.h"

#include <esp_vfs_fat.h>
#include <sys/stat.h>

/*
 * Used to serve files over http from the nor flash partition
 */

static const char* TAG = "serv_file";

///Signals if the nor flash is currently mounted
bool is_mounted = false;

///Mount the storage nor flash partition to /mnt
void mount() {
    if(is_mounted)
        ESP_LOGE(TAG, "FS already mounted, can't mount again");
    const esp_vfs_fat_mount_config_t mount_config = {
        .max_files = 4,
        .format_if_mount_failed = false,
        .allocation_unit_size = CONFIG_WL_SECTOR_SIZE,
        .use_one_fat = false,
    };
    ESP_ERROR_CHECK(esp_vfs_fat_spiflash_mount_ro("/mnt", "storage", &mount_config));
    is_mounted = true;
}

///Unmount the nor flash partition from /mnt
void umount() {
    if(!is_mounted)
        ESP_LOGE(TAG, "FS already unmounted, can't unmount again");
    ESP_ERROR_CHECK(esp_vfs_fat_spiflash_unmount_ro("/mnt", "storage"));
    is_mounted = false;
}

/**
 * Get a heep allocated http_file_t that holds a file to provide over http
 * @param path path to the file including /mnt/
 * @return heep allocated http_file_t
 */
http_file_t* init_file(const char* path) {
    if(!is_mounted)
        ESP_LOGE(TAG, "FS must be mounted before reading files");

    //Malloc the resulting http_file_t
    http_file_t* res = malloc(sizeof(http_file_t));
    if(!res)
        ESP_LOGE(TAG, "Can't alloc http_file_t");

    //Save to file path
    res->file = strdup(path);

    //Get the file size
    struct stat st;
    if (stat(path, &st) == 0)
        res->len = st.st_size;
    else
        ESP_LOGE(TAG, "Can't get file size for file: %s", path);

    //Allocate a buf for the file
    res->file = malloc(res->len);
    if(!res->file)
        ESP_LOGE(TAG, "Can't allocate buffer for: %s", path);

    //Read to file to the buffer
    FILE* f = fopen(path, "r");
    if(fread(res->file, 1, res->len, f) != res->len)
        ESP_LOGE(TAG, "Reading file: %s, failed %u:%u", path, 1, res->len);
    fclose(f);

    return res;
}

#pragma once
#include <stdint.h>
#include <stddef.h>
typedef uint32_t nvs_handle_t;
typedef int esp_err_t;
enum { ESP_OK=0,ESP_ERR_NVS_NOT_FOUND=1,ESP_FAIL=2,NVS_READONLY=3,NVS_READWRITE=4 };
esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *handle);
esp_err_t nvs_set_blob(nvs_handle_t h,const char *name,const void *value,size_t n);
esp_err_t nvs_get_blob(nvs_handle_t h,const char *name,void *value,size_t *n);
esp_err_t nvs_commit(nvs_handle_t h);
void nvs_close(nvs_handle_t h);

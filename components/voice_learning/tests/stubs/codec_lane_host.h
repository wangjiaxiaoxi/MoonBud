#pragma once
#include "esp_err.h"
#include "freertos/queue.h"
typedef void *SemaphoreHandle_t;
enum {portMAX_DELAY=100000, eSuspended=3, eRunning=0};
#define ESP_LOGI(tag,format,arg) ((void)(arg))
TaskHandle_t xTaskGetCurrentTaskHandle(void);
int xTaskCreateWithCaps(void (*entry)(void*),const char *,size_t,void *,int,TaskHandle_t *,unsigned);
void vTaskDeleteWithCaps(TaskHandle_t task);
void vTaskSuspend(TaskHandle_t task);
int eTaskGetState(TaskHandle_t task);
unsigned uxTaskGetStackHighWaterMark(TaskHandle_t task);
uint8_t *pxTaskGetStackStart(TaskHandle_t task);
bool esp_ptr_external_ram(void *address);
SemaphoreHandle_t xSemaphoreCreateBinary(void);
int xSemaphoreTake(SemaphoreHandle_t sem,int time);
int xSemaphoreGive(SemaphoreHandle_t sem);
void vSemaphoreDelete(SemaphoreHandle_t sem);

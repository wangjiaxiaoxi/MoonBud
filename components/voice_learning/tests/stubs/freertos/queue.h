#pragma once
#include "esp_err.h"
typedef struct { void *slots[128];unsigned count; } *QueueHandle_t;
QueueHandle_t xQueueCreate(size_t count,size_t size);
int xQueueSend(QueueHandle_t q,void *value,int timeout);
int xQueueReceive(QueueHandle_t q,void *value,int timeout);
void vQueueDelete(QueueHandle_t q);
void vTaskDelay(int ms);

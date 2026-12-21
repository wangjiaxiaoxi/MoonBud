#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef int esp_err_t;
typedef int portMUX_TYPE;
typedef void *TaskHandle_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_INVALID_ARG 1
#define ESP_ERR_INVALID_STATE 2
#define ESP_ERR_NO_MEM 3
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define pdTRUE 1
#define pdPASS 1
#define pdMS_TO_TICKS(x) ((x))
#define portMUX_INITIALIZER_UNLOCKED 0
#define taskENTER_CRITICAL(x) ((void)(x))
#define taskEXIT_CRITICAL(x) ((void)(x))
#define ulTaskNotifyTake(clear, timeout) 1
#define xTaskNotifyGive(t) ((void)(t))
#ifdef VL_TEST_TASK_STACK
static size_t test_task_stack[4],test_create_calls;
#endif
static inline int xTaskCreate(void (*entry)(void *), const char *name, size_t stack, void *arg, int priority, TaskHandle_t *out) {
#ifdef VL_TEST_TASK_STACK
    if(test_create_calls<4)test_task_stack[test_create_calls++]=stack;
#endif
    (void)entry; (void)name; (void)stack; (void)arg; (void)priority; *out=(TaskHandle_t)1;return pdPASS;
}
int64_t esp_timer_get_time(void);
void *heap_caps_calloc(size_t,size_t,int);
void heap_caps_free(void *);

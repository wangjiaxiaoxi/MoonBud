#pragma once
#define ESP_LOG_NONE 0
#define esp_log_level_set(tag,level) ((void)0)

#ifdef XZ_TEST_WSS_TRACE
void test_wss_log(const char *,const char *,...);
#define ESP_LOGI(...) test_wss_log(__VA_ARGS__)
#define ESP_LOGW(...) test_wss_log(__VA_ARGS__)
#endif

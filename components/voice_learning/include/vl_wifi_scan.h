#pragma once
#include <stdint.h>

/* Worker-only calls. A result is usable for display/selection, not permission
 * to connect. No BSSIDs, credentials, histories or persistent state. */
typedef enum {
    VL_SCAN_RADIO_BUSY, VL_SCAN_RADIO_ERROR, VL_SCAN_RADIO_PENDING, VL_SCAN_RADIO_DONE
} vl_scan_radio_status_t;
typedef struct {
    char ssid[33];
    int8_t rssi;
    uint8_t channel,security;
} vl_scan_radio_result_t;
enum { VL_SCAN_RADIO_MAX=40 };
vl_scan_radio_status_t vl_wifi_scan_begin(void);
vl_scan_radio_status_t vl_wifi_scan_take(vl_scan_radio_result_t *out,unsigned cap,unsigned *count);
void vl_wifi_scan_cancel(void);

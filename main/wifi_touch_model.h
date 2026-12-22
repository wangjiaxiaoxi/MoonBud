#pragma once
#include "vl_network.h"
/* This is the only Wi-Fi wizard data inside mb_view_t (copied to the
 * framebuffer state). The password itself stays in the input buffer. */
typedef struct {
    vl_scan_info_t scan;
    uint8_t list_page,selected,bank;
    uint8_t length;
    vl_link_issue_t issue;
    bool reveal,valid_input,denied,manual,editing_name;
    char name[VL_WIFI_SSID_BYTES+1];
} mb_wifi_view_t;

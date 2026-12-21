#pragma once
#include <stdbool.h>
/* Internal exclusive no-association STA lease, not an app permission API.
 * 1=open, 0=other owner, -1=driver error. Close is safe to retry. */
int vl_wifi_scan_lease_open(void);
bool vl_wifi_scan_lease_close(void);

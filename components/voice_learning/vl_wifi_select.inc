/* Keep the strongest unique SSIDs without allocating a dense AP list on
 * the worker stack. A mixed WPA/WPA2 beacon still has to pass the WPA2
 * association threshold in vl_wifi.c. */
static void consider(const wifi_ap_record_t *a,vl_scan_radio_result_t *out,unsigned cap,unsigned *used)
{
    if(a->authmode!=WIFI_AUTH_WPA2_PSK && a->authmode!=WIFI_AUTH_WPA_WPA2_PSK &&
       a->authmode!=WIFI_AUTH_WPA2_WPA3_PSK && a->authmode!=WIFI_AUTH_WPA3_PSK)return;
    if(a->primary<1 || a->primary>14)return;
    size_t len=strnlen((const char *)a->ssid,sizeof(a->ssid));
    if(!len || len>32)return;
    for(size_t j=0;j<len;j++)if(a->ssid[j]<32 || a->ssid[j]==127)return;
    for(size_t j=len+1;j<sizeof(a->ssid);j++)if(a->ssid[j])return;
    unsigned p=0;
    while(p<*used && (out[p].ssid[len] || memcmp(out[p].ssid,a->ssid,len)))p++;
    if(p==*used){
        if(*used<cap)(*used)++;
        else p=cap-1;
    }
    // An unused slot is zeroed. Existing slots only improve.
    if(out[p].ssid[0] && out[p].rssi>=a->rssi)return;
    while(p && out[p-1].rssi<a->rssi){out[p]=out[p-1];p--;}
    out[p]=(vl_scan_radio_result_t){.rssi=a->rssi,.channel=a->primary,.security=2};
    memcpy(out[p].ssid,a->ssid,len);
}

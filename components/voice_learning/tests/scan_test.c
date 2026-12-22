#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include "vl_wifi_scan.h"
#include "vl_network.h"
enum { WIFI_AUTH_OPEN, WIFI_AUTH_WPA_PSK, WIFI_AUTH_WPA_WPA2_PSK,
       WIFI_AUTH_WPA2_PSK, WIFI_AUTH_WPA2_WPA3_PSK, WIFI_AUTH_WPA3_PSK };
typedef struct { unsigned char ssid[33];int8_t rssi;unsigned primary,authmode; } wifi_ap_record_t;
#include "../vl_wifi_select.inc"
_Static_assert(VL_SCAN_LIMIT<=VL_SCAN_RADIO_MAX,"radio capacity");
int main(void)
{
    vl_scan_radio_result_t out[VL_SCAN_LIMIT]={0};
    unsigned used=0;
    wifi_ap_record_t a={.ssid="Fixture",.rssi=-60,.primary=13};
    for(int mode=0;mode<2;mode++){a.authmode=mode;consider(&a,out,VL_SCAN_LIMIT,&used);}
    assert(!used);
    a.authmode=WIFI_AUTH_WPA_WPA2_PSK;
    for(int i=0;i<80;i++)consider(&a,out,VL_SCAN_LIMIT,&used);
    assert(used==1 && out[0].channel==13);
    for(int i=0;i<70;i++){
        snprintf((char*)a.ssid,sizeof a.ssid,"Fixture-%02d",i);
        a.rssi=-100+i;a.primary=12;a.authmode=WIFI_AUTH_WPA2_PSK+i%3;
        consider(&a,out,VL_SCAN_LIMIT,&used);
    }
    assert(used==40 && !strcmp(out[0].ssid,"Fixture-69") && out[0].channel==12);
    a.rssi=-18;a.primary=13;strcpy((char*)a.ssid,"Fixture-45");
    consider(&a,out,VL_SCAN_LIMIT,&used);
    assert(used==40 && out[0].rssi==-18 && out[0].channel==13);
    for(unsigned i=1;i<used;i++){
        assert(out[i].rssi<=out[i-1].rssi);
        for(unsigned j=0;j<i;j++)assert(strcmp(out[i].ssid,out[j].ssid));
    }
    memset(a.ssid,0,sizeof a.ssid);a.rssi=-1;
    consider(&a,out,VL_SCAN_LIMIT,&used);
    assert(out[0].rssi==-18);
    puts("PASS dense Wi-Fi: 150+ beacons, 40 unique, CH12/13, mixed WPA2, strongest mesh, auth and hidden filters");
}

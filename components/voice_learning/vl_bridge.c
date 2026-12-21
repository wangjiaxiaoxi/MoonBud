#include "vl_bridge.h"
#include "xiaozhi.h"
#include "sdkconfig.h"

#ifdef CONFIG_VL_BRIDGE_ENABLE
#include <stdatomic.h>
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_tls.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "lwip/inet.h"

#if !defined(CONFIG_ESP_TLS_PSK_VERIFICATION) || !defined(CONFIG_MBEDTLS_KEY_EXCHANGE_PSK)
#error "MoonBud local voice requires esp-tls pre-shared-key support"
#endif

static uint8_t secret[32];

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c-'0';
    if (c >= 'a' && c <= 'f') return c-'a'+10;
    if (c >= 'A' && c <= 'F') return c-'A'+10;
    return -1;
}

static bool settings_ok(void)
{
    const char *key = CONFIG_VL_BRIDGE_PSK_HEX;
    const size_t ssid = strlen(CONFIG_VL_WIFI_SSID);
    const size_t password = strlen(CONFIG_VL_WIFI_PASSWORD);
    if (strlen(key)!=64 || !ssid || ssid > 32 || password < 8 || password > 63) return false;
    struct in_addr ip;
    if (inet_pton(AF_INET, CONFIG_VL_BRIDGE_IPV4, &ip) != 1) return false;
    uint32_t address = ntohl(ip.s_addr);
    if ((address >> 24)!=10 && (address >> 20)!=0xac1 && (address >> 16)!=0xc0a8)
        return false;
    bool distinct = false;
    for (size_t i=0;i<sizeof(secret);i++) {
        int high=hexval(key[2*i]), low=hexval(key[2*i+1]);
        if (high<0 || low<0) return false;
        secret[i] = (uint8_t)((high<<4)|low);
        distinct |= secret[i] != secret[0];
    }
    return distinct;
}

void vl_bridge_start(void) { if (settings_ok()) vl_wifi_start(CONFIG_VL_WIFI_SSID,CONFIG_VL_WIFI_PASSWORD); }
bool vl_bridge_ready(void) { return vl_wifi_ready(); }

static bool send_all(esp_tls_t *tls, const void *data, size_t n, bool (*active)(void))
{
    const uint8_t *p=data;
    while (n && active()) {
        size_t chunk=n>2048 ? 2048 : n;
        ssize_t sent=esp_tls_conn_write(tls,p,chunk);
        if (sent<=0 || (size_t)sent > chunk) return false;
        p+=sent; n-=(size_t)sent;
    }
    return n==0;
}

bool vl_bridge_exchange(const int16_t *pcm, size_t samples, vl_lesson_t lesson,
                        vl_reply_t *reply, bool (*active)(void))
{
    uint8_t req[VL_REQUEST_SIZE], res[VL_REPLY_SIZE];
    if (!active() || !vl_bridge_ready() || !vl_make_request(req,samples,lesson)) return false;
    const psk_hint_key_t psk={.key=secret, .key_size=sizeof(secret), .hint="moonbud-v1"};
    const esp_tls_cfg_t cfg={
        .psk_hint_key=&psk, .timeout_ms=8000, .tls_version=ESP_TLS_VER_TLS_1_2
    };
    esp_tls_t *tls=esp_tls_init();
    if (!tls) return false;
    const char *host=CONFIG_VL_BRIDGE_IPV4;
    bool ok = esp_tls_conn_new_sync(host,(int)strlen(host),CONFIG_VL_BRIDGE_PORT,&cfg,tls)==1 &&
              send_all(tls,req,sizeof(req),active) &&
              send_all(tls,pcm,samples*sizeof(*pcm),active);
    size_t got=0;
    while (ok && active() && got<sizeof(res)) {
        ssize_t n=esp_tls_conn_read(tls,res+got,sizeof(res)-got);
        if (n<=0 || (size_t)n>sizeof(res)-got) { ok=false; break; }
        got+=(size_t)n;
    }
    esp_tls_conn_destroy(tls);
    return ok && active() && vl_parse_reply(res,got,reply);
}

#else
/* Default build: no connection, capture or network activity. */
void vl_bridge_start(void) {}
bool vl_bridge_ready(void) { return false; }
bool vl_bridge_exchange(const int16_t *pcm, size_t n, vl_lesson_t lesson,
                        vl_reply_t *reply, bool (*active)(void))
{
    (void)pcm; (void)n; (void)lesson; (void)reply; (void)active;
    return false;
}
#endif

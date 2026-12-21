/* No real endpoint, identity, credentials or sockets. */
#include <assert.h>
#include <stdio.h>
#include "esp_err.h"
typedef struct {
    int stage,tls,flags,source,err,http;
} *esp_http_client_handle_t;
static int esp_http_client_get_errno(esp_http_client_handle_t h){
    assert(h->stage==0);h->stage=1;
    int e=h->err;h->err=0;return e;
}
static esp_err_t esp_http_client_get_and_clear_last_tls_error(
    esp_http_client_handle_t h,int *code,int *flags){
    assert(h->stage==1);h->stage=2;
    *code=h->tls;*flags=h->flags;int rc=h->source;
    h->source=h->tls=h->flags=0;return rc;
}
static int esp_http_client_get_status_code(esp_http_client_handle_t h){
    assert(h->stage==0);h->stage=3;return h->http;
}
#include "../xz_http_result.inc"
int main(void){
    __typeof__(*((esp_http_client_handle_t)0)) h={.tls=-9984,.flags=4,.source=7001,.err=12,.http=200};
    xz_http_result_t a=xz_http_result(&h,ESP_ERR_NO_MEM);
    assert(h.stage==2&&!h.tls&&!h.flags&&!h.source&&!h.err);
    assert(a.transport==7001&&a.tls==-9984&&a.flags==4&&a.socket_errno==12&&a.status==-1);
    h.stage=0;h.source=7002;h.err=110;
    a=xz_http_result(&h,ESP_ERR_INVALID_STATE);
    assert(a.transport==7002&&!a.tls&&!a.flags&&a.socket_errno==110&&a.status==-1);
    h.stage=0;h.http=503;
    a=xz_http_result(&h,ESP_OK);
    assert(h.stage==3&&a.status==503&&!a.transport&&!a.tls&&!a.flags);
    h.stage=0;h.http=200;assert(xz_http_result(&h,ESP_OK).status==200);
    h.stage=0;h.http=0;assert(xz_http_result(&h,ESP_OK).status==-1);
    puts("PASS HTTPS first error consumed once, socket/transport/TLS/cert, no false status");
}

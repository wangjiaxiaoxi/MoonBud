#pragma once
#include "esp_err.h"
typedef const char *esp_event_base_t;
typedef void *esp_websocket_client_handle_t;
typedef struct {
    const char *uri,*headers;
    int disable_auto_reconnect,network_timeout_ms,task_stack,buffer_size,crt_bundle_attach,transport;
} esp_websocket_client_config_t;
typedef struct {
    int error_type,esp_ws_handshake_status_code,esp_tls_last_esp_err,esp_tls_stack_err,
        esp_tls_cert_verify_flags,esp_transport_sock_errno;
} esp_websocket_error_codes_t;
typedef struct {
    int op_code,payload_offset,payload_len,data_len,close_status_code;
    bool fin;
    const char *data_ptr;
    esp_websocket_error_codes_t error_handle;
} esp_websocket_event_data_t;
enum { WEBSOCKET_ERROR_TYPE_NONE, WEBSOCKET_ERROR_TYPE_TCP_TRANSPORT,
       WEBSOCKET_ERROR_TYPE_PONG_TIMEOUT, WEBSOCKET_ERROR_TYPE_HANDSHAKE, WEBSOCKET_ERROR_TYPE_SERVER_CLOSE };
enum { WEBSOCKET_EVENT_ANY, WEBSOCKET_EVENT_CONNECTED, WEBSOCKET_EVENT_DISCONNECTED, WEBSOCKET_EVENT_ERROR,
       WEBSOCKET_EVENT_CLOSED, WEBSOCKET_EVENT_DATA, WEBSOCKET_TRANSPORT_OVER_SSL };
typedef void (*ws_callback_t)(void *,esp_event_base_t,int32_t,void *);
void *esp_websocket_client_init(const esp_websocket_client_config_t *cfg);
int esp_websocket_register_events(void *client,int id,ws_callback_t callback,void *context);
int esp_websocket_client_start(void *client);
int esp_websocket_client_send_text(void *client,const char *text,int length,int timeout);
int esp_websocket_client_send_bin(void *client,const char *bytes,int length,int timeout);
void esp_websocket_client_stop(void *client);
void esp_websocket_client_destroy(void *client);

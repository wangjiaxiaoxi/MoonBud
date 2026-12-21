/* Include only after the ESP HTTP client declarations. Both getters
 * consume state in IDF 5.5.4. Read socket errno first and TLS exactly once,
 * before cleanup/retry or any other error handler. No URLs or payloads. */
typedef struct {
    int status, transport, tls, flags, socket_errno;
} xz_http_result_t;

static xz_http_result_t xz_http_result(esp_http_client_handle_t h,esp_err_t rc)
{
    xz_http_result_t result={.status=-1};
    if(rc!=ESP_OK){
        result.socket_errno=esp_http_client_get_errno(h);
        result.transport=esp_http_client_get_and_clear_last_tls_error(
            h,&result.tls,&result.flags);
    }else{
        int status=esp_http_client_get_status_code(h);
        if(status>=100 && status<=599)result.status=status;
    }
    return result;
}

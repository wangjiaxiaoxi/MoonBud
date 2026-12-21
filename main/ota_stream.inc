static mb_update_state_t ota_stream(esp_http_client_handle_t h,download_t *d,mb_update_t *offer,int64_t until)
{
    const esp_partition_t *slot=esp_ota_get_next_update_partition(NULL);
    if(!ota_layout() || !slot || !offer->bytes || slot->size<offer->bytes)return UP_LEGACY;
    esp_ota_handle_t handle=0;
    bool open=false;
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    unsigned done=0;
    mb_update_state_t result=UP_NETWORK;
    if(mbedtls_sha256_starts(&sha,0))goto cleanup;
    while(done<offer->bytes && !ota_cancelled() && esp_timer_get_time()<until){
        unsigned want=offer->bytes-done;
        if(want>sizeof d->buf)want=sizeof d->buf;
        int count=esp_http_client_read(h,(char *)d->buf,want);
        if(count<=0 || (unsigned)count>want || ota_cancelled())goto cleanup;
        if(!open){
            while(count<112){
                int more=esp_http_client_read(h,(char *)d->buf+count,112-count);
                if(more<=0 || ota_cancelled())goto cleanup;
                count+=more;
            }
            if(!mb_up_header(d->buf,count,offer)){result=UP_INVALID;goto cleanup;}
            if(esp_ota_begin(slot,OTA_WITH_SEQUENTIAL_WRITES,&handle)!=ESP_OK){result=UP_STORAGE;goto cleanup;}
            open=true;
        }
        if(mbedtls_sha256_update(&sha,d->buf,count) || esp_ota_write(handle,d->buf,count)!=ESP_OK){
            result=UP_STORAGE;goto cleanup;
        }
        done+=(unsigned)count;
        taskENTER_CRITICAL(&update_mux);
        publication.percent=done*100u/offer->bytes;
        taskEXIT_CRITICAL(&update_mux);
    }
    if(done!=offer->bytes || !esp_http_client_is_complete_data_received(h))goto cleanup;
    uint8_t digest[32];
    if(mbedtls_sha256_finish(&sha,digest) || memcmp(digest,expected_digest,sizeof digest)){
        result=UP_INVALID;goto cleanup;
    }
    taskENTER_CRITICAL(&update_mux);
    bool commit=publication.state==UP_WRITE;
    if(commit)publication.state=UP_COMMIT;
    taskEXIT_CRITICAL(&update_mux);
    if(!commit)goto cleanup;
    open=false;
    if(esp_ota_end(handle)!=ESP_OK){result=UP_INVALID;goto cleanup;}
    result=esp_ota_set_boot_partition(slot)==ESP_OK?UP_DONE:UP_STORAGE;
cleanup:
    if(open)esp_ota_abort(handle);
    mbedtls_sha256_free(&sha);
    return result;
}

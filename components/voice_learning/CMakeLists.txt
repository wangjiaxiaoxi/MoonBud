idf_component_register(
    SRCS "voice_learning.c" "vl_bridge.c" "vl_wifi.c" "vl_wifi_scan.c" "vl_net_model.c" "vl_net_profile.c" "xiaozhi.c" "xz_protocol.c" "xz_transport.c" "vl_codec_lane.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_timer esp_wifi esp_event esp_netif esp-tls lwip json mbedtls esp_hw_support esp_http_client nvs_flash
)

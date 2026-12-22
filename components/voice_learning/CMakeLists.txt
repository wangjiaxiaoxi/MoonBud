idf_component_register(
    SRCS "voice_learning.c" "vl_bridge.c" "vl_wifi.c" "vl_wifi_scan.c" "vl_net_model.c" "vl_net_profile.c" "xiaozhi.c" "xz_protocol.c" "xz_transport.c" "vl_codec_lane.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_timer esp_wifi esp_event esp_netif esp-tls lwip json mbedtls esp_hw_support esp_http_client nvs_flash
)

# The mainland China distribution uses channels 1–13. Set 01 for world-safe builds.
set(MB_WIFI_COUNTRY "CN" CACHE STRING "Wi-Fi region (two-letter country code or 01)")
if(NOT MB_WIFI_COUNTRY MATCHES "^([A-Z][A-Z]|01)$")
    message(FATAL_ERROR "Invalid MB_WIFI_COUNTRY")
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE MB_WIFI_COUNTRY="${MB_WIFI_COUNTRY}")

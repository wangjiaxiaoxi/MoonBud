idf_component_register(
    SRCS "main.c" "apps.c" "system_setup.c" "wifi_touch.c" "aquarium.c" "role.c" "study.c" "expression.c" "view.c" "prefs.c" "sound.c" "wake.c" "pcm.c" "mb_tv.c" "mb_tv_wire.c" "mb_tv_port.c" "ne_store.c" "ne_player.c" "ne_http.c" "ne_protocol.c"
    INCLUDE_DIRS "."
    EMBED_FILES "glyphs.bin"
    EMBED_TXTFILES "xm_phone.html"
    PRIV_REQUIRES app_update espressif__zlib mbedtls esp_http_client espressif__esp_audio_codec lvgl__lvgl espressif__esp-sr voice_learning nvs_flash esp_timer esp_driver_gpio esp_psram fatfs json lwip esp_netif espressif__esp_new_jpeg
)

# Embed just the selected WakeNet model so an app-only upgrade works with the
# original partition table. The assembler reads the locked component weights.
idf_component_get_property(sr_dir espressif__esp-sr COMPONENT_DIR)
set(wn_name wn9_nihaoxiaozhi_tts)
set(weights "${sr_dir}/model/wakenet_model/${wn_name}")
set(wake_asm "${CMAKE_CURRENT_BINARY_DIR}/wake_model.S")
configure_file(wake_model.S.in "${wake_asm}" @ONLY)
set_source_files_properties("${wake_asm}" PROPERTIES OBJECT_DEPENDS
    "${weights}/wn9_data;${weights}/wn9_index;${weights}/_MODEL_INFO_")
if(NOT MB_COMMUNITY)
    target_sources(${COMPONENT_LIB} PRIVATE "${wake_asm}")
endif()
target_sources(${COMPONENT_LIB} PRIVATE "xm_library.c")
set_source_files_properties(view.c main.c ne_player.c PROPERTIES COMPILE_OPTIONS -Os)
if(MB_COMMUNITY)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE MB_COMMUNITY=1)
endif()

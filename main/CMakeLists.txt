set(SOURCES
    "pgp_battery.cc"
    "pgp_buttons.cc"
    "pgp_cert.c"
    "pgp_display.cc"
    "pgp_images.c"
    "pgp_protocol.cc"
    "pgp_ui.cc"
    "pgpemu.cc"
    "secrets.c"
)

if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../externals/ESP32_TFT_library")
  set(REQCOMP "bt" "tft" "driver" "mbedtls" "nvs_flash" "esp_timer" "esp_adc")
else()
  set(REQCOMP "bt" "driver" "mbedtls" "nvs_flash" "esp_timer" "esp_adc")
endif()

idf_component_register(SRCS ${SOURCES}
        INCLUDE_DIRS "."
        REQUIRES ${REQCOMP})

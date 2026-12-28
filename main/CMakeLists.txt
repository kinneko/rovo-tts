set(srcs "main.c" "echo_base.c")
if(CONFIG_DEMO_ATOMS3R)
    list(APPEND srcs "face.c")
endif()
idf_component_register(SRCS ${srcs} EMBED_FILES "assets.bin"
    PRIV_REQUIRES rovo_tts esp_driver_i2s esp_driver_i2c esp_driver_spi esp_lcd esp_driver_gpio esp_driver_uart esp_driver_usb_serial_jtag esp_timer)

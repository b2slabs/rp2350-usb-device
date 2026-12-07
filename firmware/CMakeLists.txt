cmake_minimum_required(VERSION 3.13)

include(pico_sdk_import.cmake)

project(rp2350_usb_vendor_device C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(rp2350_usb_vendor_device
        src/main.c
        src/usb_descriptors.c
        src/bridge_spi.c
        src/bridge_i2c.c
        src/bridge_uart.c
        )

target_include_directories(rp2350_usb_vendor_device PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}/src
        )

target_compile_definitions(rp2350_usb_vendor_device PUBLIC CFG_TUSB_OS=OPT_OS_PICO)

target_link_libraries(rp2350_usb_vendor_device PUBLIC
        pico_stdlib
        pico_unique_id
        pico_rand
        hardware_adc
        hardware_spi
        hardware_i2c
        hardware_uart
        tinyusb_device
        tinyusb_board
        )

pico_add_extra_outputs(rp2350_usb_vendor_device)

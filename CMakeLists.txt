cmake_minimum_required(VERSION 3.13)

# Target board: Raspberry Pi Pico 2 W (RP2350 + CYW43439 Wi-Fi)
set(PICO_BOARD pico2_w)

# Requires the PICO_SDK_PATH environment variable to point to your pico-sdk checkout
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(vibration_logger C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(vibration_logger
    src/main.c
    src/adxl345.c
    src/network.c
    src/ring_buffer.c
)

target_include_directories(vibration_logger PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/src
)

target_link_libraries(vibration_logger
    pico_stdlib
    pico_cyw43_arch_lwip_threadsafe_background
    pico_lwip_http
    hardware_spi
    hardware_timer
    hardware_irq
    pico_multicore
)

# USB serial for status output
pico_enable_stdio_usb(vibration_logger 1)
pico_enable_stdio_uart(vibration_logger 0)

# Create map/bin/hex/uf2 files in addition to the ELF
pico_add_extra_outputs(vibration_logger)

# Network settings - pass them on the command line, never commit real values:
#   cmake -B build -DWIFI_SSID="MyWifi" -DWIFI_PASSWORD="secret" -DHOST_IP="192.168.0.10"
set(WIFI_SSID     "" CACHE STRING "Wi-Fi network name")
set(WIFI_PASSWORD "" CACHE STRING "Wi-Fi password")
set(HOST_IP       "" CACHE STRING "IP address of the PC running host_tools/data_logger.py")
set(HOST_PORT   5000 CACHE STRING "TCP port of the host logger")

target_compile_definitions(vibration_logger PRIVATE
    HOST_PORT=${HOST_PORT}
    CYW43_HOST_NAME="vibration-logger"
)
if(WIFI_SSID)
    target_compile_definitions(vibration_logger PRIVATE
        WIFI_SSID="${WIFI_SSID}"
        WIFI_PASSWORD="${WIFI_PASSWORD}")
endif()
if(HOST_IP)
    target_compile_definitions(vibration_logger PRIVATE HOST_IP="${HOST_IP}")
endif()

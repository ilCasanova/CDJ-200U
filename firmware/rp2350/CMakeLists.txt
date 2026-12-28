cmake_minimum_required(VERSION 3.13)
set(PICO_BOARD pico2)
set(PICO_PIO_USB_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lib/Pico-PIO-USB)
include(pico_sdk_import.cmake)
project(cdj200u C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

set(LIB ${CMAKE_CURRENT_SOURCE_DIR}/lib)
add_executable(cdj200u
    src/main_rp.c src/usb_descriptors.c src/link_rp.c src/app.c src/vdisc.c src/pcmz.c src/dsp.c
    src/library.c src/rb.c src/decoder.c src/proto.c src/vfs.c src/ntfs.c src/hfsp.c src/midi.c src/wave.c src/beatgrid.c src/led.c src/cdj_update.c src/cdj_hex.S
    ${LIB}/fatfs/ff.c ${LIB}/fatfs/ffunicode.c)
target_include_directories(cdj200u PRIVATE src ${LIB}/fatfs ${LIB}/dr_libs)
set_source_files_properties(src/cdj_hex.S PROPERTIES COMPILE_DEFINITIONS "CDJ_HEX_PATH=\"${CMAKE_CURRENT_SOURCE_DIR}/src/CDJ_200.HEX\"" OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/CDJ_200.HEX)
set_source_files_properties(src/decoder.c PROPERTIES COMPILE_OPTIONS "-O2;-Wno-unused-function;-Wno-unused-parameter")
target_compile_options(cdj200u PRIVATE -Wall -O2)
target_compile_definitions(cdj200u PRIVATE PICO_BUILD=1 PICO_MALLOC_PANIC=0 PICO_STACK_SIZE=0x1000 PICO_CORE1_STACK_SIZE=0 PICO_FLASH_SIZE_BYTES=2097152)
target_link_libraries(cdj200u pico_stdlib pico_multicore pico_unique_id hardware_uart hardware_dma hardware_vreg hardware_pio
    tinyusb_device tinyusb_host tinyusb_pico_pio_usb)
pico_add_extra_outputs(cdj200u)

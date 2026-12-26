cmake_minimum_required(VERSION 3.20)

set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)
set(CMAKE_C_COMPILER_FORCED TRUE)         # skip the compiler build check
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/target.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/gcc-arm-none-eabi.cmake)

project(motor_interface C ASM)

set(CMAKE_C_FLAGS_DEBUG   "-O0 -g3")
set(CMAKE_C_FLAGS_RELEASE "-Os")
set(CMAKE_ASM_FLAGS_DEBUG "-g3")

set(TINYUSB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../3rd_party/tinyusb)

include("${TINYUSB_DIR}/src/CMakeLists.txt")

add_executable(firmware
    app/main.c
    drivers/baremetal/gpio.c
    drivers/baremetal/clock.c
    drivers/baremetal/pwm.c
    drivers/baremetal/utils.c
    devices/motor.c
    bsp/board.c
    usb/usb.c
    usb/crc.c
    usb/usb_descriptors.c
    startup/startup_stm32f401xx.S
    startup/syscall.c
    startup/sysmem.c
    startup/system_stm32f4xx.c
)

target_include_directories(firmware PRIVATE
    ../3rd_party/cmsis_core
    ../3rd_party/cmsis_device_f4/include
    drivers/include
    devices/include
    bsp/include
    usb/
)

tinyusb_sources_get(TINYUSB_SOURCES)

add_library(tinyusb STATIC ${TINYUSB_SOURCES})

target_sources(tinyusb PRIVATE
    "${TINYUSB_DIR}/src/portable/synopsys/dwc2/dcd_dwc2.c"
    "${TINYUSB_DIR}/src/portable/synopsys/dwc2/dwc2_common.c"
)

target_compile_options(tinyusb PRIVATE
    ${CPU_FLAGS}
    -std=gnu11 -Wall -Wextra -Wpedantic -Wno-unused-parameter
)

target_compile_definitions(tinyusb PRIVATE
    STM32F401xC
)

target_include_directories(tinyusb PUBLIC
    "${TINYUSB_DIR}/src"
    "usb/include"
    "../3rd_party/cmsis_device_f4/include"
    "../3rd_party/cmsis_core"
)

target_link_libraries(firmware PRIVATE tinyusb)

target_compile_definitions(firmware PRIVATE
    STM32F401xC
    RTE_DEVICE_STARTUP_STM32F4XX
)

target_compile_options(firmware PRIVATE
    ${CPU_FLAGS}
    -std=gnu11 -Wall -Wextra -Wpedantic -Wno-unused-parameter
)

target_link_options(firmware PRIVATE
    ${CPU_FLAGS}
    -T${CMAKE_CURRENT_SOURCE_DIR}/startup/stm32f401xc_flash.ld
    -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/firmware.map
    -Wl,--gc-sections
    -Wl,--print-memory-usage
    --specs=nosys.specs
)

set_target_properties(firmware PROPERTIES
    LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/startup/stm32f401xc_flash.ld)

# make the .bin file after linking
add_custom_command(TARGET firmware POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:firmware> ${CMAKE_CURRENT_BINARY_DIR}/firmware.bin
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:firmware>)
cmake_minimum_required(VERSION 3.22)
set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/cmake/arm-none-eabi.cmake" CACHE FILEPATH "Arm toolchain")
project(final_project C ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CONTROL_MODE "FIXED_DUTY" CACHE STRING "Firmware variant")
set_property(CACHE CONTROL_MODE PROPERTY STRINGS FIXED_DUTY SINGLE_VOLTAGE_PI DUAL_VOLTAGE_PI DUAL_FIXED_DUTY)
if(NOT CONTROL_MODE MATCHES "^(FIXED_DUTY|SINGLE_VOLTAGE_PI|DUAL_VOLTAGE_PI|DUAL_FIXED_DUTY)$")
    message(FATAL_ERROR "Invalid CONTROL_MODE: ${CONTROL_MODE}")
endif()
set(CONTROL_PWM_HZ "50000" CACHE STRING "PWM switching frequency in Hz")
set(CONTROL_FIXED_DUTY "0.100" CACHE STRING "Open-loop fixed duty cycle fraction")
set(CONTROL_TARGET_V "2.000" CACHE STRING "Target output voltage in volts")
set(CONTROL_DUAL_KP "0.001" CACHE STRING "Dual-phase PI proportional gain (duty/V)")
set(CONTROL_DUAL_KI "0.120" CACHE STRING "Dual-phase PI integral gain (duty/(V*s))")

set(HAL_DIR "${CMAKE_CURRENT_LIST_DIR}/Drivers/stm32g4xx-hal-driver-1.2.7")
set(DEVICE_DIR "${CMAKE_CURRENT_LIST_DIR}/Drivers/cmsis-device-g4-1.2.5")
set(CMSIS_DIR "${CMAKE_CURRENT_LIST_DIR}/Drivers/CMSIS_5-5.9.0/CMSIS/Core")
set(HAL_MODULES hal hal_cortex hal_dma hal_dma_ex hal_flash hal_flash_ex hal_flash_ramfunc hal_gpio hal_pwr hal_pwr_ex hal_rcc hal_rcc_ex hal_hrtim)
if(NOT CONTROL_MODE STREQUAL "FIXED_DUTY")
    list(APPEND HAL_MODULES hal_adc hal_adc_ex)
endif()
set(HAL_SOURCES)
foreach(module IN LISTS HAL_MODULES)
    list(APPEND HAL_SOURCES "${HAL_DIR}/Src/stm32g4xx_${module}.c")
endforeach()

add_executable(final_project
    Core/Src/main.c Core/Src/stm32g4xx_hal_msp.c Core/Src/stm32g4xx_it.c
    App/Src/power_control.c App/Src/runtime_hooks.c
    "${DEVICE_DIR}/Source/Templates/system_stm32g4xx.c"
    "${DEVICE_DIR}/Source/Templates/gcc/startup_stm32g474xx.s"
    ${HAL_SOURCES})
if(CONTROL_MODE MATCHES "^(SINGLE_VOLTAGE_PI|DUAL_VOLTAGE_PI)$")
    target_sources(final_project PRIVATE App/Src/voltage_pi.c)
endif()
set_target_properties(final_project PROPERTIES SUFFIX ".elf")
target_include_directories(final_project PRIVATE Core/Inc App/Inc "${HAL_DIR}/Inc" "${DEVICE_DIR}/Include" "${CMSIS_DIR}/Include")
# CubeMX may include this board header even with all BSP features disabled.
target_include_directories(final_project PRIVATE "${CMAKE_CURRENT_LIST_DIR}/Drivers/BSP/STM32G4xx_Nucleo")
target_compile_definitions(final_project PRIVATE
    STM32G474xx USE_HAL_DRIVER
    "CONTROL_MODE=${CONTROL_MODE}"
    "CONTROL_PWM_HZ=${CONTROL_PWM_HZ}UL"
    "CONTROL_FIXED_DUTY=${CONTROL_FIXED_DUTY}f"
    "CONTROL_TARGET_V=${CONTROL_TARGET_V}f"
    "CONTROL_DUAL_KP=${CONTROL_DUAL_KP}f"
    "CONTROL_DUAL_KI=${CONTROL_DUAL_KI}f")
target_compile_options(final_project PRIVATE
    -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
    -O2 -g3 -ffunction-sections -fdata-sections -fstack-usage -Wall -Wextra -Werror
    "$<$<COMPILE_LANGUAGE:C>:-include${CMAKE_CURRENT_LIST_DIR}/App/Inc/control_hal_modules.h>")
target_link_options(final_project PRIVATE
    -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
    --specs=nano.specs --specs=nosys.specs -nostartfiles
    "-T${CMAKE_CURRENT_LIST_DIR}/STM32G474RETX_FLASH.ld"
    "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/final_project.map,--gc-sections,--print-memory-usage")
set_property(TARGET final_project APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/STM32G474RETX_FLASH.ld")
target_link_libraries(final_project PRIVATE c m)
add_custom_command(TARGET final_project POST_BUILD
    COMMAND "${CMAKE_OBJCOPY}" -O ihex $<TARGET_FILE:final_project> "${CMAKE_CURRENT_BINARY_DIR}/final_project.hex"
    COMMAND "${CMAKE_OBJCOPY}" -O binary $<TARGET_FILE:final_project> "${CMAKE_CURRENT_BINARY_DIR}/final_project.bin"
    COMMAND "${CMAKE_SIZE}" $<TARGET_FILE:final_project>)

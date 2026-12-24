# Compile les deux firmwares sans e² studio ni STM32CubeIDE (EL-05). Sert à GitHub.
#
#   cmake -S firmware -B build/firmware -G "MinGW Makefiles"
#   cmake --build build/firmware -j4
#
# Mêmes sources et mêmes options que les configurations « Debug » des deux IDE, avec les
# avertissements traités en erreurs. Une option changée dans un IDE est à reporter ici.
# Pour programmer les cartes, garder les IDE.

cmake_minimum_required(VERSION 3.21)
set(CMAKE_TOOLCHAIN_FILE ${CMAKE_CURRENT_SOURCE_DIR}/arm-gcc.cmake)
project(bras_firmwares LANGUAGES C ASM)

set(RA ${CMAKE_CURRENT_SOURCE_DIR}/ra4e2)
set(WB ${CMAKE_CURRENT_SOURCE_DIR}/wb09ke)
set(COMMUN ${CMAKE_CURRENT_SOURCE_DIR}/common)

# --- RA4E2 : Cortex-M33 avec calcul flottant ------------------------------------------

# Fichiers que e² studio fabrique dans Debug/ d'après configuration.xml. Copie à refaire s'ils changent.
set(RA_GENERE ${RA}/script/genere)
foreach(f fsp_gen.ld memory_regions.ld bsp_linker_info.h)
    if(EXISTS ${RA}/Debug/${f})
        file(STRINGS ${RA}/Debug/${f} de_l_ide)
        file(STRINGS ${RA_GENERE}/${f} copie)
        if(NOT de_l_ide STREQUAL copie)
            message(FATAL_ERROR "${f} a changé : copier ra4e2/Debug/${f} dans ra4e2/script/genere/")
        endif()
    endif()
endforeach()

set(RA_DOSSIERS ra ra_gen app demo liaison robot safety servo taches src)
list(TRANSFORM RA_DOSSIERS PREPEND ${RA}/ OUTPUT_VARIABLE RA_MOTIFS)
list(TRANSFORM RA_MOTIFS APPEND /*.c)
file(GLOB_RECURSE RA_SOURCES CONFIGURE_DEPENDS ${RA_MOTIFS} ${COMMUN}/*.c)

add_executable(bras_ra4e2 ${RA_SOURCES})
target_include_directories(bras_ra4e2 PRIVATE
    ${RA}/ra_cfg/fsp_cfg/bsp ${RA_GENERE} ${RA}/ra_gen ${RA}/ra_cfg/fsp_cfg
    ${RA}/src ${RA}/app ${COMMUN} ${RA}/demo ${RA}/liaison ${RA}/robot ${RA}/safety ${RA}/servo ${RA}/taches
    ${RA}/ra/fsp/inc ${RA}/ra/fsp/inc/api ${RA}/ra/fsp/inc/instances
    ${RA}/ra/arm/CMSIS_6/CMSIS/Core/Include ${RA}/ra_cfg/aws
    ${RA}/ra/fsp/src/rm_freertos_port ${RA}/ra/aws/FreeRTOS/FreeRTOS/Source/include)
target_compile_definitions(bras_ra4e2 PRIVATE _RENESAS_RA_ _RA_CORE=CM33 _RA_ORDINAL=1)
set(RA_PUCE -mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16)
target_compile_options(bras_ra4e2 PRIVATE ${RA_PUCE}
    -std=c99 -O2 -g -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections -fno-strict-aliasing
    -Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations -Wconversion -Wpointer-arith -Wshadow
    -Wlogical-op -Wno-stringop-overflow -Wno-format-truncation -Werror --param=min-pagesize=0
    -fmacro-prefix-map=${RA}=..) # chemins courts dans les configASSERT, comme dans l'IDE
# FreeRTOS : code tiers, sans avertissements, comme dans l'IDE.
file(GLOB_RECURSE RA_TIERS CONFIGURE_DEPENDS ${RA}/ra/aws/*.c)
set_source_files_properties(${RA_TIERS} PROPERTIES COMPILE_OPTIONS "-w")
target_link_options(bras_ra4e2 PRIVATE ${RA_PUCE} --specs=nano.specs
    -L${RA}/script -L${RA_GENERE} -T${RA}/script/fsp.ld -Wl,--gc-sections)

# --- WB09KE : Cortex-M0+ --------------------------------------------------------------

set(WB_DOSSIERS Core app ble st passerelle Drivers)
list(TRANSFORM WB_DOSSIERS PREPEND ${WB}/ OUTPUT_VARIABLE WB_MOTIFS)
list(TRANSFORM WB_MOTIFS APPEND /*.c OUTPUT_VARIABLE WB_MOTIFS_C)
list(TRANSFORM WB_MOTIFS APPEND /*.s OUTPUT_VARIABLE WB_MOTIFS_S)
file(GLOB_RECURSE WB_SOURCES CONFIGURE_DEPENDS ${WB_MOTIFS_C} ${COMMUN}/*.c)
file(GLOB_RECURSE WB_ASM CONFIGURE_DEPENDS ${WB_MOTIFS_S})
set_source_files_properties(${WB_ASM} PROPERTIES LANGUAGE ASM COMPILE_OPTIONS "-x;assembler-with-cpp")

add_executable(bras_wb09ke ${WB_SOURCES} ${WB_ASM})
set(BLE ${WB}/st/STM32_BLE)
set(MODULES ${WB}/st/commun/Modules)
target_include_directories(bras_wb09ke PRIVATE
    ${WB}/Core/Inc ${WB}/ble ${WB}/st/cible ${BLE} ${BLE}/stack/include ${BLE}/evt_handler/inc
    ${BLE}/cryptolib/Inc ${BLE}/cryptolib/Inc/Common ${BLE}/cryptolib/Inc/AES ${BLE}/cryptolib/Inc/AES/CBC
    ${BLE}/cryptolib/Inc/AES/CMAC ${BLE}/cryptolib/Inc/AES/Common ${BLE}/cryptolib/Inc/AES/ECB
    ${WB}/st/commun/Interfaces ${WB}/st/commun/Startup ${MODULES} ${MODULES}/RTDebug
    ${MODULES}/RADIO_utils/Inc ${MODULES}/Profiles/Inc ${MODULES}/PKAMGR/Inc ${MODULES}/NVMDB/Inc ${MODULES}/Flash
    ${WB}/app ${WB}/passerelle ${COMMUN}
    ${WB}/Drivers/STM32WB0x_HAL_Driver/Inc ${WB}/Drivers/STM32WB0x_HAL_Driver/Inc/Legacy
    ${WB}/Drivers/BSP/STM32WB0x-nucleo ${WB}/Drivers/CMSIS/Device/ST/STM32WB0X/Include ${WB}/Drivers/CMSIS/Include)
target_compile_definitions(bras_wb09ke PRIVATE DEBUG
    $<$<COMPILE_LANGUAGE:C>:USE_NUCLEO_64 USE_HAL_DRIVER USE_FULL_LL_DRIVER USE_RADIO_PROPRIETARY_DRIVER=0
    HAL_PKA_MODULE_ENABLED HAL_RADIO_MODULE_ENABLED HAL_RADIO_TIMER_MODULE_ENABLED HAL_RNG_MODULE_ENABLED STM32WB09>)
set(WB_PUCE -mcpu=cortex-m0plus -mthumb -mfloat-abi=soft --specs=nano.specs)
target_compile_options(bras_wb09ke PRIVATE ${WB_PUCE} -g3
    $<$<COMPILE_LANGUAGE:C>:-std=gnu11 -O0 -ffunction-sections -fdata-sections -Wall -Werror -fno-strict-aliasing
    -ftls-model=local-exec>)
target_link_options(bras_wb09ke PRIVATE ${WB_PUCE} --specs=nosys.specs -static
    -T${WB}/STM32WB09KEVX_FLASH.ld -Wl,--gc-sections -Wl,-z,noexecstack)
target_link_libraries(bras_wb09ke PRIVATE
    ${BLE}/cryptolib/libcrypto.a ${BLE}/stack/lib/stm32wb0x_ble_stack.a -Wl,--start-group -lc -lm -Wl,--end-group)

# --- Taille, affichée après chaque compilation ----------------------------------------

foreach(cible bras_ra4e2 bras_wb09ke)
    set_target_properties(${cible} PROPERTIES SUFFIX .elf)
    add_custom_command(TARGET ${cible} POST_BUILD COMMAND ${ARM_SIZE} $<TARGET_FILE:${cible}>)
endforeach()

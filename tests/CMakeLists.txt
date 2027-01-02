# Tests unitaires sur PC du code sans matériel (firmware/common, firmware/ra4e2/servo, safety et robot).
#
#   cmake -S tests -B tests/build -G "MinGW Makefiles"   (ou Ninja, ou "Unix Makefiles")
#   cmake --build tests/build
#   ctest --test-dir tests/build --output-on-failure
#
# Option ENABLE_COVERAGE=ON : instrumentation gcov (GCC ou Clang).

cmake_minimum_required(VERSION 3.20)
project(bras_robotique_ble_tests LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(ENABLE_COVERAGE "Instrumente le code commun pour gcov" OFF)

# Fuzzing guidé par la couverture : Clang sous Linux (voir README.md).
option(FUZZ "Compile les cibles de fuzz/ avec libFuzzer, ASan et UBSan" OFF)
if(FUZZ)
    add_compile_options(-g -O1 -fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()

set(COMMON_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../firmware/common)
set(UNITY_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/vendor/unity)

# Avertissements stricts pour notre code (pas pour Unity, code tiers).
set(STRICT_WARNINGS
    "$<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wall;-Wextra;-Wpedantic;-Wconversion;-Wsign-conversion;-Wshadow;-Werror>"
    "$<$<C_COMPILER_ID:MSVC>:/W4;/WX>"
)

# --- Unity --------------------------------------------------------------------
add_library(unity STATIC ${UNITY_DIR}/unity.c)
target_include_directories(unity PUBLIC ${UNITY_DIR})

# --- Code commun testé ----------------------------------------------------------
add_library(common STATIC
    ${COMMON_DIR}/crc16.c
    ${COMMON_DIR}/cobs.c
    ${COMMON_DIR}/trame.c
    ${COMMON_DIR}/messages.c
    ${COMMON_DIR}/serie.c
)
target_include_directories(common PUBLIC ${COMMON_DIR})
target_compile_options(common PRIVATE ${STRICT_WARNINGS})

if(ENABLE_COVERAGE)
    target_compile_options(common PRIVATE --coverage -O0)
    target_link_options(common PUBLIC --coverage)
endif()

# --- Pilote des servos de la RA4E2 (partie sans matériel) -----------------------
set(SERVO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../firmware/ra4e2/servo)

add_library(servo STATIC
    ${SERVO_DIR}/feetech_frame.c
    ${SERVO_DIR}/servo_bus.c
    ${SERVO_DIR}/servo_conv.c
)
target_include_directories(servo PUBLIC ${SERVO_DIR})
target_compile_options(servo PRIVATE ${STRICT_WARNINGS})

if(ENABLE_COVERAGE)
    target_compile_options(servo PRIVATE --coverage -O0)
    target_link_options(servo PUBLIC --coverage)
endif()

# --- Sécurité de la RA4E2 : machine à états et défauts ---------------------------
set(SAFETY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../firmware/ra4e2/safety)

add_library(safety STATIC
    ${SAFETY_DIR}/cause_reset.c
    ${SAFETY_DIR}/defauts.c
    ${SAFETY_DIR}/machine_etat.c
    ${SAFETY_DIR}/tension.c
)
target_include_directories(safety PUBLIC ${SAFETY_DIR} ${COMMON_DIR})
target_compile_options(safety PRIVATE ${STRICT_WARNINGS})

if(ENABLE_COVERAGE)
    target_compile_options(safety PRIVATE --coverage -O0)
    target_link_options(safety PUBLIC --coverage)
endif()

# --- Mouvement du bras : trajectoires, butées, cinématique, ligne droite, planification (calcul en float, jamais en double) -------
set(ROBOT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../firmware/ra4e2/robot)

add_library(robot STATIC
    ${ROBOT_DIR}/trajectoire.c
    ${ROBOT_DIR}/butees.c
    ${ROBOT_DIR}/cinematique.c
    ${ROBOT_DIR}/ligne.c
    ${ROBOT_DIR}/planification.c
    ${ROBOT_DIR}/jog.c
    ${ROBOT_DIR}/sequence.c
)
target_include_directories(robot PUBLIC ${ROBOT_DIR} ${COMMON_DIR})
target_link_libraries(robot PUBLIC safety) # planification s'appuie sur la machine à états
target_compile_options(robot PRIVATE ${STRICT_WARNINGS}
    "$<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wdouble-promotion;-Wfloat-conversion>")
if(NOT WIN32)
    target_link_libraries(robot PUBLIC m)
endif()

if(ENABLE_COVERAGE)
    target_compile_options(robot PRIVATE --coverage -O0)
    target_link_options(robot PUBLIC --coverage)
endif()

# --- Liaison de la RA4E2 : traitement des commandes reçues de la WB09KE ----------
set(LIAISON_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../firmware/ra4e2/liaison)

add_library(liaison STATIC
    ${LIAISON_DIR}/dispatcher.c
    ${LIAISON_DIR}/telemetrie.c
)
target_include_directories(liaison PUBLIC ${LIAISON_DIR})
target_link_libraries(liaison PUBLIC robot safety common)
target_compile_options(liaison PRIVATE ${STRICT_WARNINGS})

if(ENABLE_COVERAGE)
    target_compile_options(liaison PRIVATE --coverage -O0)
    target_link_options(liaison PUBLIC --coverage)
endif()

# --- Tâches de la RA4E2 : logique des cycles, sans FreeRTOS ni matériel ----------
set(TACHES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../firmware/ra4e2/taches)

add_library(taches STATIC
    ${TACHES_DIR}/commande.c
    ${TACHES_DIR}/supervision.c
    ${TACHES_DIR}/console.c
    ${TACHES_DIR}/bras_servos.c
    ${TACHES_DIR}/stockage.c
)
target_include_directories(taches PUBLIC ${TACHES_DIR})
target_link_libraries(taches PUBLIC liaison servo robot safety common)
target_compile_options(taches PRIVATE ${STRICT_WARNINGS})

if(ENABLE_COVERAGE)
    target_compile_options(taches PRIVATE --coverage -O0)
    target_link_options(taches PUBLIC --coverage)
endif()

# --- Passerelle WB09KE : partie sans matériel ------------------------------------
set(PASSERELLE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../firmware/wb09ke/passerelle)

add_library(passerelle STATIC
    ${PASSERELLE_DIR}/passerelle.c
    ${PASSERELLE_DIR}/affichage.c
    ${PASSERELLE_DIR}/service.c
    ${PASSERELLE_DIR}/appairage.c
    ${PASSERELLE_DIR}/appui.c
    ${PASSERELLE_DIR}/activite.c
    ${PASSERELLE_DIR}/redemarrage.c
)
target_include_directories(passerelle PUBLIC ${PASSERELLE_DIR})
target_link_libraries(passerelle PUBLIC common)
target_compile_options(passerelle PRIVATE ${STRICT_WARNINGS})

if(ENABLE_COVERAGE)
    target_compile_options(passerelle PRIVATE --coverage -O0)
    target_link_options(passerelle PUBLIC --coverage)
endif()

# --- Démonstration sans matériel : faux bras et scénario ------------------------
set(DEMO_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../firmware/ra4e2/demo)

add_library(demo STATIC
    ${DEMO_DIR}/bras_simule.c
    ${DEMO_DIR}/scenario.c
)
target_include_directories(demo PUBLIC ${DEMO_DIR})
target_link_libraries(demo PUBLIC taches liaison robot safety common)
target_compile_options(demo PRIVATE ${STRICT_WARNINGS})

if(ENABLE_COVERAGE)
    target_compile_options(demo PRIVATE --coverage -O0)
    target_link_options(demo PUBLIC --coverage)
endif()

# --- Échange de texte par la sonde (RTT) : seul fichier de app/ sans FreeRTOS ----
set(APP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../firmware/ra4e2/app)

add_library(rtt STATIC ${APP_DIR}/rtt.c)
target_include_directories(rtt PUBLIC ${APP_DIR})
target_compile_options(rtt PRIVATE ${STRICT_WARNINGS})

if(ENABLE_COVERAGE)
    target_compile_options(rtt PRIVATE --coverage -O0)
    target_link_options(rtt PUBLIC --coverage)
endif()

# --- Tests ----------------------------------------------------------------------
enable_testing()

# add_unit_test(nom [sources en plus, par exemple un faux bus])
function(add_unit_test name)
    add_executable(${name} ${name}.c ${ARGN})
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
    target_link_libraries(${name} PRIVATE passerelle demo rtt taches liaison common servo safety robot unity)
    target_compile_options(${name} PRIVATE ${STRICT_WARNINGS})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_unit_test(test_crc16)
add_unit_test(test_cobs)
add_unit_test(test_trame)
add_unit_test(test_messages)
add_unit_test(test_feetech_frame)
add_unit_test(test_servo_bus fakes/fake_bus.c)
add_unit_test(test_servo_conv)
add_unit_test(test_cause_reset)
add_unit_test(test_defauts)
add_unit_test(test_machine_etat)
add_unit_test(test_tension)
add_unit_test(test_trajectoire)
add_unit_test(test_butees)
add_unit_test(test_cinematique)
add_unit_test(test_ligne)
add_unit_test(test_planification)
add_unit_test(test_jog)
add_unit_test(test_sequence)
add_unit_test(test_dispatcher)
add_unit_test(test_serie)
add_unit_test(test_passerelle)
add_unit_test(test_service)
add_unit_test(test_appairage)
add_unit_test(test_activite)
add_unit_test(test_redemarrage)
add_unit_test(test_deux_cartes)
add_unit_test(test_telemetrie)
add_unit_test(test_commande)
add_unit_test(test_supervision)
add_unit_test(test_demo)
add_unit_test(test_console)
add_unit_test(test_bras_servos fakes/fake_servos.c)
add_unit_test(test_stockage)
add_unit_test(test_rtt)
add_unit_test(test_cadence ${APP_DIR}/cadence.c)
target_include_directories(test_cadence PRIVATE fakes/carte) # faux FreeRTOS et faux FSP

# --- Fuzzing --------------------------------------------------------------------
# Sans FUZZ : rejoue fuzz/cas/<nom>/ (entrées qui ont déjà révélé une erreur), puis tire des entrées au hasard,
# toujours les mêmes. Avec FUZZ : libFuzzer fournit main().
add_custom_target(fuzz) # les quatre cibles
function(add_fuzz name tirages)
    if(FUZZ)
        add_executable(${name} fuzz/${name}.c)
        target_link_options(${name} PRIVATE -fsanitize=fuzzer)
    else()
        add_executable(${name} fuzz/${name}.c fuzz/tirage.c)
        file(GLOB cas CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/fuzz/cas/${name}/*)
        if(NOT ENABLE_COVERAGE) # la couverture mesure les tests unitaires seuls
            add_test(NAME ${name} COMMAND ${name} ${cas} -tirages=${tirages})
        endif()
    endif()
    add_dependencies(fuzz ${name})
    target_link_libraries(${name} PRIVATE passerelle demo taches liaison common servo safety robot)
    target_compile_options(${name} PRIVATE ${STRICT_WARNINGS})
endfunction()

add_fuzz(fuzz_liaison 20000)
add_fuzz(fuzz_commandes 2000)
add_fuzz(fuzz_bluetooth 20000)
add_fuzz(fuzz_servos 20000)

# Compilateur croisé pour les deux cartes. « arm-none-eabi-gcc » doit être dans le PATH,
# ou son dossier donné avec -DARM_GCC_BIN=C:/.../bin
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY) # pas de programme complet sans script de liens
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES ARM_GCC_BIN)

find_program(ARM_GCC arm-none-eabi-gcc HINTS "${ARM_GCC_BIN}" REQUIRED)
get_filename_component(dossier_gcc "${ARM_GCC}" DIRECTORY)
find_program(ARM_SIZE arm-none-eabi-size HINTS "${dossier_gcc}" REQUIRED)
set(CMAKE_C_COMPILER "${ARM_GCC}")
set(CMAKE_ASM_COMPILER "${ARM_GCC}")

# Raspberry Pi Zero / Zero W et Pi 1 (BCM2835, ARMv6 avec VFP) : Raspberry Pi OS 32 bits.
# Le compilateur de Raspberry Pi OS vise déjà ARMv6 ; les options sont écrites pour ne pas
# dépendre de ce réglage par défaut.
set(VCPKG_TARGET_ARCHITECTURE arm)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)
set(VCPKG_C_FLAGS "-march=armv6 -mfpu=vfp -mfloat-abi=hard")
set(VCPKG_CXX_FLAGS "-march=armv6 -mfpu=vfp -mfloat-abi=hard")

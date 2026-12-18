################################################################################
# cdpack pour la machine de compilation : fabrique et signe le pack d'interface
# (cmake/ui_pack.cmake demande CDP_HOST_CDPACK en compilation croisee).
# Compile embarque/cdpack-hote, qui ne depend que de miniz, libsodium, nlohmann/json
# et json-schema-validator.
################################################################################
CDPLAT_CDPACK_VERSION = local
CDPLAT_CDPACK_SITE = $(call qstrip,$(BR2_PACKAGE_CDPLAT_IN3D_SOURCE_DIR))
CDPLAT_CDPACK_SITE_METHOD = local
CDPLAT_CDPACK_SUBDIR = embarque/cdpack-hote
HOST_CDPLAT_CDPACK_DEPENDENCIES = host-pkgconf host-libsodium host-miniz \
	host-cdplat-nlohmann-json host-json-schema-validator

$(eval $(host-cmake-package))

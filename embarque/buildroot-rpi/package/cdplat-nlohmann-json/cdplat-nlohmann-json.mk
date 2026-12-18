################################################################################
# nlohmann/json pour la machine de compilation : Buildroot n'en fournit pas de version
# hote. Sert a compiler le cdpack hote (fabrication du pack d'interface).
################################################################################
CDPLAT_NLOHMANN_JSON_VERSION = 3.12.0
CDPLAT_NLOHMANN_JSON_SOURCE = json-$(CDPLAT_NLOHMANN_JSON_VERSION).tar.gz
CDPLAT_NLOHMANN_JSON_SITE = $(call github,nlohmann,json,v$(CDPLAT_NLOHMANN_JSON_VERSION))
CDPLAT_NLOHMANN_JSON_LICENSE = MIT
CDPLAT_NLOHMANN_JSON_LICENSE_FILES = LICENSE.MIT
HOST_CDPLAT_NLOHMANN_JSON_CONF_OPTS = -DJSON_BuildTests=OFF -DJSON_MultipleHeaders=ON

$(eval $(host-cmake-package))

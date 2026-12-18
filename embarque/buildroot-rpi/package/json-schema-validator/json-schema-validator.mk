################################################################################
# json-schema-validator : cible nlohmann_json_schema_validator::validator
################################################################################
JSON_SCHEMA_VALIDATOR_VERSION = 2.4.0
JSON_SCHEMA_VALIDATOR_SITE = $(call github,pboettch,json-schema-validator,$(JSON_SCHEMA_VALIDATOR_VERSION))
JSON_SCHEMA_VALIDATOR_LICENSE = MIT
JSON_SCHEMA_VALIDATOR_LICENSE_FILES = LICENSE
JSON_SCHEMA_VALIDATOR_INSTALL_STAGING = YES
JSON_SCHEMA_VALIDATOR_DEPENDENCIES = json-for-modern-cpp
HOST_JSON_SCHEMA_VALIDATOR_DEPENDENCIES = host-cdplat-nlohmann-json
JSON_SCHEMA_VALIDATOR_CONF_OPTS = -DJSON_VALIDATOR_BUILD_TESTS=OFF \
	-DJSON_VALIDATOR_BUILD_EXAMPLES=OFF -DJSON_VALIDATOR_INSTALL=ON \
	-DJSON_VALIDATOR_HUNTER=OFF -DNLOHMANN_JSON_DIRECTORY=
HOST_JSON_SCHEMA_VALIDATOR_CONF_OPTS = $(JSON_SCHEMA_VALIDATOR_CONF_OPTS)

$(eval $(cmake-package))
$(eval $(host-cmake-package))

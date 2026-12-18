################################################################################
# miniz : bibliotheque et configuration CMake (cible miniz::miniz)
################################################################################
MINIZ_VERSION = 3.1.2
MINIZ_SITE = $(call github,richgel999,miniz,$(MINIZ_VERSION))
MINIZ_LICENSE = MIT
MINIZ_LICENSE_FILES = LICENSE
MINIZ_INSTALL_STAGING = YES
MINIZ_CONF_OPTS = -DBUILD_EXAMPLES=OFF -DBUILD_FUZZERS=OFF -DBUILD_TESTS=OFF \
	-DBUILD_HEADER_ONLY=OFF -DINSTALL_PROJECT=ON
HOST_MINIZ_CONF_OPTS = $(MINIZ_CONF_OPTS)

$(eval $(cmake-package))
$(eval $(host-cmake-package))

################################################################################
# cdplat-in3d : compile depuis le depot local (racine du depot par defaut)
################################################################################
CDPLAT_IN3D_VERSION = local
CDPLAT_IN3D_SITE = $(call qstrip,$(BR2_PACKAGE_CDPLAT_IN3D_SOURCE_DIR))
CDPLAT_IN3D_SITE_METHOD = local
CDPLAT_IN3D_LICENSE_FILES = THIRD_PARTY.md
CDPLAT_IN3D_DEPENDENCIES = host-pkgconf sdl3 alsa-lib ffmpeg fftw-double taglib \
	libcdio libcdio-paranoia sqlite webp json-for-modern-cpp libcurl openssl eudev \
	miniz libsodium json-schema-validator host-cdplat-cdpack libegl libgles

ifeq ($(BR2_PACKAGE_LIBGPIOD2),y)
CDPLAT_IN3D_DEPENDENCIES += libgpiod2
endif

CDPLAT_IN3D_CONF_OPTS = \
	-DCDP_AUDIO_BACKEND=ALSA \
	-DCDP_CD_BACKEND=LIBCDIO \
	-DCDP_BUILD_TESTS=OFF \
	-DCDP_BUILD_TOOLS=OFF \
	-DCDP_WITH_BLUETOOTH=OFF \
	-DCDP_WITH_LIBDISCID=OFF \
	-DCDP_STYLE_CARROUSEL_3D=ON \
	-DCDP_HOST_CDPACK=$(HOST_DIR)/bin/cdpack

$(eval $(cmake-package))

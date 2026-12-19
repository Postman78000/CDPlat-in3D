################################################################################
# cdplat-splash : écran d'attente du démarrage, sur /dev/fb0
################################################################################
CDPLAT_SPLASH_VERSION = local
CDPLAT_SPLASH_SITE = $(BR2_EXTERNAL_CDPLAT_PATH)/package/cdplat-splash/src
CDPLAT_SPLASH_SITE_METHOD = local

# En-têtes stb et images pris dans le dépôt
CDPLAT_SPLASH_REPO = $(BR2_EXTERNAL_CDPLAT_PATH)/../..

define CDPLAT_SPLASH_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -I$(CDPLAT_SPLASH_REPO)/third_party/stb \
		$(@D)/cdplat-splash.c -o $(@D)/cdplat-splash -lm
endef

define CDPLAT_SPLASH_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/cdplat-splash $(TARGET_DIR)/usr/bin/cdplat-splash
	mkdir -p $(TARGET_DIR)/usr/share/cdplat-splash
	$(INSTALL) -m 0644 $(CDPLAT_SPLASH_REPO)/embarque/splash/*.png $(TARGET_DIR)/usr/share/cdplat-splash/
endef

$(eval $(generic-package))

include $(TOPDIR)/rules.mk

PKG_NAME:=wiro-brand
PKG_VERSION:=1.0.0
PKG_RELEASE:=6
PKG_LICENSE:=GPL-2.0-or-later
PKG_MAINTAINER:=Wiro Maintainer

include $(INCLUDE_DIR)/package.mk

define Package/wiro-brand
  SECTION:=utils
  CATEGORY:=Utilities
  TITLE:=Wiro iStore first-boot defaults
  DEPENDS:=+luci-base +luci-theme-argon +luci-theme-bootstrap
endef

define Package/wiro-brand/description
 First-boot LuCI branding policy for the XG2010G "Wiro iStore" firmware:
 Chinese UI language, Argon as the default theme with a login-page guard,
 and a factory root credential for an empty shadow field.
 Board network/LED/hostname defaults stay owned by
 target/linux/airoha base-files.
endef

# Work from the pinned theme sources, not the installed templates: LuCI may
# compile the latter to ucode bytecode. Only the display-only login file is
# modified; leave the rest of each theme (and its package ownership) intact.
WIRO_TEMPLATES:=usr/share/ucode/luci/template/themes
WIRO_ARGON:=$(TOPDIR)/feeds/kenzok8/luci-theme-argon/ucode/template/themes/argon/sysauth.ut
WIRO_BOOTSTRAP:=$(TOPDIR)/feeds/luci/themes/luci-theme-bootstrap/ucode/template/themes
WIRO_BOOTSTRAP_VARIANTS:=bootstrap bootstrap-dark bootstrap-light
STAMP_PREPARED_DEPENDS += $(WIRO_ARGON) $(foreach theme,$(WIRO_BOOTSTRAP_VARIANTS),$(WIRO_BOOTSTRAP)/$(theme)/sysauth.ut)

define Build/Compile
	$(INSTALL_DIR) $(PKG_BUILD_DIR)/$(WIRO_TEMPLATES)/argon
	$(INSTALL_DATA) $(WIRO_ARGON) $(PKG_BUILD_DIR)/$(WIRO_TEMPLATES)/argon/sysauth.ut
	$(foreach theme,$(WIRO_BOOTSTRAP_VARIANTS), \
		$(INSTALL_DIR) $(PKG_BUILD_DIR)/$(WIRO_TEMPLATES)/$(theme); \
		$(INSTALL_DATA) $(WIRO_BOOTSTRAP)/$(theme)/sysauth.ut $(PKG_BUILD_DIR)/$(WIRO_TEMPLATES)/$(theme)/sysauth.ut;)
	sh ./files/login-hint.sh $(PKG_BUILD_DIR)
endef

define Package/wiro-brand/install
	$(INSTALL_DIR) $(1)/etc/uci-defaults
	$(INSTALL_BIN) ./files/etc/uci-defaults/* $(1)/etc/uci-defaults/
	$(INSTALL_DIR) $(1)/usr/libexec/wiro-brand
	$(CP) $(PKG_BUILD_DIR)/$(WIRO_TEMPLATES)/. $(1)/usr/libexec/wiro-brand/
endef

define Package/wiro-brand/postinst
#!/bin/sh
set -e
for template in "$${IPKG_INSTROOT}/usr/libexec/wiro-brand/"*/sysauth.ut; do
	theme=$${template%/sysauth.ut}
	destination="$${IPKG_INSTROOT}/$(WIRO_TEMPLATES)/$${theme##*/}/sysauth.ut"
	[ -f "$$destination" ]
	cp -f "$$template" "$$destination"
done
endef

$(eval $(call BuildPackage,wiro-brand))

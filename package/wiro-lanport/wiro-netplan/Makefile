# SPDX-License-Identifier: GPL-2.0-only
include $(TOPDIR)/rules.mk

PKG_NAME:=wiro-netplan
PKG_VERSION:=1.0.0
PKG_RELEASE:=1
PKG_LICENSE:=GPL-2.0-only

include $(INCLUDE_DIR)/package.mk

define Package/wiro-netplan
  SECTION:=net
  CATEGORY:=Network
  TITLE:=XG2010G port roles, multi-WAN, multi-dial and link aggregation plan
  DEPENDS:=@TARGET_airoha +ucode +ucode-mod-uci +ucode-mod-fs +ucode-mod-math \
	+mwan3 +kmod-macvlan +kmod-bonding
  PKGARCH:=all
endef

define Package/wiro-netplan/description
 Derives br-lan membership, optical VLAN bridges, per-port devices, firewall
 zones, macvlan multi-dial lines, the bonding device and the mwan3
 configuration from the port roles and wiro_net settings, so the LuCI pages
 and the IPTV app always agree.
endef

define Package/wiro-netplan/conffiles
/etc/config/wiro_net
endef

define Build/Compile
endef

define Package/wiro-netplan/install
	$(INSTALL_DIR) $(1)/usr/libexec $(1)/etc/init.d $(1)/etc/config
	$(INSTALL_BIN) ./files/wiro-netplan $(1)/usr/libexec/wiro-netplan
	$(INSTALL_BIN) ./files/wiro-net.init $(1)/etc/init.d/wiro-net
	$(INSTALL_CONF) ./files/wiro_net.config $(1)/etc/config/wiro_net
endef

$(eval $(call BuildPackage,wiro-netplan))

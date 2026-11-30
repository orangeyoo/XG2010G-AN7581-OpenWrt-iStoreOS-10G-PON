# SPDX-License-Identifier: GPL-2.0-only
include $(TOPDIR)/rules.mk

LUCI_TITLE:=XG2010G ports and broadband (multi-WAN, multi-dial, aggregation)
LUCI_DEPENDS:=+luci-base +luci-proto-lanport +luci-proto-ppp +wiro-netplan \
	+luci-app-mwan3 @TARGET_airoha
LUCI_PKGARCH:=all
PKG_VERSION:=1.0.0
PKG_RELEASE:=1
PKG_LICENSE:=GPL-2.0-only

include $(TOPDIR)/feeds/luci/luci.mk

# call BuildPackage - OpenWrt buildroot signature

# SPDX-License-Identifier: GPL-2.0-only

include $(TOPDIR)/rules.mk

PKG_NAME:=luci-app-xg2010g-pon
PKG_VERSION:=1.0.0
PKG_RELEASE:=1
PKG_LICENSE:=GPL-2.0-only
LUCI_TITLE:=PON status for the Gemtek XG2010G
LUCI_DESCRIPTION:=Read-only status view for the PON WAN (pon/pon0/omci/oam), \
 Ethernet port speeds, xPON driver modules, PON firmware blobs and the \
 recent pon-related log tail.
LUCI_DEPENDS:=+luci-base +rpcd +ethtool-full\
	@TARGET_airoha_an7581_DEVICE_gemtek_xg2010g-ubi
LUCI_PKGARCH:=all

include $(TOPDIR)/feeds/luci/luci.mk

# call BuildPackage - OpenWrt package scanner signature; luci.mk builds the package.

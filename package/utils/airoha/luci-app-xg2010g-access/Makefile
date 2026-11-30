# SPDX-License-Identifier: GPL-2.0-only
include $(TOPDIR)/rules.mk
PKG_VERSION:=1.0.0
PKG_RELEASE:=1
PKG_LICENSE:=GPL-2.0-only
LUCI_TITLE:=XG2010G operator-defined Internet and IPTV access
LUCI_PKGARCH:=all
LUCI_DEPENDS:=+luci-base +rpcd-mod-ucode +ucode-mod-uci +ucode-mod-fs +luci-proto-ppp @TARGET_airoha
include $(TOPDIR)/feeds/luci/luci.mk
# call BuildPackage - package scanner signature

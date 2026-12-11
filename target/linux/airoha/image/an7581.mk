define Build/an7581-emmc-bl2-bl31-uboot
  head -c $$((0x800)) /dev/zero > $@
  cat $(STAGING_DIR_IMAGE)/an7581_$1-bl2.fip >> $@
  dd if=$(STAGING_DIR_IMAGE)/an7581_$1-bl31-u-boot.fip of=$@ bs=1 seek=$$((0x20000)) conv=notrunc
endef

define Build/an7581-preloader
  cat $(STAGING_DIR_IMAGE)/an7581_$1-bl2.fip >> $@
endef

define Build/an7581-bl31-uboot
  cat $(STAGING_DIR_IMAGE)/an7581_$1-bl31-u-boot.fip >> $@
endef

define Build/an7581-chainloader
  $(INSTALL_DIR) $(KDIR)/chainload-fit-$(notdir $@)
  @if [ -f "$(STAGING_DIR_IMAGE)/an7581_$1-u-boot.bin.lzma" ]; then \
    KERNEL="$(STAGING_DIR_IMAGE)/an7581_$1-u-boot.bin.lzma"; \
    COMP="lzma"; \
  else \
    KERNEL="$(STAGING_DIR_IMAGE)/an7581_$1-u-boot.bin"; \
    COMP="none"; \
  fi; \
  $(TOPDIR)/scripts/mkits.sh \
    -D $(DEVICE_NAME) \
    -o $(KDIR)/chainload-fit-$(notdir $@)/u-boot.its \
    -k $$KERNEL \
    -C $$COMP \
    -a 0x80200000 -e 0x80200000 \
    -c conf-uboot \
    -A arm64 -v u-boot \
    -d $(STAGING_DIR_IMAGE)/an7581_$1-u-boot.dtb \
    -s 0x82000000
  PATH=$(LINUX_DIR)/scripts/dtc:$(PATH) \
    $(STAGING_DIR_HOST)/bin/mkimage \
    -D "-i $(KDIR)/chainload-fit-$(notdir $@)" \
    -f $(KDIR)/chainload-fit-$(notdir $@)/u-boot.its \
    $(STAGING_DIR_IMAGE)/an7581_$1-chainload-u-boot.itb
  cat $(STAGING_DIR_IMAGE)/an7581_$1-chainload-u-boot.itb >> $@
endef

define Device/FitImageLzma
	KERNEL_SUFFIX := -uImage.itb
	KERNEL = kernel-bin | lzma | fit lzma $$(KDIR)/image-$$(DEVICE_DTS).dtb
	KERNEL_NAME := Image
endef

define Device/airoha_an7581-evb
  $(call Device/FitImageLzma)
  DEVICE_VENDOR := Airoha
  DEVICE_MODEL := AN7581 Evaluation Board (SNAND)
  DEVICE_PACKAGES := kmod-leds-pwm kmod-i2c-an7581 kmod-pwm-airoha kmod-input-gpio-keys-polled
  DEVICE_DTS := an7581-evb
  DEVICE_DTS_CONFIG := config@1
  IMAGE/sysupgrade.bin := append-kernel | pad-to 128k | append-rootfs | pad-rootfs | append-metadata
  ARTIFACT/preloader.bin := an7581-preloader rfb
  ARTIFACT/bl31-uboot.fip := an7581-bl31-uboot rfb
  ARTIFACTS := preloader.bin bl31-uboot.fip
endef
TARGET_DEVICES += airoha_an7581-evb

define Device/airoha_an7581-evb-emmc-eagle
  DEVICE_VENDOR := Airoha
  DEVICE_MODEL := AN7581 Evaluation Board (eMMC + Eagle)
  DEVICE_DTS := an7581-evb-emmc-eagle
  DEVICE_PACKAGES := kmod-i2c-an7581 airoha-en7581-mt7996-npu-firmware \
		    kmod-mt7996-firmware wpad-basic-mbedtls
  ARTIFACT/preloader.bin := an7581-preloader rfb
  ARTIFACT/bl31-uboot.fip := an7581-bl31-uboot rfb
  ARTIFACTS := preloader.bin bl31-uboot.fip
endef
TARGET_DEVICES += airoha_an7581-evb-emmc-eagle

define Device/airoha_an7581-evb-emmc-kite
  DEVICE_VENDOR := Airoha
  DEVICE_MODEL := AN7581 Evaluation Board (eMMC + Kite)
  DEVICE_DTS := an7581-evb-emmc-kite
  DEVICE_PACKAGES := kmod-i2c-an7581 airoha-en7581-npu-firmware \
		    kmod-mt7992-firmware wpad-basic-mbedtls
  ARTIFACT/preloader.bin := an7581-preloader rfb
  ARTIFACT/bl31-uboot.fip := an7581-bl31-uboot rfb
  ARTIFACTS := preloader.bin bl31-uboot.fip
endef
TARGET_DEVICES += airoha_an7581-evb-emmc-kite

define Device/gemtek_w1700k-ubi
  DEVICE_VENDOR := Gemtek
  DEVICE_MODEL := W1700K
  DEVICE_VARIANT := UBI
  DEVICE_ALT0_VENDOR := CenturyLink
  DEVICE_ALT0_MODEL := W1700K
  DEVICE_ALT0_VARIANT := UBI
  DEVICE_ALT1_VENDOR := Lumen
  DEVICE_ALT1_MODEL := W1700K
  DEVICE_ALT1_VARIANT := UBI
  DEVICE_ALT2_VENDOR := Quantum Fiber
  DEVICE_ALT2_MODEL := W1700K
  DEVICE_ALT2_VARIANT := UBI
  DEVICE_DTS := an7581-w1700k-ubi
  DEVICE_COMPAT_VERSION := 2.0
  DEVICE_COMPAT_MESSAGE := Partition table has been changed to cooperate \
       with the vendor bootloader with regard to the BMT/BBT partition at \
       the end of flash. A reinstall including corrected chainloader is needed.
  DEVICE_PACKAGES := airoha-en7581-mt7996-npu-firmware ethtool-full fitblk kmod-i2c-an7581 \
		    kmod-hwmon-nct7802 kmod-mt7996-firmware kmod-phy-realtek \
		    wpad-basic-mbedtls \
		    rtl826x-firmware
  UBINIZE_OPTS := -E 5
  BLOCKSIZE := 128k
  PAGESIZE := 2048
  UBOOTENV_IN_UBI := 1
  KERNEL_IN_UBI := 1
  KERNEL := kernel-bin | gzip
  KERNEL_INITRAMFS := kernel-bin | lzma | \
	fit lzma $$(KDIR)/image-$$(firstword $$(DEVICE_DTS)).dtb with-initrd | pad-to 128k
  KERNEL_INITRAMFS_SUFFIX := -recovery.itb
  IMAGES := sysupgrade.itb
  IMAGE/sysupgrade.itb := append-kernel | fit gzip $$(KDIR)/image-$$(firstword $$(DEVICE_DTS)).dtb external-static-with-rootfs | append-metadata
  ARTIFACTS := chainload-uboot.itb
  ARTIFACT/chainload-uboot.itb := an7581-chainloader gemtek_w1700k
  SOC := an7581
endef
TARGET_DEVICES += gemtek_w1700k-ubi


define Device/nokia_valyrian
  DEVICE_VENDOR := Nokia
  DEVICE_MODEL := Valyrian
  DEVICE_DTS := an7581-nokia-valyrian
  DEVICE_PACKAGES := kmod-spi-gpio kmod-gpio-nxp-74hc164 kmod-leds-gpio \
    kmod-i2c-an7581 kmod-i2c-gpio kmod-iio-richtek-rtq6056 \
    kmod-sfp kmod-phy-aeonsemi-as21xxx \
    kmod-mt7996-firmware airoha-en7581-mt7996-npu-firmware \
    kmod-usb3
  ARTIFACT/preloader.bin := an7581-preloader nokia_valyrian
  ARTIFACT/bl31-uboot.fip := an7581-bl31-uboot nokia_valyrian
  ARTIFACTS := preloader.bin bl31-uboot.fip
endef
TARGET_DEVICES += nokia_valyrian

define Device/nokia_xg-040g-md-common
  $(call Device/FitImageLzma)
  DEVICE_VENDOR := Nokia
  DEVICE_MODEL := XG-040G-MD
  BLOCKSIZE := 128k
  PAGESIZE := 2048
  UBINIZE_OPTS := -E 5
  DEVICE_PACKAGES := kmod-gpio-button-hotplug kmod-leds-gpio \
	kmod-phy-airoha-en8811h kmod-regulator-userspace-consumer \
	kmod-usb-ledtrig-usbport kmod-usb3
endef

define Device/nokia_xg-040g-md
  $(call Device/nokia_xg-040g-md-common)
  DEVICE_DTS := an7581-nokia_xg-040g-md
  DEVICE_DTS_CONFIG := config@1
  IMAGE_SIZE := 131968k
  KERNEL_SIZE := 8192k
  IMAGES += factory-kernel.bin factory-rootfs.bin
  IMAGE/factory-kernel.bin := append-kernel
  IMAGE/factory-rootfs.bin := append-ubi | check-size
  IMAGE/sysupgrade.bin := sysupgrade-tar | append-metadata
endef
TARGET_DEVICES += nokia_xg-040g-md

define Device/nokia_xg-040g-md-ubi
  $(call Device/nokia_xg-040g-md-common)
  DEVICE_VARIANT := (UBI)
  DEVICE_DTS := an7581-nokia_xg-040g-md-ubi
  UBOOTENV_IN_UBI := 1
  KERNEL_IN_UBI := 1
  KERNEL := kernel-bin | gzip
  KERNEL_INITRAMFS := kernel-bin | lzma | \
	fit lzma $$(KDIR)/image-$$(firstword $$(DEVICE_DTS)).dtb with-initrd | pad-to 128k
  KERNEL_INITRAMFS_SUFFIX := -recovery.itb
  IMAGES := sysupgrade.itb
  IMAGE/sysupgrade.itb := append-kernel | \
	fit gzip $$(KDIR)/image-$$(firstword $$(DEVICE_DTS)).dtb external-static-with-rootfs | \
	append-metadata
  DEVICE_PACKAGES += fitblk
  ARTIFACT/bl31-uboot.fip := an7581-bl31-uboot nokia_xg-040g-md
  ARTIFACT/preloader.bin := an7581-preloader nokia_xg-040g-md
  ARTIFACTS := bl31-uboot.fip preloader.bin
endef
TARGET_DEVICES += nokia_xg-040g-md-ubi
define Device/gemtek_xg2010g-ubi
  DEVICE_VENDOR := Gemtek
  DEVICE_MODEL := XG2010G
  DEVICE_VARIANT := stock-layout (experimental, no sysupgrade)
  DEVICE_DTS := an7581-gemtek-xg2010g-ubi
  # Source-integration artifacts only; no validated stock ECNT container.
  # Normal raw kernel+rootfs and RAM initramfs recovery are distinct.
  # Neither artifact authorizes flashing; platform.sh rejects both entry points.
  DEVICE_COMPAT_VERSION := 3.0
  DEVICE_COMPAT_MESSAGE := XG2010G stock upgrade blocked: ECNT container, boot slot, recovery and per-unit data protection are unverified.
  DEVICE_PACKAGES := ethtool-full ip-bridge ip-full iperf3 \
		    mdio-tools phytool tcpdump \
		    kmod-leds-gpio kmod-gpio-button-hotplug \
		    kmod-i2c-an7581 kmod-phy-realtek kmod-phy-airoha-en8811h \
		    rtl826x-firmware kmod-airoha-net-debug \
		    -airoha-an7581-mt7996-board -airoha-en7581-mt7996-npu-firmware \
		    -kmod-mac80211 -kmod-mt7996-firmware -kmod-mt7996e \
		    -wpad-mbedtls -wpad-mesh-mbedtls -wireless-regdb \
		    luci luci-app-firewall luci-app-package-manager \
		    luci-app-xpon \
		    xpon-agent \
		    luci-i18n-base-zh-cn luci-i18n-firewall-zh-cn \
		    luci-i18n-package-manager-zh-cn \
		    luci-mod-admin-full luci-proto-ppp luci-theme-bootstrap \
		    rpcd-mod-rrdns uhttpd uhttpd-mod-ubus
  BLOCKSIZE := 128k
  PAGESIZE := 2048
  KERNEL := kernel-bin | append-dtb | pad-to 128k
  KERNEL_INITRAMFS := kernel-bin | lzma | \
	fit lzma $$(KDIR)/image-$$(firstword $$(DEVICE_DTS)).dtb with-initrd | pad-to 128k
  KERNEL_INITRAMFS_SUFFIX := -recovery.itb
  IMAGES := tclinux-lab.bin
  IMAGE/tclinux-lab.bin := append-kernel | append-rootfs | append-metadata
  SUPPORTED_DEVICES := gemtek,xg2010g-ubi gemtek,xg2010g
  SOC := an7581
endef
TARGET_DEVICES += gemtek_xg2010g-ubi

# User-selected option 2: emit FIT only; no updater or bootloader is enabled.
define Device/gemtek_xg2010g-openubi-lab
  $(call Device/gemtek_xg2010g-ubi)
  DEVICE_VARIANT := open-UBI read-only lab (upgrade blocked)
  FIT_HASH_ALGO := sha256
  DEVICE_DTS := an7581-gemtek-xg2010g-openubi-lab an7581-gemtek-xg2010g-ram-lab
  DEVICE_COMPAT_VERSION := 4.0
  DEVICE_COMPAT_MESSAGE := Read-only open-UBI lab FIT only. Not a stock upgrade, not a migration image; all flash writers remain blocked.
  DEVICE_PACKAGES += fitblk luci-app-xg2010g-access igmpproxy
  UBOOTENV_IN_UBI := 1
  KERNEL_IN_UBI := 1
  KERNEL := kernel-bin | gzip
  KERNEL_INITRAMFS := kernel-bin | lzma | fit lzma $$(KDIR)/image-an7581-gemtek-xg2010g-ram-lab.dtb with-initrd | pad-to 128k
  IMAGES := sysupgrade.itb
  IMAGE/sysupgrade.itb := append-kernel | fit gzip $$(KDIR)/image-an7581-gemtek-xg2010g-openubi-lab.dtb external-static-with-rootfs | append-metadata
  SUPPORTED_DEVICES := gemtek,xg2010g-openubi-lab
  ARTIFACTS :=
endef
TARGET_DEVICES += gemtek_xg2010g-openubi-lab

# Wiro iStore first firmware for the XG2010G: open-UBI FIT layout.
# Board identity is wiro,xg2010g everywhere (DTB first compatible,
# sysupgrade SUPPORTED_DEVICES and runtime board_name), pinning the image
# to Wiro boot chains. The running flash layout is re-verified at upgrade
# time by lib/upgrade/platform.sh before any write.
define Device/gemtek_xg2010g-wiro
  DEVICE_VENDOR := Wiro
  DEVICE_MODEL := XG2010G
  DEVICE_VARIANT := Wiro iStore
  DEVICE_DTS := an7581-gemtek-xg2010g-wiro
  # Keep DTB symbols (__symbols__) for runtime debug overlays.
  DEVICE_DTC_FLAGS := -@
  DEVICE_COMPAT_VERSION := 1.0
  DEVICE_COMPAT_MESSAGE := Wiro iStore 1.2 uses the XG2010G open-UBI flash \
       layout (bl2 at 0x0, writable ubi at 0x20000). Sysupgrade rewrites \
       only the UBI fit/rootfs_data volumes and verifies them after \
       writing; bl2, fip, factory and the U-Boot env volumes are never \
       touched.
  DEVICE_PACKAGES := ethtool-full fitblk ip-bridge ip-full iperf3 \
		    mdio-tools phytool tcpdump \
		    kmod-leds-gpio kmod-gpio-button-hotplug \
		    kmod-i2c-an7581 kmod-phy-realtek kmod-phy-airoha-en8811h \
		    rtl826x-firmware kmod-airoha-net-debug \
		    -airoha-an7581-mt7996-board -airoha-en7581-mt7996-npu-firmware \
		    -kmod-mac80211 -kmod-mt7996-firmware -kmod-mt7996e \
		    -wpad-mbedtls -wpad-mesh-mbedtls -wireless-regdb \
		    luci luci-app-firewall luci-app-package-manager \
		    luci-mod-admin-full luci-proto-ppp luci-theme-bootstrap \
		    rpcd-mod-rrdns uhttpd uhttpd-mod-ubus \
		    luci-theme-argon luci-app-argon-config \
		    luci-app-store taskd luci-lib-taskd luci-lib-xterm \
		    luci-app-istorex luci-app-quickstart quickstart \
		    luci-i18n-base-zh-cn luci-i18n-firewall-zh-cn \
		    luci-i18n-package-manager-zh-cn \
		    -dnsmasq dnsmasq-full wiro-brand \
		    kmod-airoha-en7572 kmod-airoha-xpon airoha-ponctl airoha-pond \
		    airoha-pon-debug i2c-tools \
		    luci-app-pon luci-i18n-pon-zh-cn \
		    luci-app-iptv luci-i18n-iptv-zh-cn \
		    luci-proto-lanport luci-i18n-lanport-zh-cn \
		    luci-app-wiro-net luci-i18n-mwan3-zh-cn kmod-nft-fullcone
  BLOCKSIZE := 128k
  PAGESIZE := 2048
  UBINIZE_OPTS := -E 5
  UBOOTENV_IN_UBI := 1
  KERNEL_IN_UBI := 1
  KERNEL := kernel-bin | gzip
  KERNEL_INITRAMFS := kernel-bin | lzma | \
	fit lzma $$(KDIR)/image-an7581-gemtek-xg2010g-wiro.dtb with-initrd | pad-to 128k
  KERNEL_INITRAMFS_SUFFIX := -recovery.itb
  IMAGES := sysupgrade.itb
  IMAGE/sysupgrade.itb := append-kernel | \
	fit gzip $$(KDIR)/image-an7581-gemtek-xg2010g-wiro.dtb external-static-with-rootfs | \
	append-metadata
  SUPPORTED_DEVICES := wiro,xg2010g
  SOC := an7581
endef
TARGET_DEVICES += gemtek_xg2010g-wiro

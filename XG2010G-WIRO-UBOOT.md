# Wiro U-Boot for the Gemtek XG2010G · WIRO U-BOOT 1.1

English version below.

![XG2010G Wiro U-Boot Web 恢复控制台](image.png)

本分支是 **Wiro U-Boot 1.1** 的完整源码（不带历史的快照），对应 Releases 中的 `bl31-u-boot.fip`，版本字符串 `U-Boot 2026.07-wiro-g61eaacd80bac`（317,440 字节；BL31 与 1.0 发布的字节相同，U-Boot 本体与 1.0 只差 31 字节：版本字符串、编译时间、设备标识）。固件源码在默认分支 `source-1.0`，刷机和使用说明见仓库首页 [README](https://github.com/orangeyoo/XG2010G-AN7581-OpenWrt-iStoreOS-10G-PON)。

## 相对上游的改动

基于 [pbs05/uboot-an758x](https://github.com/pbs05/uboot-an758x) `main`（`339ff442`），Wiro 共改动 14 个文件：

| 文件 | 改动 |
|---|---|
| `net/lwip/httpd.c`、`net/lwip/httpd-page.html`、`net/lwip/Makefile`、`scripts/Makefile.lib`、`scripts/minify-httpd-page.py` | Web 恢复控制台：三个标签页（更新系统固件 / 更新 U-Boot / 备份），上传 → 校验 → 写入 → 回读校验分阶段进度，成功后 5 秒自动重启；页面在构建期压缩 |
| `arch/arm/mach-airoha/Kconfig`、`arch/arm/mach-airoha/recovery-button.c` | 新增 `AIROHA_RECOVERY_BUTTON_HOLD_MS`：按住 Reset 1.5 秒才进入恢复模式，避免误触 |
| `configs/an7581_gemtek_xg2010g_defconfig`、`board/airoha/an7581/an7581_gemtek_xg2010g.env`、`include/env/airoha/an758x.env` | 板级配置：`WIRO>` 提示符、`-wiro` 版本后缀、默认地址 `192.168.255.1`、启动菜单标题 |
| `dts/upstream/src/arm64/airoha/an7581-gemtek-xg2010g.dts` | compatible 以 `wiro,xg2010g` 开头：接受 Wiro iStore 1.1 固件和 `gemtek,xg2010g-ubi` 的 FIT 固件；1.0 固件带的是改名前的标识，不再接受。设备从 1.0 升级时先在本分支的「更新 U-Boot」页刷入（该页不检查标识），再刷新固件 |
| `cmd/ubi.c`、`include/ubi_uboot.h`、`lib/lmb.c` | 导出 UBI 分块写入接口供恢复页使用；为 lmb 预留 `0x1e800000` |

本分支不带上游的 `.github/workflows/build.yml`：那是 pbs05 仓库的多板卡 CI，会在 tag 上自动发布全部板卡的未签名产物，不适用于本仓库。源码本身与上游一致，未做其它删改。

## 构建

```sh
export CROSS_COMPILE=aarch64-linux-gnu-
export ARM32_CROSS_COMPILE=arm-none-eabi-
export MBEDTLS_DIR=/path/to/mbedtls-3.4.1
export AIROHA_SIGN_KEY_PATH=/path/to/rot-key.pem   # BootROM 接受的 RSA-4096 ROT 私钥
scripts/build-an758x.sh xg2010g
```

产物在 `output/xg2010g/`：`an7581-gemtek-xg2010g-bl31-u-boot.fip` 和 `an7581-gemtek-xg2010g-preloader.bin`。未签名的 BL2 会让设备无提示地无法启动，请勿刷入未签名的镜像。签名私钥不在本仓库中。

## 安全说明

恢复控制台只在恢复模式下监听（`192.168.255.1:80`），没有密码，这是沿用上游 pbs05 的设计。操作时让电脑直连设备，不要把处于恢复模式的设备接入不可信的网络。

---

# Wiro U-Boot for the Gemtek XG2010G · WIRO U-BOOT 1.1

This branch is the complete source of **Wiro U-Boot 1.1** as a history-free snapshot. It matches the `bl31-u-boot.fip` published in Releases, version string `U-Boot 2026.07-wiro-g61eaacd80bac` (317,440-byte FIP; its BL31 is the blob published with 1.0 and its U-Boot differs from the 1.0 binary in 31 bytes: version string, build time, board identifier). Firmware sources live on the default branch `source-1.0`; see the repository [README](https://github.com/orangeyoo/XG2010G-AN7581-OpenWrt-iStoreOS-10G-PON) for flashing and usage.

## Changes over upstream

Based on [pbs05/uboot-an758x](https://github.com/pbs05/uboot-an758x) `main` (`339ff442`) with 14 files changed:

| Files | Change |
|---|---|
| `net/lwip/httpd.c`, `net/lwip/httpd-page.html`, `net/lwip/Makefile`, `scripts/Makefile.lib`, `scripts/minify-httpd-page.py` | Web recovery console: three tabs (firmware / U-Boot / backup), per-stage upload → verify → write → read-back progress, automatic reboot 5 seconds after success; the page is minified at build time |
| `arch/arm/mach-airoha/Kconfig`, `arch/arm/mach-airoha/recovery-button.c` | `AIROHA_RECOVERY_BUTTON_HOLD_MS`: recovery mode needs a 1.5 s Reset hold |
| `configs/an7581_gemtek_xg2010g_defconfig`, `board/airoha/an7581/an7581_gemtek_xg2010g.env`, `include/env/airoha/an758x.env` | Board configuration: `WIRO>` prompt, `-wiro` version suffix, default address `192.168.255.1`, boot menu title |
| `dts/upstream/src/arm64/airoha/an7581-gemtek-xg2010g.dts` | `wiro,xg2010g` leads the compatible list: accepts Wiro iStore 1.1 FIT images and `gemtek,xg2010g-ubi` FIT images; firmware 1.0 carries the pre-rename identifier and is no longer accepted. A 1.0 device updates U-Boot first on the **Update U-Boot** tab (no identifier check there), then the firmware |
| `cmd/ubi.c`, `include/ubi_uboot.h`, `lib/lmb.c` | Export the chunked UBI write interface for the recovery page; reserve `0x1e800000` for lmb |

This branch omits the upstream `.github/workflows/build.yml`: that CI belongs to the pbs05 repository, builds every board and would publish unsigned artifacts for all of them on a tag. Nothing else was removed or changed.

## Building

```sh
export CROSS_COMPILE=aarch64-linux-gnu-
export ARM32_CROSS_COMPILE=arm-none-eabi-
export MBEDTLS_DIR=/path/to/mbedtls-3.4.1
export AIROHA_SIGN_KEY_PATH=/path/to/rot-key.pem   # RSA-4096 ROT key accepted by the BootROM
scripts/build-an758x.sh xg2010g
```

Artifacts land in `output/xg2010g/`: `an7581-gemtek-xg2010g-bl31-u-boot.fip` and `an7581-gemtek-xg2010g-preloader.bin`. An unsigned BL2 leaves the device silently unbootable; never flash unsigned images. The signing key is not part of this repository.

## Security note

The recovery console only listens in recovery mode (`192.168.255.1:80`) and has no password, a design inherited from upstream pbs05. Keep the PC directly attached and do not connect a device in recovery mode to an untrusted network.

# XG2010G PON (pbs05 PonWrt stack)

Since 2026-11-19 the Wiro image runs the pbs05 PonWrt PON stack. It replaces the earlier Sirherobrine23-based xPON port (`xpon-agent`, `luci-app-xpon`, `xpon-optical`, `luci-app-wiro-pon`, `luci-app-wiro-iptv`).

## Kernel

The base remains Linux 6.18.53 plus this tree's patch sets. Our xPON series 9999-400..411 and 9999-413 are gone. The patches below are PonWrt's (`pbs05/ponwrt`), ported by hand onto the k1710 airoha driver:

- `9999-420` = PonWrt `608` PON line modes in `pcs-airoha` (the PON state lives next to `priv->interface`)
- `9999-421` = PonWrt `922` GDM2 `pon%d` data path, OMCI/OAM control path and the `include/linux/airoha-eth.h` controller API. It uses `AIROHA_PRIV_F_PON` in our `u32` priv flags; RX keeps the SOE, LRO and coherent-ring paths.
- `9999-422` = PonWrt `925` PON PPE offload metadata. The extra bridge-subflow and SOE template callers pass `egress_dev`.

PonWrt `202-28` (TX_DISABLE pin group) is not needed: our `203-08` already drops GPIO38 (pin 51) from the AN7581 `pon` group.

## Packages (`package/airoha-pon`, see `PROVENANCE`)

- `openwrt-pon-drivers`: `kmod-airoha-xpon`, `kmod-airoha-en7572` (ships `A60993.elf.pm/.dm` under `/lib/firmware/airoha/en7572/`), `kmod-airoha-pon-frontend`.
- `openwrt-pon-userspace`: `airoha-ponctl` (`/etc/config/pon`, `/etc/init.d/pon`), `airoha-pond` (OMCI/OAM), `airoha-pon-debug`, `luci-app-pon` (Network → PON), `luci-app-iptv` (Network → IPTV, bridge profile).

The Rust packages build with `--offline`. The 15 `airoha-pond` crates are vendored in `src/vendor`, with each crate checked against its `Cargo.lock` sha256. The Rust host toolchain itself builds from `dl/rustc-1.96.0-src.tar.xz`, using the cached 1.95.0 stage0 in `dl/rustc`.

The pbs05 EN7572 firmware is a different build from the stock `/etc/lddla/A60993.elf.*` (pm 14808 vs 15232 bytes). The pbs05 driver targets its own copy. `verify_images.py` pins both digests.

## Device tree

The PON nodes follow PonWrt's `an7581-gemtek-xg2010g.dts`:

- `xpon_mac` (`airoha,an7581-xpon-mac`, added to `an7581.dtsi`) with `optical-front-end = <&en7572>`, `data-path = <&gdm2>` and the factory `pon-serial` cell.
- `pon_pcs` is enabled.
- `gdm2` carries `airoha,pon-data-path`.
- The EN7572 sits at I2C0 0x50 with active-high GPIO38 `tx-disable-gpios` and the factory `calibration` cell.
- `pon0` is the default WAN.

## Mode support

| Mode | Upstream status | XG2010G hardware |
| --- | --- | --- |
| XG-PON | tested by pbs05 | validated on a live OLT (Wiro iStore 1.0) |
| GPON | Wiro port of the Sirherobrine23 GPON driver (`airoha-xpon-gpon*`) | not validated against a live OLT |
| 10G-EPON 10G/1G | tested by pbs05 | not validated against a live OLT |
| XGS-PON | untested | not validated |
| 10G-EPON 10G/10G | untested | not validated |
| EPON 1G/1G | not implemented | — |

On the XG2010G the PON MAC, the EN7572 optical front end and the line-mode
UI have been brought up on hardware, and XG-PON registration,
authentication and service provisioning have been validated on a live
OLT. Other line modes have not been tested on a live OLT; report
carrier-specific results.

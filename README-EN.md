<p align="center">
  <img src="docs/images/wiro-logo.png" width="260" alt="Wiro XG2010G">
</p>

<h1 align="center">XG2010G Flashing · OpenWrt / iStoreOS in one click, no disassembly, no TTL</h1>

<p align="center">
  <b>Gemtek XG2010G 10G PON ONT (optical network terminal) · Airoha AN7581 (EN7581) · 2×10G + 2.5G + 1G ports · XG-PON / GPON</b><br>
  No case opening, no cables, no commands to type, no Reset to press — the Wiro iStoreOS firmware is flashed in 15–20 minutes
</p>

<p align="center">
  <a href="https://wzyp.cn/shop/155QK568"><img src="docs/badges/buy-en.svg" alt="Buy an XG2010G flashing key"></a>
  <a href="../../releases/latest"><img src="docs/badges/download-en.svg" alt="Download the XG2010G AutoFlash tool"></a>
</p>

<p align="center">
  <a href="../../releases/latest"><img src="docs/badges/release-en.svg" alt="Latest release"></a>
  <a href="../../releases"><img src="docs/badges/downloads-en.svg" alt="Downloads"></a>
  <a href="#community"><img src="docs/badges/group-en.svg" alt="Member group"></a>
  <img src="docs/badges/pon-en.svg" alt="PON: XG-PON, GPON, 10G-EPON">
  <img src="docs/badges/soc-en.svg" alt="SoC: Airoha AN7581">
  <img src="docs/badges/ports-en.svg" alt="Ports: 2×10G + 2.5G + 1G">
  <img src="docs/badges/kernel-en.svg" alt="kernel: Linux 6.18, PPE hardware offload">
  <img src="docs/badges/10g-en.svg" alt="10G measured at 9.0 Gbps">
  <img src="docs/badges/istoreos-en.svg" alt="iStoreOS">
  <a href="ATTRIBUTION.md"><img src="docs/badges/license-en.svg" alt="License"></a>
</p>

<p align="center">
  <a href="#one-click-flashing">One-click flashing</a> ·
  <a href="#three-steps">Three steps</a> ·
  <a href="#firmware-highlights">Highlights</a> ·
  <a href="#measured-results">Measured results</a> ·
  <a href="#faq">FAQ</a> ·
  <a href="../../releases/latest">Download</a> ·
  <a href="https://orangeyoo.github.io/en/xg2010g/">Website</a> ·
  <a href="https://orangeyoo.github.io/en/compare/">Compare Models</a> ·
  <a href="README.md">简体中文</a>
</p>

---

> **30-Second Summary (Gemtek XG2010G 10G PON ONT & Router)**: Powered by quad-core ARM64 **Airoha AN7581 (EN7581)** with **PON optical WAN (XG-PON / GPON / 10G-EPON) + 2× 10GbE (RTL8261N) + 1× 2.5GbE + 1× 1GbE**, the XG2010G replaces both your ISP fiber box/hot SFP+ ONT stick and your wired 10GbE router. **Wiro AutoFlash** installs **mainline OpenWrt (Linux 6.18) + iStoreOS** in 15–20 minutes over Ethernet — **no disassembly, no UART/TTL, zero Reset button presses**, with an automatic 512 MB full-flash backup. Delivers **9.0 Gbps NAT throughput at 0% CPU load** via PPE hardware offload and live-OLT validated XG-PON authentication.

## One-click flashing

<p align="center"><img src="docs/images/autoflash-main.png" width="760" alt="XG2010G one-click flashing tool Wiro AutoFlash (Gemtek XG2010G ONT, 12 automatic steps)"></p>

The XG2010G ships with carrier-customized ONT firmware. Flashing OpenWrt the traditional way means opening the case, attaching a TTL serial adapter, backing up partitions by hand and editing the bootloader — many steps, and one mistake can brick the device.

**Wiro AutoFlash** automates all of it:

| | Traditional TTL flashing | **Wiro one-click flashing** |
|---|---|---|
| Disassembly | Open the case, find the serial port | **Not needed** |
| Equipment | USB-TTL adapter, dupont wires, TFTP software | **One network cable** |
| Procedure | Change IPs, type a dozen commands | **No Reset to press** — click "Start" and wait |
| Time | 1–2 hours | **15–20 minutes** |
| Factory backup | Partition by partition, by hand | **Automatic 512 MB full-flash backup** as a rescue package |
| If it goes wrong | Open the case again, attach TTL | **Wiro Rescue** restores the stock system |
| Support | On your own | **Member group** Q&A + future firmware updates |

| Web recovery console: live progress while flashing | Read-back verified, reboots after 5 seconds |
|---|---|
| <img src="docs/images/uboot-recovery-flashing.png" width="400" alt="XG2010G Wiro U-Boot web recovery console writing firmware"> | <img src="docs/images/uboot-recovery-done.png" width="400" alt="Firmware updated, read-back check passed"> |

### Purchase and membership

- **[Buy a flashing key](https://wzyp.cn/shop/155QK568)**: one key is bound to one device and flashes it **twice**; failed attempts are not counted
- Join **member group 1061612207** after purchase: flashing help and early access to firmware updates
- Why sponsor-supported: porting the 10G hardware forwarding and PON drivers consumes substantial hardware and AI development token costs; sponsorships keep the project actively maintained long-term, and grant timely Q&A plus early-access firmware (2 versions ahead of the public repo) in the member group. Users who prefer not to sponsor can use the open-source firmware completely for free

## Three steps

1. **Download**: get `Wiro-AutoFlash-XG2010G-1.1.zip` from [Releases](../../releases/latest) (firmware and checksum file included) and extract everything
2. **Connect**: plug the cable into the device's **LAN4 port (1G)**, keep the PC online, run the tool as administrator, confirm the firmware is pre-selected, enter the key and the Admin Password from the label, click "Start"
3. **Wait**: **no Reset press at any point**; 12 steps run by themselves, then open `192.168.1.1` in a browser

If you download the firmware separately, keep `SHA256SUMS` **in the same folder** as the firmware — the flashing tool verifies the checksum.

Illustrated guide (Chinese): [XG2010G flashing and rescue guide (PDF)](docs/XG2010G-Flashing-Guide-ZH.pdf)

**Rescue package is saved automatically**: when flashing a stock device, the stock bootloader, device identity and stock system are backed up to the `Backups\` folder (`restore-fullflash.bin`, 512 MB, plus `SHA256.txt`). The identity data is unique to each unit — copy both files to a USB drive or cloud storage.

## Firmware highlights

Wiro iStore moves the XG2010G from the carrier-customized stock ONT firmware to **mainline OpenWrt (Linux 6.18) + iStoreOS**:

| | |
|---|---|
| **10G hardware forwarding** | PPE flow offload on by default: **9.0 Gbps** measured with the router CPU at **0%** |
| **Full-speed 2.5G** | 2.5G port does **2.04 Gbps** single stream — line rate |
| **10G port stays up** | Fixed the RTL8261N 10G port locking up after unplug or speed change: no reset on same-speed relink, clean renegotiation on speed change |
| **ONT functions** | XG-PON / GPON / 10G-EPON line modes, SN and Registration-ID authentication, live optical power and line status; XG-PON validated on a live OLT |
| **Every port, any role** | Each of the 4 ports can be LAN, fibre bridge, WAN (PPPoE / DHCP / static), IPTV or link aggregation |
| **Multi-WAN** | Load balancing and failover (mwan3), multi-dial on one line (macvlan), link aggregation (bonding) — configured on one page |
| **Web recovery console** | Broken config? Hold Reset, open `192.168.255.1`: reflash, update U-Boot or export a partition backup — no case opening |
| **iStoreOS** | iStore app store, QuickStart wizard, Argon theme, English and Chinese UI |
| **Built-in apps** | OpenClash, PassWall, Nikki (mihomo), Docker, AdGuardHome, DDNS (Cloudflare / DNSPod), ttyd, DiskMan |

## Measured results

Measured 2026-11-22 on Wiro iStore 1.0 (1.1 ships exactly the same packages; only the device-name identifiers and texts changed) with iperf3 3.22; PC with an HPE dual-port 10G NIC and a Realtek 2.5G NIC. Traffic is NAT-forwarded by the router through the PPE flow table.

| Item | Result |
|---|---|
| 10G port download | **8.9–9.0 Gbps** (16 streams) |
| 10G port upload | **7.4–9.3 Gbps** (16 streams) |
| 2.5G port | **2.04 Gbps** single stream · **2.03 Gbps** with 4 streams (line rate) |
| 10G + 2.5G together | 10G port **7.55 Gbps** + 2.5G port **1.28 Gbps** |
| Sustained | 6 × 100 s alternating 10G upload/download runs (about 600 GB) with no slowdown and no link drop |
| 10G unplug / speed change | same-speed relink 6/6, 1G ↔ 10G switch 6/6, all recovered automatically |
| PON line | XG-PON registration, authentication and service provisioning validated on a live OLT |
| CPU usage | **0%** on all 4 cores during every test above |

Note: these are forwarding measurements between the router's own ports; PON throughput depends on the carrier plan and the optical line. GPON and EPON line modes have driver support but have not been tested on a live OLT yet — real-world reports are welcome. The multi-WAN, multi-dial and bonding configuration pages are built in; multi-line measurements are still to come.


## Lost Stock Backup / Random MAC on Reboot (Factory Repair)

If your XG2010G has an empty `factory` UBI volume (for example after rebuilding UBI without a stock `restore-fullflash.bin` backup) and gets a random MAC address on every reboot, you can regenerate your device-specific 2 MiB `factory.bin` online using the bottom label (`MAC`, `Serial no.`, `FSAN ID`, `CLEI`) and your Wiro flashing key (does not consume flash quota):

- **Online Factory Repair Tool**: https://loopedu.com/2010/factory
- **Step-by-step Guide (ZH)**: [FACTORY-REPAIR-ZH.md](FACTORY-REPAIR-ZH.md)
- Upload the generated 2 MiB `factory-*.bin` in U-Boot Web Recovery (`http://192.168.255.1` -> **Device Maintenance -> Board Data (Factory)**; do **not** click Rebuild UBI) and reboot.

## FAQ

**Q: Can the XG2010G run OpenWrt? Do I need to open the case and use TTL?**
A: Yes, it can. Wiro one-click flashing needs neither disassembly nor TTL — one network cable is enough.

**Q: Do I have to press Reset when flashing?**
A: No. One-click flashing never asks for a Reset press or a beep — click "Start" and wait.

**Q: What if it goes wrong?**
A: If only the configuration is broken, hold Reset to enter the web recovery console (`192.168.255.1`) and reflash. To go back to stock completely, write the rescue package back with Wiro Rescue. A failed flashing attempt does not use up the key — just flash again.

<p align="center"><img src="docs/images/rescue-main.png" width="640" alt="XG2010G Wiro Rescue tool (restore stock firmware)"></p>

**Q: Can I go back to the stock firmware?**
A: Yes. Flashing a stock device creates a 512 MB rescue package containing the stock bootloader, device identity and stock system; Wiro Rescue writes it back in full.

**Q: How do I log in after flashing?**
A: Open `http://192.168.1.1`, user `root`, initial password `password`. The fibre port is the default WAN; all 4 Ethernet ports are LAN by default.

**Q: Does it still work as an ONT? How do I set up PON?**
A: Yes. The firmware ships the full PON driver stack and settings UI, and XG-PON has been validated on a live OLT. Under **Network → PON → Configuration** pick the line mode (XG-PON / GPON / 10G-EPON) and enter the SN and Registration-ID from your carrier; switch to **Internet access** to choose PPPoE or DHCP. You can also turn a port into a fibre bridge under **Ports and broadband** and let a downstream router dial.

**Q: Can a 10G port be the WAN port?**
A: Yes. Under **Network → Ports and broadband** set any port as WAN with PPPoE, DHCP or a static address; combine ports into a bond or multi-WAN as well.

**Q: How do I upgrade later?**
A: Upload the new `*-sysupgrade.itb` under **System → Backup / Flash Firmware**, or use the web recovery console if the UI is unreachable. Neither needs a key.

**Q: How does a device on 1.0 move to 1.1?**
A: 1.1 renames the internal board identifier to the correct model, so the 1.0 web upgrade and the 1.0 recovery console
both refuse a 1.1 image; that protection is expected. Hold Reset to enter the web recovery console (`192.168.255.1`),
flash the 1.1 `bl31-u-boot.fip` on the **Update U-Boot** tab first, then flash the 1.1 firmware on the firmware tab.
The configuration is reset, so set up the internet connection and PON again. Stock devices flashed with the one-click tool are not affected.

**Q: Is the firmware open source?**
A: The firmware and Wiro U-Boot are 100% free GPL open source in this repository; the one-click flashing and rescue tools are sponsor-supported companion tools (binaries in Releases) to sustain ongoing development and AI token costs, with priority Q&A and early-access firmware 2 versions ahead in the member group.

**Q: Can one key be used on another device?**
A: No. One key is bound to one device and flashes twice. Multiple devices need separate keys.

**Q: Why choose Gemtek XG2010G over an SFP+ 10G PON ONT stick?**
A: SFP+ PON sticks run extremely hot (70–85 °C) and often suffer from thermal throttling or switch cages refusing to link. As a dedicated AN7581 gateway, the XG2010G runs cool, provides live-OLT validated XG-PON optical diagnostics in LuCI, and gives you **2× 10GbE + 2.5GbE + 1GbE ports** with **9.0 Gbps hardware-offloaded NAT at 0% CPU** in one box.

**Q: Which 10GbE Wi-Fi 7 access point pairs best with XG2010G?**
A: Pair XG2010G as your fiber gateway with our sister Wi-Fi 7 routers: **[Spectrum SBE1V1K / Askey RTQ7300T](https://github.com/orangeyoo/SBE1V1K-RTQ7300T-IPQ9574-OpenWrt-iStoreOS-WiFi7)** (Qualcomm IPQ9574 + 3× QCN9224, one-click no-TTL flash) or **[Gemtek XR1710G](https://github.com/orangeyoo/XR1710G-OpenWrt-iStoreOS-Community)** (AN7581 + MT7996 dual-10GbE). See the **[3-Model Comparison Guide](https://orangeyoo.github.io/en/compare/)**.

## Download

| File | Purpose |
|---|---|
| `Wiro-AutoFlash-XG2010G-*.zip` | **One-click flashing tool** (firmware and checksum file included; needs a key) |
| `wiro-istore-1.1-*-squashfs-sysupgrade.itb` | **System firmware** (already inside the AutoFlash package; used for upgrades from the UI or the recovery console on devices already on Wiro) |
| `SHA256SUMS` | Checksums (when downloading the firmware separately, **keep it in the same folder as the firmware**; the flashing tool verifies them) |
| `Wiro-Rescue-XG2010G-*.zip` | Rescue tool (restore stock firmware) |
| `bl31-u-boot.fip` | Wiro U-Boot (built into the one-click flasher; used to update U-Boot from the recovery console) |
| `XG2010G-Flashing-Guide-ZH.pdf` | Illustrated flashing and rescue guide |

→ **[Download from Releases](../../releases/latest)** · **[Buy a flashing key](https://wzyp.cn/shop/155QK568)**

## Wiro 10GbE Router & ONT Firmware Lineup

| Model | Platform & Form Factor | Key Highlights | Links |
|---|---|---|---|
| **Gemtek XG2010G 10G PON ONT** | Airoha AN7581 · Fiber XG-PON/GPON ONT + 10G Router | **Zero-Reset no-TTL flash** · Live-OLT XG-PON · **9.0 Gbps at 0% CPU** | This Repo · [Overview](https://orangeyoo.github.io/en/xg2010g/) |
| **Spectrum SBE1V1K (Askey RTQ7300T)** | Qualcomm IPQ9574 + 3× QCN9224 · Tri-Band Wi-Fi 7 | **No-TTL one-click flash** · 6GHz 320 MHz mesh · **7.72 Gbps** 10GbE | [GitHub Repo](https://github.com/orangeyoo/SBE1V1K-RTQ7300T-IPQ9574-OpenWrt-iStoreOS-WiFi7) · [Overview](https://orangeyoo.github.io/en/sbe1v1k/) |
| **Gemtek XR1710G** | Airoha AN7581 + MT7996 · Dual-10GbE Tri-Band Wi-Fi 7 | Dual 10GbE + 6GHz 802.11s mesh · Up to **9.835 Gbps** PPE offload | [GitHub Repo](https://github.com/orangeyoo/XR1710G-OpenWrt-iStoreOS-Community) · [Overview](https://orangeyoo.github.io/en/xr1710g/) |

→ Compare specs and topologies in the **[Wiro 10G Wi-Fi 7 & ONT Buying Guide](https://orangeyoo.github.io/en/compare/)**.

## Open source and credits

The firmware and Wiro U-Boot are released under the GPL for free: firmware sources on the [`source-1.0`](../../tree/source-1.0) branch, U-Boot sources on the [`uboot-1.0`](../../tree/uboot-1.0) branch; experienced users can flash for free following the [flashing guide](FLASHING-GUIDE-EN.md). The one-click flashing and rescue tools are sponsor-supported companion tools (funding ongoing updates & AI token costs, with group Q&A and early-access builds 2 versions ahead). See [ATTRIBUTION.md](ATTRIBUTION.md) for licenses.

Firmware and U-Boot are ported and maintained by **Orangeyoo**. Thanks to [pbs05](https://github.com/pbs05), [Sirherobrine23](https://github.com/Sirherobrine23), [YYH2913](https://github.com/YYH2913), the authors of all upstream projects (OpenWrt, Linux, U-Boot, iStoreOS and others), and the AI assistants GPT, Claude and GLM.

## Community

Author **Orangeyoo** · QQ **50848** · member group **1061612207** (join after [buying a flashing key](https://wzyp.cn/shop/155QK568))

This is an unofficial community firmware, not affiliated with Gemtek, Airoha, any carrier, OpenWrt or iStoreOS. Flashing is at your own risk.

<sub>XG2010G firmware · XG2010G OpenWrt · XG2010G iStoreOS · Gemtek XG2010G firmware · Airoha AN7581 OpenWrt · EN7581 iStoreOS · 10G PON ONT OpenWrt · XG-PON ONT firmware · GPON ONT OpenWrt · optical modem OpenWrt · no-TTL flashing · one-click flashing · unbrick</sub>

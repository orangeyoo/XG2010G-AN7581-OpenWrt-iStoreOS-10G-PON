# XG2010G flashing guide

中文说明：[FLASHING-GUIDE.md](FLASHING-GUIDE.md)

This guide explains how to flash the Wiro iStore firmware onto the **Gemtek XG2010G**. Both the firmware and Wiro U-Boot are free to download from [Releases](../../releases/latest). Pick the path that matches your situation:

| Your situation | Path | You need |
|---|---|---|
| Already running Wiro 1.1 or later | [A. Upgrade from the web UI](#a-upgrade-from-the-web-ui) | a browser |
| Still on Wiro 1.0 | [E. From 1.0 to 1.1](#e-from-10-to-11) | a browser |
| Wiro U-Boot already installed (any device flashed with the one-click tool) | [B. Web recovery console](#b-web-recovery-console) | a browser |
| Web UI unreachable, broken configuration | [B. Web recovery console](#b-web-recovery-console) | a browser |
| Stock device, first flash, no case opening | [C. One-click flashing (paid)](#c-stock-device-one-click-flashing-paid) | a flashing key |
| Back to the stock system | [D. Restore stock](#d-restore-stock) | the rescue package |

> ⚠️ Gemtek XG2010G only. Flashing is at your own risk. Do not cut power or unplug the cable while data is being written.

## Files

| File | Purpose |
|---|---|
| `wiro-istore-1.1-*-squashfs-sysupgrade.itb` | System firmware (paths A, B, C and E; already inside the AutoFlash package) |
| `SHA256SUMS` | Checksums; when downloading the firmware separately keep it in the same folder — the one-click tool verifies it |
| `bl31-u-boot.fip` | Wiro U-Boot (built into the one-click flasher; only needed to update U-Boot from the recovery console) |
| `Wiro-AutoFlash-XG2010G-*.zip` | One-click flashing tool (path C, needs a key; firmware and checksum file included) |
| `Wiro-Rescue-XG2010G-*.zip` | Rescue tool (path D) |

## A. Upgrade from the web UI

On a device already running Wiro 1.1 or later (devices still on 1.0 take [path E](#e-from-10-to-11)), upload `*-squashfs-sysupgrade.itb` under **System → Backup / Flash Firmware** in the web UI and wait for the reboot. No key and no Reset press needed.

## B. Web recovery console

For devices with Wiro U-Boot installed (including those flashed with the one-click tool) when the web UI is unreachable or you want to reflash:

1. Connect the PC to any LAN port (**LAN4, the 1G port**, is a safe choice) and set the PC adapter to a static IPv4 address `192.168.255.2`, netmask `255.255.255.0` (gateway and DNS can stay empty).
2. Power the device off, **hold Reset**, power it on, and release Reset once the status LED starts blinking fast (about once per second).
3. Open `http://192.168.255.1`, select `*-squashfs-sysupgrade.itb` on the **Update firmware** page and click the upload button.
4. The page shows upload → verify → write → read-back verify, then the device reboots automatically after 5 seconds.
5. After the reboot set the PC adapter back to DHCP and open `http://192.168.1.1`.

The same console has two more tabs:

- **Update U-Boot**: upload `bl31-u-boot.fip` to upgrade the bootloader, with the same four verified stages.
- **Backup**: export a partition or volume (such as `factory`) as a `.bin` file. Read-only; nothing on the device is changed.

Security note: the recovery console only runs in recovery mode and has no password. Keep the PC directly connected and do not attach a device in recovery mode to an untrusted network.

## C. Stock device: one-click flashing (paid)

For a stock device, **Wiro AutoFlash** is currently the only supported way to flash Wiro firmware, and no Reset press is needed at any point:

1. Download `Wiro-AutoFlash-XG2010G-*.zip` from [Releases](../../releases/latest) and extract everything (firmware and `SHA256SUMS` are included).
2. Plug the cable into the device's **LAN4 port (1G)** and keep the PC online.
3. Right-click `WiroXG2010G-AutoFlash.exe` → Run as administrator, pick the firmware, enter your **flashing key** and the **Admin Password** printed on the label, then click Start.
4. Wait: the tool first backs up the stock data in full (about 4 minutes, producing a 512 MB rescue package), then installs Wiro U-Boot and writes the firmware — 15–20 minutes in total. Open `http://192.168.1.1` afterwards, user `root`, initial password `password`.

**Keep the rescue package**: the stock data is saved to `Backups\<date>-stock\` next to the tool (`restore-fullflash.bin` + `SHA256.txt`). The identity data is unique to each unit — copy both files to a USB drive or cloud storage.

Flashing keys are sold [here](https://wzyp.cn/shop/155QK568). Illustrated guide (Chinese): [XG2010G flashing and rescue guide (PDF)](docs/XG2010G-Flashing-Guide-ZH.pdf).

## D. Restore stock

To return the device completely to its stock system, use **Wiro Rescue** with the rescue package saved above:

1. Right-click `WiroXG2010G-Rescue.exe` → Run as administrator, and connect the cable to the device's **LAN4 port**.
2. Click Connect, then power the device off → hold Reset → power on → release Reset when the LED blinks fast, and wait for "device connected".
3. Select this device's own `restore-fullflash.bin` (`SHA256.txt` must be in the same folder) and click Start. The tool verifies the device identity first, then writes and reads back segment by segment — about 10 minutes.
4. When the write finishes, power-cycle the device (**without pressing Reset**) and click Confirm stock system.

Once restored, the device runs the stock bootloader: **do not hold Reset while powering it on**. If you did, release Reset and power-cycle the device.

## E. From 1.0 to 1.1

1.1 renames the internal board identifier to the correct model. The 1.0 firmware accepts only images with the old identifier in the web upgrade, and so does the 1.0 recovery console, so paths A and B cannot take a 1.1 image; that protection is expected.

Enter the web recovery console as in the first three steps of path B (`http://192.168.255.1`), then:

1. On the **Update U-Boot** tab, upload the 1.1 `bl31-u-boot.fip` and wait for the write and the automatic reboot. That tab checks no identifier, so it works on the 1.0 U-Boot as well.
2. Hold Reset again to enter the recovery console and upload the 1.1 `*-squashfs-sysupgrade.itb` on the firmware tab.
3. The configuration is reset: set up the internet connection and PON again.

With the 1.1 U-Boot installed, 1.0 firmware can no longer be flashed; to go back to 1.0, restore the stock system with Wiro Rescue first and then use the 1.0 one-click tool.

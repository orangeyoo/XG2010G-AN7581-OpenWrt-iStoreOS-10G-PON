# Wiro XG2010G sysupgrade policy -- self-authored, fail-closed.
# Authored-by: Orangeyoo@50848
#
# Scope: board wiro,xg2010g running the Wiro open-UBI layout
#   mtd0 bl2 (0x0,128KiB, read-only)  mtd1 ubi (0x20000, rest of flash)
#   UBI volumes: fip, ubootenv, ubootenv2, factory (identity), fit (firmware)
#
# Before anything is written, every gate below must pass:
#   1. running flash layout is exactly bl2+ubi and UBI is attached;
#   2. the fip boot chain and the factory identity volume exist, the
#      factory volume is 2 MiB and its LAN MAC field at 0x86 is a valid
#      colon-separated ASCII MAC (upgrade must never run on a unit whose
#      identity data is unreadable, and must never touch that data);
#   3. the new image is a FIT whose hashes verify (upstream fit_check_image)
#      and whose trailing metadata names exactly ["wiro,xg2010g"] with
#      compat_version 1.0;
#   4. the embedded device tree carries the wiro,xg2010g board string;
#   5. UBI has enough free eraseblocks for the image plus headroom.
# Writing uses the upstream nand_do_flash_file (rewrites only the fit volume
# and recreates rootfs_data). The fit volume is then read back and compared
# with the image digest before the configuration is committed; on mismatch
# the fit volume is emptied so U-Boot boots straight into Web Recovery.
#
# bl2, fip, factory and the ubootenv volumes are never written here.
# Lab board names and any foreign board name stay rejected.

RAMFS_COPY_BIN='fitblk fit_check_sign fwtool jsonfilter strings sha256sum head'

REQUIRE_IMAGE_METADATA=1

WIRO_BOARD="wiro,xg2010g"
WIRO_ORIGIN="T3JhbmdleW9vQDUwODQ4"
WIRO_FACTORY_MAC_OFFSET=$((0x86))
WIRO_FACTORY_MAC_LEN=17
WIRO_SPACE_HEADROOM_LEB=8
WIRO_UBI_SYSFS=/sys/class/ubi
WIRO_DEV=/dev

# Every size and count must be a plain non-negative integer; an empty value
# from a missing tool must stop the upgrade rather than count as zero.
wiro_int() {
	case "$1" in
		''|*[!0-9]*) return 1 ;;
	esac
}

wiro_bytes() {
	local n
	n="$(wc -c < "$1" 2>/dev/null)"
	n="${n## }"
	wiro_int "$n" && [ "$n" -gt 0 ] && echo "$n"
}

wiro_fail() {
	echo "Wiro sysupgrade refused: $1" >&2
	echo "Wiro 拒绝升级：$1" >&2
	return 1
}

# --- gate 1: exact flash layout and UBI attach -----------------------------
wiro_flash_layout_ok() {
	local mtd name count=0 bl2="" ubi=""

	for mtd in /sys/class/mtd/mtd[0-9]*; do
		[ -r "$mtd/name" ] || continue
		count=$((count + 1))
		name="$(cat "$mtd/name")"
		case "$name" in
			bl2) bl2="$mtd" ;;
			ubi) ubi="$mtd" ;;
		esac
	done
	[ "$count" = 2 ] && [ -n "$bl2" ] && [ -n "$ubi" ] ||
		{ wiro_fail "flash is not the Wiro layout (expected exactly bl2+ubi)"; return 1; }
	[ "$(cat "$bl2/offset")" = "0" ] &&
	[ "$(cat "$bl2/size")" = "131072" ] &&
	[ "$(cat "$ubi/offset")" = "131072" ] ||
		{ wiro_fail "bl2/ubi partition boundaries are wrong"; return 1; }

	wiro_ubi_dev=""
	local dev
	for dev in /sys/class/ubi/ubi[0-9]*; do
		[ -r "$dev/mtd_num" ] || continue
		[ "$(cat "$dev/mtd_num")" = "${ubi##*/mtd}" ] && wiro_ubi_dev="$dev"
	done
	[ -n "$wiro_ubi_dev" ] ||
		{ wiro_fail "ubi partition has no attached UBI device"; return 1; }

	# Remember the fit volume now; it is both the boot source that must
	# exist and the write target verified after the upgrade.
	local vol
	wiro_fit_vol=""
	for vol in "$wiro_ubi_dev"_*; do
		[ -r "$vol/name" ] || continue
		case "$(cat "$vol/name")" in
			fit) wiro_fit_vol="$vol" ;;
		esac
	done
	[ -n "$wiro_fit_vol" ] ||
		{ wiro_fail "UBI has no fit volume (no firmware slot to upgrade)"; return 1; }
}

# --- gate 2: boot chain present + unit identity intact ----------------------
wiro_boot_chain_ok() {
	local name vol bytes=0

	for name in fip factory; do
		vol="$(nand_find_volume "$(nand_find_ubi ubi)" "$name")"
		[ -n "$vol" ] || { wiro_fail "UBI volume '$name' is missing"; return 1; }
		bytes="$(cat "/sys/class/ubi/$vol/data_bytes" 2>/dev/null)" || bytes=0
		case "$bytes" in ''|*[!0-9]*) bytes=0 ;; esac
		[ "$bytes" -gt 0 ] ||
			{ wiro_fail "UBI volume '$name' is empty (boot chain / identity not intact)"; return 1; }
	done

	# Identity volume must hold the full 2 MiB factory image; refuse to
	# upgrade a unit whose identity area does not match the known layout.
	[ "$bytes" = "2097152" ] ||
		{ wiro_fail "factory volume does not hold the full 2 MiB identity image"; return 1; }

	local mac
	mac="$(dd if="/dev/$vol" bs=1 skip=$WIRO_FACTORY_MAC_OFFSET count=$WIRO_FACTORY_MAC_LEN 2>/dev/null)"
	case "$mac" in
		[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]) ;;
		*) wiro_fail "factory LAN MAC field is not a valid ASCII MAC"; return 1 ;;
	esac
}

# --- gate 3: image type, hashes and metadata --------------------------------
wiro_image_ok() {
	fit_check_image "$1" ||
		{ wiro_fail "image is not a hash-verified FIT"; return 1; }

	local meta="/tmp/wiro-image.meta" devices compat
	fwtool -q -i "$meta" "$1" 2>/dev/null ||
		{ wiro_fail "image carries no metadata"; return 1; }
	devices="$(jsonfilter -i "$meta" -e '@.supported_devices[0]' 2>/dev/null)"
	[ "$devices" = "$WIRO_BOARD" ] ||
		{ wiro_fail "image metadata does not target exactly $WIRO_BOARD"; return 1; }
	compat="$(jsonfilter -i "$meta" -e '@.compat_version' 2>/dev/null)"
	[ "$compat" = "1.0" ] ||
		{ wiro_fail "image compat version is not 1.0"; return 1; }

	# Defense in depth: the board string must be present in the embedded
	# device tree (authoritative checks also run in U-Boot and at build
	# time; here strings(1) is only a presence scan).
	strings "$1" | grep -qF "$WIRO_BOARD" ||
		{ wiro_fail "wiro board string absent from image device tree"; return 1; }
}

# --- gate 5: free space ------------------------------------------------------
# The upgrade deletes the old fit and rootfs_data volumes before creating the
# new fit volume, so their reserved eraseblocks count as available. A live
# unit normally has only a handful of free PEBs because rootfs_data takes
# everything that is left.
wiro_vol_reserved() {
	local vol
	vol="$(nand_find_volume "$(nand_find_ubi ubi)" "$1")"
	[ -n "$vol" ] && cat "$WIRO_UBI_SYSFS/$vol/reserved_ebs" 2>/dev/null || echo 0
}

wiro_space_ok() {
	local image_bytes leb avail reclaim need

	local fit_ebs data_ebs
	image_bytes="$(wiro_bytes "$1")" ||
		{ wiro_fail "cannot determine the image size"; return 1; }
	leb="$(cat "$wiro_ubi_dev/eraseblock_size" 2>/dev/null)"
	avail="$(cat "$wiro_ubi_dev/avail_eraseblocks" 2>/dev/null)"
	fit_ebs="$(wiro_vol_reserved fit)"
	data_ebs="$(wiro_vol_reserved rootfs_data)"
	wiro_int "$leb" && [ "$leb" -gt 0 ] && wiro_int "$avail" &&
	wiro_int "$fit_ebs" && wiro_int "$data_ebs" ||
		{ wiro_fail "cannot read UBI space accounting"; return 1; }
	reclaim=$((fit_ebs + data_ebs))
	need=$(( (image_bytes + leb - 1) / leb + WIRO_SPACE_HEADROOM_LEB ))
	[ $((avail + reclaim)) -ge "$need" ] ||
		{ wiro_fail "not enough UBI space (need $need LEBs, free $avail + reclaimable $reclaim)"; return 1; }
}

# --- post-write verification -------------------------------------------------
wiro_digest() {
	local d
	d="$(sha256sum "$1" 2>/dev/null | cut -d' ' -f1)"
	case "$d" in
		*[!0-9a-f]*|'') return 1 ;;
	esac
	[ "${#d}" = 64 ] || return 1
	echo "$d"
}

wiro_verify_written() {
	local want_bytes="$1" want_digest="$2" vol bytes digest

	vol="$(nand_find_volume "$(nand_find_ubi ubi)" fit)"
	[ -n "$vol" ] || {
		wiro_fail "fit volume missing after writing"
		return 1
	}
	bytes="$(cat "$WIRO_UBI_SYSFS/$vol/data_bytes" 2>/dev/null)" || bytes=0
	digest="$(head -c "$want_bytes" "$WIRO_DEV/$vol" 2>/dev/null | sha256sum 2>/dev/null | cut -d' ' -f1)"
	wiro_int "$bytes" && [ "$bytes" -ge "$want_bytes" ] &&
		[ -n "$digest" ] && [ "$digest" = "$want_digest" ] && return 0

	echo "Wiro CRITICAL: fit volume readback mismatch (expect $want_digest, got $digest)" >&2
	echo "Wiro 严重错误：fit 卷写后读回校验失败" >&2
	# Leave an empty fit volume rather than a corrupt one: U-Boot then finds
	# no bootable FIT and enters Web Recovery on the next boot instead of
	# trying to boot damaged data. bl2/fip/factory are untouched either way.
	ubiupdatevol "/dev/$vol" -t >/dev/null 2>&1
	sync
	return 1
}

# --- write path ----------------------------------------------------------------
# Upstream fit_do_upgrade -> nand_do_upgrade reboots straight after writing, so
# nothing could verify the result. Use the same upstream writer, but verify the
# fit volume before committing the configuration and rebooting.
wiro_do_upgrade() {
	export_fitblk_bootdev
	[ "$CI_METHOD" = ubi ] && [ "$CI_UBIPART" = ubi ] && [ "$CI_KERNPART" = fit ] || {
		wiro_fail "running device tree does not point the root disk at ubi:fit"
		return 1
	}
	# Everything the readback needs is computed before the first write: if
	# the ramdisk lacks a tool, refuse while the old firmware is still intact.
	local want_bytes want_digest
	want_bytes="$(wiro_bytes "$1")" && want_digest="$(wiro_digest "$1")" || {
		wiro_fail "cannot size or hash the image in the upgrade ramdisk; nothing was written"
		return 1
	}

	[ -e /dev/fit0 ] && fitblk /dev/fit0
	[ -e /dev/fitrw ] && fitblk /dev/fitrw

	sync
	if nand_do_flash_file "$1" && wiro_verify_written "$want_bytes" "$want_digest"; then
		echo "Wiro: fit volume written and verified"
		nand_do_upgrade_success
	fi
	echo "Wiro: upgrade did not verify; rebooting into U-Boot Web Recovery" >&2
	nand_do_upgrade_failed
}

xg2010g_upgrade_blocked() {
	echo "XG2010G upgrade blocked: stock container/boot-slot/recovery path unverified. RAM recovery is not flash authorization." >&2
	return 1
}

platform_check_image() {
	local board=$(board_name)

	[ "$#" -gt 1 ] && return 1

	case "$board" in
	$WIRO_BOARD)
		wiro_flash_layout_ok && wiro_boot_chain_ok && wiro_image_ok "$1"
		return $?
		;;
	gemtek,xg2010g-openubi-lab|\
	gemtek,xg2010g-ram-lab|\
	gemtek,xg2010g-ubi|\
	gemtek,xg2010g)
		xg2010g_upgrade_blocked
		return 1
		;;
	esac

	return 0
}

platform_do_upgrade() {
	local board=$(board_name)

	case "$board" in
	$WIRO_BOARD)
		wiro_flash_layout_ok &&
		wiro_boot_chain_ok &&
		wiro_image_ok "$1" &&
		wiro_space_ok "$1" &&
		wiro_do_upgrade "$1"
		;;
	gemtek,xg2010g-openubi-lab|\
	gemtek,xg2010g-ram-lab|\
	gemtek,xg2010g-ubi|\
	gemtek,xg2010g)
		xg2010g_upgrade_blocked
		return 1
		;;
	*)
		default_do_upgrade "$1"
		;;
	esac
}

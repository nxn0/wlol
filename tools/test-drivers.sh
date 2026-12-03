#!/usr/bin/env bash
#
# Compare Wi-Fi throughput on the BCM4313 across drivers:
#   wl                  Broadcom proprietary (current driver)
#   brcmsmac-stock      in-kernel brcmsmac
#   brcmsmac-patched    brcmsmac with the BCM4313 calibration fixes
#                       (~/Projects/brcmsmac-work)
#   b43-patched         b43 with LCN-PHY calibration (~/Projects/b43-work).
#                       Needs b43 LCN firmware in /lib/firmware/b43; skipped
#                       if it is missing. LCN support in b43 is marked BROKEN
#                       upstream, so this one may crash the driver.
#
# Switching drivers drops Wi-Fi, so this refuses to run unless Ethernet is up.
# It always switches back to wl when it finishes or is interrupted.
#
# Usage:  sudo ./test-drivers.sh [driver ...]
#         (no arguments = all of them, in the order above)

set -u

USER_HOME=/home/nandana
BRCMSMAC_PATCHED=$USER_HOME/Projects/brcmsmac-work/brcm80211/brcmsmac/brcmsmac.ko
B43_PATCHED=$USER_HOME/Projects/b43-work/b43/b43.ko
# Firmware extracted from wl.ko by b43-work/fw-extract/extract_lcn_fw.py.
# Loaded through the kernel's runtime firmware path, so nothing is
# installed into /lib/firmware.
B43_FW_DIR=$USER_HOME/Projects/b43-work/fw-extract/out
FW_PATH_PARAM=/sys/module/firmware_class/parameters/path
OLD_FW_PATH=$(cat "$FW_PATH_PARAM" 2>/dev/null)
ETH_IF=enp3s0
DL_URL="https://speed.cloudflare.com/__down?bytes=25000000"   # 25 MB
RUNS=3
KVER=$(uname -r)
SIGN_FILE=/lib/modules/$KVER/build/scripts/sign-file
MOK_KEY=/var/lib/dkms/mok.key
MOK_PUB=/var/lib/dkms/mok.pub

OUT_DIR=$USER_HOME/Projects/wifi-test
RESULTS=$OUT_DIR/results-$(date +%Y%m%d-%H%M%S).txt
WORK=$(mktemp -d)

log() { echo "[$(date +%H:%M:%S)] $*" | tee -a "$RESULTS"; }

die() { log "ERROR: $*"; exit 1; }

[ "$(id -u)" -eq 0 ] || { echo "Run with sudo."; exit 1; }

# --- Safety: Ethernet must be up before Wi-Fi drivers are touched -----------
if ! ip -br link show "$ETH_IF" 2>/dev/null | grep -q "LOWER_UP"; then
	echo "Ethernet ($ETH_IF) has no link. Plug in the cable first; switching"
	echo "Wi-Fi drivers will drop the Wi-Fi connection."
	exit 1
fi
if ! ip -4 -br addr show "$ETH_IF" | grep -q "[0-9]\+\.[0-9]\+\.[0-9]\+\.[0-9]\+"; then
	echo "Ethernet ($ETH_IF) has link but no IPv4 address yet. Wait and retry."
	exit 1
fi

touch "$RESULTS"
chown nandana: "$RESULTS" 2>/dev/null

unload_all() {
	for m in wl b43 brcmsmac bcma; do
		modprobe -r "$m" 2>/dev/null
		rmmod "$m" 2>/dev/null
	done
	sleep 2
}

restore_wl() {
	log "Restoring wl"
	unload_all
	[ -w "$FW_PATH_PARAM" ] && printf '%s' "$OLD_FW_PATH" > "$FW_PATH_PARAM"
	modprobe wl || log "WARNING: modprobe wl failed; run 'sudo modprobe wl' by hand"
	rm -rf "$WORK"
}
trap restore_wl EXIT INT TERM

# Sign a copy of an out-of-tree module with the DKMS MOK key (Secure Boot)
signed_copy() {
	local src=$1 dst=$WORK/$(basename "$1")
	cp "$src" "$dst"
	if [ -r "$MOK_KEY" ] && [ -r "$MOK_PUB" ] && [ -x "$SIGN_FILE" ]; then
		"$SIGN_FILE" sha512 "$MOK_KEY" "$MOK_PUB" "$dst" || log "WARNING: signing $src failed"
	fi
	echo "$dst"
}

wifi_if() {
	# First wireless interface the kernel knows about
	for d in /sys/class/net/*; do
		[ -d "$d/wireless" ] && { basename "$d"; return; }
	done
}

wait_for_wifi() {
	local i ifc
	for i in $(seq 1 90); do
		ifc=$(wifi_if)
		if [ -n "$ifc" ] && ip -4 -br addr show "$ifc" 2>/dev/null | grep -q "[0-9]\+\.[0-9]\+\.[0-9]\+\.[0-9]\+"; then
			echo "$ifc"
			return 0
		fi
		sleep 1
	done
	return 1
}

measure() {
	local name=$1 ifc gw i speed total=0 ok=0
	ifc=$(wait_for_wifi) || { log "$name: no Wi-Fi IPv4 address after 90 s"; dmesg | tail -n 30 >> "$RESULTS"; return; }
	log "$name: interface $ifc is up"

	grep "$ifc" /proc/net/wireless >> "$RESULTS" 2>/dev/null
	nmcli -f GENERAL.CONNECTION,IP4.ADDRESS device show "$ifc" >> "$RESULTS" 2>/dev/null
	iwctl station "$ifc" show 2>/dev/null | grep -iE "rssi|rate|frequency" >> "$RESULTS"

	gw=$(ip -4 route show dev "$ifc" default | awk '{print $3; exit}')
	if [ -n "$gw" ]; then
		ping -I "$ifc" -c 20 -i 0.2 -q "$gw" 2>&1 | tail -n 2 | tee -a "$RESULTS"
	fi

	for i in $(seq 1 "$RUNS"); do
		speed=$(curl --interface "$ifc" -s -o /dev/null --max-time 120 \
			-w '%{speed_download}' "$DL_URL")
		if [ -n "$speed" ] && [ "${speed%.*}" -gt 0 ] 2>/dev/null; then
			log "$name: run $i: $(awk -v s="$speed" 'BEGIN{printf "%.2f MB/s", s/1048576}')"
			total=$(awk -v t="$total" -v s="$speed" 'BEGIN{print t+s}')
			ok=$((ok + 1))
		else
			log "$name: run $i: failed"
		fi
	done
	if [ "$ok" -gt 0 ]; then
		log "$name: AVERAGE $(awk -v t="$total" -v n="$ok" 'BEGIN{printf "%.2f MB/s", t/n/1048576}') over $ok run(s)"
	fi
	dmesg | grep -iE "brcmsmac|b43|bcma|wl:|lcn" | tail -n 15 >> "$RESULTS"
}

run_driver() {
	local d=$1 ko
	log "===== $d ====="
	unload_all
	dmesg -C 2>/dev/null
	case $d in
	wl)
		modprobe wl || { log "wl: modprobe failed"; return; }
		;;
	brcmsmac-stock)
		modprobe bcma && modprobe brcmsmac || { log "$d: load failed"; return; }
		;;
	brcmsmac-patched)
		[ -f "$BRCMSMAC_PATCHED" ] || { log "$d: $BRCMSMAC_PATCHED missing"; return; }
		ko=$(signed_copy "$BRCMSMAC_PATCHED")
		modprobe bcma && modprobe brcmutil && modprobe mac80211 && insmod "$ko" \
			|| { log "$d: load failed"; dmesg | tail -n 20 >> "$RESULTS"; return; }
		;;
	b43-patched|b43-patched-nocal)
		for f in ucode24_lcn.fw lcn0initvals24.fw lcn0bsinitvals24.fw; do
			[ -f "$B43_FW_DIR/b43/$f" ] || { log "$d: $B43_FW_DIR/b43/$f missing, skipping"; return; }
		done
		[ -f "$B43_PATCHED" ] || { log "$d: $B43_PATCHED missing"; return; }
		printf '%s' "$B43_FW_DIR" > "$FW_PATH_PARAM" || { log "$d: cannot set firmware path"; return; }
		ko=$(signed_copy "$B43_PATCHED")
		for m in bcma ssb mac80211 cordic mmc_core; do modprobe "$m"; done
		local cal=1
		[ "$d" = b43-patched-nocal ] && cal=0
		insmod "$ko" allhwsupport=1 verbose=3 lcncal=$cal \
			|| { log "$d: load failed"; dmesg | tail -n 20 >> "$RESULTS"; return; }
		;;
	*)
		log "unknown driver $d"; return ;;
	esac
	measure "$d"
}

drivers=("$@")
[ ${#drivers[@]} -gt 0 ] || drivers=(wl b43-patched-nocal b43-patched brcmsmac-stock brcmsmac-patched)

log "Kernel $KVER, testing: ${drivers[*]}"
for d in "${drivers[@]}"; do
	run_driver "$d"
done
log "Done. Results in $RESULTS"

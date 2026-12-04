#!/bin/sh
# Starts Wi-Fi then the telmiRemote server (Telmi Sync over Wi-Fi). See WIFI_REMOTE.md.
# UNTESTED ON DEVICE: driver and binary locations follow the stock Miyoo Mini Plus firmware.
sysdir=/mnt/SDCARD/.tmp_update
saves=/mnt/SDCARD/Saves
logfile=wifi
. $sysdir/script/log.sh

# Wi-Fi network: Saves/wifi.conf (wpa_supplicant format) or the one saved by the stock firmware.
conf=""
for c in "$saves/wifi.conf" /appconfigs/wpa_supplicant.conf; do
    if [ -s "$c" ]; then
        conf="$c"
        break
    fi
done
if [ -z "$conf" ]; then
    log "wifi: no network configured"
    exit 0
fi

find_bin() {
    for p in "$(command -v "$1" 2>/dev/null)" "/customer/app/$1" "/config/$1" "$sysdir/bin/$1"; do
        if [ -n "$p" ] && [ -x "$p" ]; then
            echo "$p"
            return 0
        fi
    done
    return 1
}

if ! ifconfig wlan0 > /dev/null 2>&1; then
    # Power the Wi-Fi chip (Mini Plus), then load its driver if needed.
    [ -x /customer/app/axp_test ] && /customer/app/axp_test wifion > /dev/null 2>&1
    sleep 2
    if ! ifconfig wlan0 > /dev/null 2>&1; then
        for ko in /config/8188fu.ko /customer/app/8188fu.ko /mnt/SDCARD/8188fu.ko; do
            [ -f "$ko" ] && insmod "$ko" 2> /dev/null && break
        done
        sleep 2
    fi
fi

if ! ifconfig wlan0 up 2> /dev/null; then
    log "wifi: wlan0 not available"
    exit 1
fi

wpa=$(find_bin wpa_supplicant)
if [ -z "$wpa" ]; then
    log "wifi: wpa_supplicant not found"
    exit 1
fi
killall wpa_supplicant 2> /dev/null
$wpa -B -D nl80211 -i wlan0 -c "$conf"

dhcp_script=/etc/init.d/udhcpc.script
[ -f "$dhcp_script" ] || dhcp_script=/usr/share/udhcpc/default.script
udhcpc -i wlan0 -s "$dhcp_script" -b -t 10 > /dev/null 2>&1

killall telmiRemote 2> /dev/null
telmiRemote 8080 &
log "wifi: telmiRemote started"

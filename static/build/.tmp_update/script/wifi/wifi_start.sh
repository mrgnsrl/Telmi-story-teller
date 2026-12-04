#!/bin/sh
# Starts Wi-Fi then the telmiRemote server (Telmi Sync over Wi-Fi). See WIFI_REMOTE.md.
# Every step is written to Saves/.wifiStatus (always, even without debug mode):
# Telmi Sync shows it in the console settings when the SD card is plugged in.
sysdir=/mnt/SDCARD/.tmp_update
saves=/mnt/SDCARD/Saves
status_file=$saves/.wifiStatus
logfile=wifi
. $sysdir/script/log.sh
# wpa_supplicant needs libnl-tiny.so, shipped next to it
export LD_LIBRARY_PATH="$sysdir/wifi:/mnt/SDCARD/miyoo/lib:$LD_LIBRARY_PATH"

status() {
    echo "$*" >> "$status_file"
    log "wifi: $*"
}

echo "boot $(date '+%Y-%m-%d %H:%M:%S')" > "$status_file"

# Wi-Fi network: Saves/wifi.conf (written by Telmi Sync) or the one saved by the stock firmware.
conf=""
for c in "$saves/wifi.conf" /appconfigs/wpa_supplicant.conf; do
    if [ -s "$c" ]; then
        conf="$c"
        break
    fi
done
if [ -z "$conf" ]; then
    status "error: no Wi-Fi network configured"
    exit 0
fi
status "config: $conf"

find_bin() {
    for p in "$sysdir/wifi/$1" "$(command -v "$1" 2>/dev/null)" "/mnt/SDCARD/miyoo/app/$1" "/customer/app/$1" "/config/$1"; do
        if [ -n "$p" ] && [ -f "$p" ]; then
            chmod +x "$p" 2> /dev/null
            echo "$p"
            return 0
        fi
    done
    return 1
}

if ! ifconfig wlan0 > /dev/null 2>&1; then
    # Same sequence as Onion OS: load the Wi-Fi driver (not in the firmware: shipped on the SD card),
    # then power the chip (Mini Plus).
    if ! lsmod 2> /dev/null | grep -q 8188fu; then
        driver=""
        for ko in $sysdir/wifi/8188fu.ko /mnt/SDCARD/8188fu.ko /config/8188fu.ko; do
            if [ -f "$ko" ]; then
                driver="$ko"
                break
            fi
        done
        if [ -z "$driver" ]; then
            status "error: Wi-Fi driver 8188fu.ko not found on the SD card"
            exit 1
        fi
        if insmod "$driver" 2>> "$status_file"; then
            status "driver: $driver loaded"
        else
            status "driver: insmod $driver failed"
        fi
    else
        status "driver: already loaded"
    fi
    ifconfig lo up 2> /dev/null
    if [ -x /customer/app/axp_test ]; then
        /customer/app/axp_test wifion > /dev/null 2>&1
        status "chip: axp_test wifion"
    else
        status "chip: /customer/app/axp_test not found"
    fi
    sleep 2
fi

if ! ifconfig wlan0 up 2> /dev/null; then
    status "error: wlan0 not available (no Wi-Fi chip or driver)"
    ls /sys/class/net >> "$status_file" 2>&1
    exit 1
fi
status "wlan0: up"

wpa=$(find_bin wpa_supplicant)
if [ -z "$wpa" ]; then
    status "error: wpa_supplicant not found"
    exit 1
fi
killall wpa_supplicant 2> /dev/null
if ! $wpa -B -D nl80211 -i wlan0 -c "$conf" 2>> "$status_file"; then
    status "wpa_supplicant nl80211 failed, trying wext"
    $wpa -B -D wext -i wlan0 -c "$conf" 2>> "$status_file"
fi
status "wpa_supplicant: $wpa"

dhcp_script=/etc/init.d/udhcpc.script
[ -f "$dhcp_script" ] || dhcp_script=/usr/share/udhcpc/default.script
udhcpc -i wlan0 -s "$dhcp_script" -b -t 10 > /dev/null 2>&1

ip=""
i=0
while [ $i -lt 30 ]; do
    ip=$(ifconfig wlan0 2> /dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p')
    [ -n "$ip" ] && break
    sleep 1
    i=$((i + 1))
done
if [ -z "$ip" ]; then
    status "error: no IP address (wrong password, 5 GHz network, or out of range)"
    iwconfig wlan0 >> "$status_file" 2>&1
else
    status "ip: $ip"
fi

killall telmiRemote 2> /dev/null
telmiRemote 8080 &
sleep 1
if killall -0 telmiRemote 2> /dev/null || pidof telmiRemote > /dev/null 2>&1; then
    status "telmiRemote: running on port 8080"
else
    status "error: telmiRemote did not start"
fi
sync

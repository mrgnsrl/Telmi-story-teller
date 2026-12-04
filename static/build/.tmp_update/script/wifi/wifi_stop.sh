#!/bin/sh
killall telmiRemote 2> /dev/null
killall udhcpc 2> /dev/null
killall wpa_supplicant 2> /dev/null
ifconfig wlan0 down 2> /dev/null
[ -x /customer/app/axp_test ] && /customer/app/axp_test wifioff > /dev/null 2>&1
exit 0

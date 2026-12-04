# Wi-Fi de la Miyoo Mini Plus

Le pilote de la puce Wi-Fi et `wpa_supplicant` ne sont pas dans le firmware de la console : ils sont livrés sur la
carte SD d'origine. Telmi OS (fork mrgnsrl) les embarque donc ici, chargés par `script/wifi/wifi_start.sh`.

| Fichier | Rôle | Origine | Licence |
|---|---|---|---|
| `8188fu.ko` | pilote noyau de la puce Realtek RTL8188FU | Onion OS, `static/build/8188fu.ko` | GPL-2.0 (pilote Realtek) |
| `wpa_supplicant` | connexion au réseau Wi-Fi (WPA/WPA2) | Onion OS, `static/build/miyoo/app/wpa_supplicant` | BSD |
| `libnl-tiny.so` | bibliothèque netlink utilisée par `wpa_supplicant` | Onion OS, `static/build/miyoo/lib/libnl-tiny.so` | LGPL-2.1 |

Source : https://github.com/OnionUI/Onion (projet sous GPL-3.0). Fichiers copiés tels quels, sans modification.

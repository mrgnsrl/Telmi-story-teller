# Telmi OS — Wi-Fi et réglages à distance (fork mrgnsrl)

Ce fork ajoute un petit serveur, `telmiRemote`, qui permet à **Telmi Sync** (fork `mrgnsrl/Telmi-Sync`)
d'envoyer des histoires et de modifier les réglages de la console **en Wi-Fi**, sans retirer la carte SD.

> ⚠️ Non testé sur la console : le démarrage du Wi-Fi (`script/wifi/wifi_start.sh`) suppose les pilotes
> et binaires du firmware d'origine de la Miyoo Mini Plus (`/customer/app/axp_test`, `wpa_supplicant`,
> `udhcpc`). Activez les logs (`.tmp_update/config/.logging`) et regardez `logs/wifi.log` en cas de souci.

## Mise en route

1. **Réseau Wi-Fi** : créez `Saves/wifi.conf` sur la carte SD (format `wpa_supplicant`) :

   ```
   ctrl_interface=/var/run/wpa_supplicant
   update_config=1
   network={
       ssid="NomDuReseau"
       psk="MotDePasse"
   }
   ```

   Sans ce fichier, le réseau déjà enregistré par le firmware d'origine (`/appconfigs/wpa_supplicant.conf`)
   est utilisé s'il existe. Sans aucun réseau, le Wi-Fi n'est pas démarré.
2. **Code d'accès** : au premier démarrage, la console crée `Saves/.remoteToken` avec un code à 6 chiffres.
   Lisez-le sur la carte SD, ou écrivez-y votre propre code (6 chiffres) avant de remettre la carte.
3. Dans Telmi Sync, onglet Histoires, icône Wi-Fi : **Rechercher**, puis ajoutez la console avec ce code.

## Minuterie de sommeil

Paramètre `sleepTimerMinutes` (0 = désactivée, max 720), dans `Saves/.parameters` ou à distance.
Seul le temps de lecture compte (pas la pause). À l'échéance, le volume baisse progressivement pendant
20 s, puis la console s'éteint en sauvegardant la position de lecture.

## Son du haut-parleur

Paramètre `speakerProfile` : 0 = désactivé, 1 = doux (par défaut), 2 = fort. Le petit haut-parleur ne sait pas
reproduire les graves : ils ne font que le saturer. Le traitement (`src/storyTeller/speaker_dsp.h`) passe en mono,
coupe les graves (sous 200 Hz en doux, 320 Hz en fort), adoucit les aigus agressifs (2,5–4 kHz) et le souffle,
puis compresse et limite le signal pour qu'il ne sature jamais. Il s'applique aussi au casque : passez à 0 pour
écouter au casque avec les graves.

## Verrouillage par les parents

- `remoteLock` (vrai/faux) : la console affiche « Console verrouillée », met la lecture en pause et ignore tous les
  boutons sauf l'arrêt. Pris en compte en 2 à 3 secondes, sans redémarrage.
- `lockHoursStart` / `lockHoursEnd` (minutes depuis minuit) : verrouillage automatique chaque jour sur cette plage
  (couvre-feu). Comme les horaires calmes, il ne s'applique que si Telmi Sync a donné l'heure à la console.

## Nouveaux contenus

Après un envoi ou une suppression d'histoire ou de musique en Wi-Fi, les listes sont relues dès que l'enfant revient
au menu principal (choix Histoires / Musique / Mode nuit), sans redémarrer la console.

## Horaires calmes

Paramètres `quietHoursStart` et `quietHoursEnd` (minutes depuis minuit, 0–1439, désactivé si égaux) et
`quietHoursVolumeMax` (fraction 0–1). Pendant cette plage, le volume maximal est abaissé et le volume en cours
est réduit s'il dépasse. La console n'ayant pas d'horloge fiable, la règle ne s'applique qu'une fois l'heure
envoyée par Telmi Sync depuis le démarrage (fait automatiquement dès que Telmi Sync voit la console en Wi-Fi).

Les paramètres modifiés à distance sont relus automatiquement par la console (vérification toutes les 2 s).

## Mises à jour de Telmi OS

- Chaque push sur la branche `feature/wifi-remote` du fork compile Telmi OS sur GitHub (workflow `release-fork.yml`)
  et publie une release `1.10.1xx`. Telmi Sync (fork) vérifie ces releases, pas celles du dépôt d'origine.
- **En Wi-Fi** : Telmi Sync vide le dossier d'attente (`DELETE /api/update`), envoie chaque fichier de
  `TelmiOS_v<version>-update.zip` dans `Update/...`, puis valide (`PUT /api/update/commit` avec la liste et la taille
  des fichiers). La console vérifie tout et marque la mise à jour prête (`/mnt/SDCARD/.update_staging/.ready`).
- **Installation** au démarrage suivant par `.tmp_update/updater` : sauvegarde de `.tmp_update` dans
  `.tmp_update_backup`, copie de la mise à jour, retour à la sauvegarde si la copie échoue.
  Un envoi interrompu ne touche jamais au système en place.

## Mode debug

`debugLogs` (dans les réglages de la console, par carte SD ou en Wi-Fi) crée ou supprime
`.tmp_update/config/.logging`. Activé, Telmi OS écrit ses journaux dans `.tmp_update/logs/` (dont `wifi.log`),
lisibles depuis Telmi Sync (`GET /api/logs`). Le changement prend effet au prochain démarrage.

## API (port 8080)

Toutes les routes sauf `/api/info` exigent l'en-tête `X-Telmi-Token: <code>`.

| Méthode | Route | Rôle |
|---|---|---|
| GET | `/api/info` | `{"telmiRemote":2,"name","version","updatePending","battery","freeSpace","totalSpace"}` — public, sert à la découverte |
| GET / PUT | `/api/parameters` | lit / modifie les paramètres (liste blanche et bornes), y compris ceux stockés en fichiers : `debugLogs`, `wifiSsid` + `wifiPassword` (`Saves/wifi.conf`), `remoteName`, `remoteToken` (actif immédiatement), `bootSplashscreen` (`Saves/.flashLogo`). Wi-Fi, logo et debug s'appliquent au prochain démarrage |
| GET | `/api/list?type=stories\|music` | noms des dossiers / fichiers |
| GET | `/api/stories` | `[{dir, uuid, title, version}]` lu dans `metadata.json` |
| PUT | `/api/power?action=shutdown\|reboot` | extinction ou redémarrage propre (position sauvegardée) |
| GET | `/api/logs` | mode debug et fin des journaux (`.tmp_update/logs/*.log`, 32 Ko max par fichier) |
| PUT | `/api/time?epoch=<s>&offset=<min>` | règle l'horloge (heure locale) pour les horaires calmes |
| PUT | `/api/name?name=Salon` | nom affiché de la console (`Saves/.remoteName`) |
| PUT | `/api/upload?path=Stories/<histoire>/<fichier>` | envoi d'un fichier (`.mp3 .png .json .txt`), aussi `Music/<fichier>` |
| DELETE | `/api/update` | vide le dossier d'attente des mises à jour |
| PUT | `/api/upload?path=Update/<chemin>` | fichier d'une mise à jour (tout type), mis en attente |
| PUT | `/api/update/commit` | `{"files":[{"path","size"}]}` : vérifie et marque la mise à jour prête |
| DELETE | `/api/item?path=Stories/<histoire>` | suppression d'une histoire ou d'un fichier musique |

Limites connues : une histoire envoyée pendant que la console est allumée n'apparaît qu'au prochain démarrage ;
le serveur traite une requête à la fois ; le trafic n'est pas chiffré (réseau local uniquement).

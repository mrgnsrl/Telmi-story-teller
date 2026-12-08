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

### Semaine, week-end, vacances

Les plages `quietHours*`, `lockHours*` et la limite `dailyLimitMinutes` existent en trois versions : jour d'école
(nom simple), week-end (`...Weekend`) et vacances scolaires (`...Holiday`). `-1` (ou absent) pour le week-end ou les
vacances = comme un jour d'école. Les vacances sont dans `Saves/.holidays` (`[["2026-12-19","2027-01-03"], ...]`,
premier et dernier jour inclus), écrites par Telmi Sync (carte SD ou `PUT /api/holidays`). Une plage qui passe minuit
suit le type du lendemain pour sa partie du soir (le vendredi soir est donc une soirée de week-end).

Écran de verrouillage : lune et « C'est l'heure de dormir » pendant les heures de coucher, « Console en pause » pour un
verrouillage à distance. Pendant les heures de coucher et après la limite du jour, **A** ouvre directement la veilleuse.

## Limite d'écoute quotidienne

`dailyLimitMinutes` (0 = pas de limite). Le temps d'écoute (histoires et musique, pas la veilleuse) est compté dans
`Saves/.listeningStats` (`GET /api/stats` : `{total, music, days:{"YYYY-MM-DD":s}, stories:{dir:{seconds,lastPlayed}}}`).
Cinq minutes avant la fin, un message (et la voix `limit_soon`) prévient l'enfant ; à zéro, l'épisode en cours peut se
terminer (15 min au plus), puis la console dit bonne nuit (`limit_reached`) et se verrouille jusqu'au lendemain.

## Voix de la console

Messages parlés générés par Telmi Sync (Piper) et envoyés dans `Saves/.voice/<id>.mp3` (`PUT /api/upload?path=Voice/<id>.mp3`) :
`battery_low` (15 %), `battery_empty` (extinction propre à 3 %), `limit_soon`, `limit_reached`, `favorite_added`,
`favorite_removed`. Sans ces fichiers, la console affiche seulement le message à l'écran.

## Wi-Fi à la demande

`wifiMode` : 3 (par défaut) 3 minutes après l'allumage puis seulement à la demande (menu START + SELECT : 10 minutes,
prolongées tant que Telmi Sync est ouvert et connecté : il interroge la console toutes les 30 s), 0 toujours, 1 seulement en charge, 2 seulement entre `wifiHoursStart` et
`wifiHoursEnd`. Un changement
doit durer 60 s, et le Wi-Fi n'est jamais coupé pendant un transfert (fichier `/tmp/.telmiRemoteActive`).

**Menu rapide** : START + SELECT maintenus ensemble 3 secondes ouvrent un petit menu pour activer ou désactiver le Wi-Fi (en mode 3, il reste allumé 10 minutes et le menu affiche le temps restant)
(le choix tient jusqu'à ce que le mode automatique change de lui-même : branchement du chargeur, début ou fin de la
plage horaire) ; il affiche aussi l'adresse de la console et son code d'accès. B ferme le menu.

## Appairage

1. `POST /api/pair/start` : la console affiche un code à 6 chiffres pendant 2 minutes et répond `{"pairNonce"}`.
2. Le parent tape le code dans Telmi Sync, qui envoie `POST /api/pair/finish?client=<id>` avec
   `X-Telmi-Proof: HMAC(code, "pair|<pairNonce>|<client>")` (5 essais).
3. Les deux côtés calculent la clé `HMAC(code, "key|<pairNonce>|<client>")`, qui ne passe jamais sur le réseau
   (gardée dans `Saves/.remoteKeys`, que Telmi Sync peut aussi écrire par la carte SD).

Requêtes signées : `X-Telmi-Client`, `X-Telmi-Nonce` (à usage unique, donné par `/api/info` et par l'en-tête
`X-Telmi-Nonce` de chaque réponse), `X-Telmi-Sha256` (corps) et
`X-Telmi-Signature: HMAC(clé, "<MÉTHODE>\n<chemin>\n<query>\n<nonce>\n<sha256 du corps>")`. Le code d'accès
`X-Telmi-Token` reste accepté pour les anciennes versions de Telmi Sync. Limite : quelqu'un qui écoute le réseau
pendant l'appairage pourrait retrouver le code (6 chiffres) par essais hors ligne ; le trafic reste en clair.

## Transferts vérifiés

Avec `X-Telmi-Sha256: <sha256 hex>`, un fichier envoyé est vérifié avant de remplacer quoi que ce soit (sinon 422,
rien n'est modifié). Les corps JSON sont vérifiés de la même façon.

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
- **Retour arrière** : après une installation, `.update_trial` compte les démarrages ; storyTeller le supprime après
  20 s de fonctionnement. Si la console n'y arrive pas 3 démarrages de suite, l'ancienne version revient
  (`Saves/.updateRolledBack`, signalé par `/api/info` dans `updateRolledBack`).

## Mode debug

`debugLogs` (dans les réglages de la console, par carte SD ou en Wi-Fi) crée ou supprime
`.tmp_update/config/.logging`. Activé, Telmi OS écrit ses journaux dans `.tmp_update/logs/` (dont `wifi.log`),
lisibles depuis Telmi Sync (`GET /api/logs`). Le changement prend effet au prochain démarrage.

## API (port 8080)

Toutes les routes sauf `/api/info` et `/api/pair/*` exigent une signature (voir Appairage) ou l'en-tête `X-Telmi-Token: <code>`.

| Méthode | Route | Rôle |
|---|---|---|
| GET | `/api/info` | `{"telmiRemote":3,"id","pairing","nonce","name","version","updatePending","updateRolledBack","battery","freeSpace","totalSpace"}` — public, sert à la découverte |
| POST | `/api/pair/start`, `/api/pair/finish?client=<id>` | appairage (public, voir plus haut) |
| GET | `/api/stats` | statistiques d'écoute |
| PUT | `/api/holidays` | vacances scolaires `[["AAAA-MM-JJ","AAAA-MM-JJ"], ...]` |
| PUT | `/api/upload?path=Voice/<id>.mp3` | voix de la console |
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
| GET | `/api/files?path=Stories/.<histoire>.partial` | fichiers déjà reçus d'une histoire en cours d'envoi, avec leur taille (reprise après coupure) — telmiRemote ≥ 5 |
| PUT | `/api/move?from=Stories/.<histoire>.partial&to=Stories/<histoire>` | met en place une histoire envoyée sous un nom caché (remplace l'ancienne version d'un coup) — telmiRemote ≥ 4 |

Limites connues : une histoire envoyée pendant que la console est allumée n'apparaît qu'au prochain démarrage ;
le serveur traite une requête à la fois ; le trafic n'est pas chiffré (réseau local uniquement).

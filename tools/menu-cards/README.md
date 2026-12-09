# Cartes du menu de démarrage et écran de démarrage

Ce dossier génère les images du carrousel du menu de démarrage :
`src/storyTeller/res/menuResume.png`, `menuStories.png`, `menuMusic.png`,
`menuNightMode.png` et `menuNightLight.png` (480 x 360).

```bash
python3 tools/menu-cards/make_menu_cards.py --preview /tmp/menu-preview
```

Il faut Python 3 avec Pillow et numpy, et `rsvg-convert` (librsvg) pour dessiner le dragon.
`--preview` enregistre aussi chaque scène en 640 x 480 et une planche `cards.png` des cartes.

## Fichiers

| Fichier | Rôle |
|---|---|
| `dragon.py` | Le dragon, redessiné en vectoriel (SVG) dans le style de Telmi, articulé morceau par morceau. |
| `scene.py` | Fond violet en dégradé, étoiles, halos, notes, pastille pictogramme en haut à gauche. |
| `make_menu_cards.py` | Une fonction par carte (`@card(nom, pictogramme, fichier)`), puis l'assemblage. |

## Le dragon (`dragon.py`)

`render(pose, scale, flip=False, extra='')` renvoie l'image et la position de son origine
(le point où il est assis, au niveau des hanches). La pose est un dictionnaire :

| Clé | Valeurs |
|---|---|
| `eyes` | `'happy'` (yeux plissés), `'open'`, `'sleep'` |
| `mouth` | `'smile'`, `'sing'` (bouche ouverte) |
| `headphones` | casque sur les oreilles |
| `head_rot` | inclinaison de la tête, en degrés (positif = regarde vers le bas) |
| `legs` | `'sit'` (assis par terre), `'couch'` (assis sur un siège, pieds qui pendent), `'stand'` (debout) |
| `tail` | `'sit'`, `'swing'`, `'none'` |
| `wing` | angle de l'aile (26 par défaut) |
| `body_rot` | inclinaison de tout le corps |
| `near` | bras avant : `(angle bras, angle avant-bras, angle patte)`, 0° = vers la droite, 90° = vers le bas |
| `far` | bras arrière (caché derrière le corps) |
| `console` | `(x, y, hauteur, rotation, écran)` ; écran `'play'`, `'book'`, `'note'`, `'moon'` |
| `hold` | `True` : la console est placée par rapport à la patte avant (x, y deviennent un décalage) |
| `far_paw` | `(x, y, rotation)` : la patte arrière posée sur le bord droit de la console |
| `parts` | ne dessiner que certaines parties (`'wing'`, `'tail'`, `'legs'`, `'torso'`, `'head'`, `'far'`, `'console'`, `'near'`, `'far_paw'`), pour glisser un décor entre deux (couverture du lit) |

Le dragon regarde vers la droite ; `flip=True` le retourne.

## Règles de style

- Fond : dégradé radial (50, 21, 78) au centre vers (33, 14, 52) aux bords.
- Dragon jaune `#FFB500`, traits violet foncé `#25103A`, aile dorée `#C99413`, corne rayée.
- Décor dans la même palette : bois `(190, 120, 0)`, crème `(255, 214, 110)`, violets `(104, 58, 150)` / `(78, 40, 116)` / `(132, 84, 182)`.
- Console façon Miyoo Mini Plus lilas, écran violet foncé avec un pictogramme jaune.
- Dans chaque carte, le dragon tient la console dans sa patte avant.
- Laisser le coin en haut à gauche (environ 165 x 165 px sur la scène 640 x 480) libre : la pastille pictogramme s'y place (110 px à 12 px du bord sur la carte).
- Étoiles jaunes dispersées dans le ciel.

## Ajouter une carte

1. Écrire une fonction `@card('nom', 'pictogramme', 'menuNom.png')` dans `make_menu_cards.py`
   qui dessine la scène sur `canvas()` (coordonnées 640 x 480, `P([...])` pour passer en 2x)
   et pose le dragon avec `place_dragon(c, pose, x, y, échelle)`.
2. Pictogrammes disponibles : `play`, `book`, `note`, `headphones`, `lamp` (fonction `badge` de `scene.py`) ; en ajouter un si besoin.
3. Lancer le script avec `--preview` et regarder la planche.
4. Ajouter l'image et son nom dans `appImages` / `appNames` de `src/storyTeller/app_selector.h`.

## Écran de démarrage

```bash
python3 tools/menu-cards/make_boot_screen.py
```

Génère `src/bootScreen/res/bootScreen.png` : le dragon allume sa console, dont l'écran affiche le logo Telmi
(`assets/telmiLogo.png`), avec l'icône de chargement (`assets/loading.png`).
Laisser le coin en haut à gauche libre : `bootScreen` y écrit le **nom de la console**
(fichier `/mnt/SDCARD/Saves/.remoteName`, réglé depuis Telmi Sync, « Telmi » par défaut) dans une pastille,
et la version en bas à gauche. Sur les écrans d'extinction et de batterie faible, la pastille est en haut à droite.

## Icônes de la barre d'état

```bash
python3 tools/menu-cards/make_status_icons.py
```

Génère les petites icônes affichées à gauche de la batterie (`src/storyTeller/res/status*.png`, 20 px de haut) :
nom de la console (`statusConsole`), Wi-Fi connecté / en recherche / coupé, volume 0 à 3, casque, charge (éclair orange),
réception depuis Telmi Sync (flèche orange), minuteur de sommeil (lune), temps restant aujourd'hui (sablier).

Ordre de priorité quand tout ne tient pas (`video_showStatus` dans `sdl_helper.h`) : charge > réception > minuteur >
temps restant > volume/casque > nom (raccourci d'abord) > Wi-Fi > heure.
Même style que l'icône de batterie : gris clair (189, 186, 193), traits de 2 px.

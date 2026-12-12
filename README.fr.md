# Emu_G2_Linux

La HP Prime G2 sous Linux : son vrai firmware ARM tourne dans QEMU, sur la
machine `hp-prime-g2` de Lefony-OS, dans une fenetre qui reprend le clavier
dessine de l'app Android.

**Fourni sans aucun fichier HP.** Le firmware se telecharge chez Moravia
Consulting (hpcalcs.com), qui distribue les calculatrices HP sous licence de
HP Inc. : le zip du firmware de la HP Prime G2, ou son `HPPrime_OS.img`. La
fenetre l'installe, par le programme de mise a jour du firmware lui-meme.
Seul le firmware officiel s'installe : ce programme refuse un paquet
modifie, sans rien ecrire. Skin,
textes des menus et police sont propres a Emu_G2_Linux.

Son pendant pour la G1 est Emu_G1_Linux, avec qui il partage une partie de
son code (voir « Depots et code commun »). A l'execution, seul le
peripherique USB virtuel est commun : le gadget `prime_emu_arm` et son
service, installes une fois par `systeme/installer.sh` de l'un ou l'autre
depot (meme contenu). Les deux
calculatrices tournent ensemble, mais une seule a la fois a le lien USB.

## Prerequis

- Lefony-OS au commit `1b05d9a` : clone depuis GitHub dans
  `prive/Lefony-OS` au premier `qemu/build.sh` (`scripts/lefony.sh`), ou
  `LEFONY_DIR=...` vers un clone existant (lu, jamais modifie).
- Pour QEMU : `gcc`, `ninja`, `meson`, `pkg-config`, `glib2`, `pixman`,
  `sdl2`.
- Pour la fenetre : `sdl2`, `sdl2_image`, `sdl2_ttf`, une police libre (Noto
  Sans, DejaVu Sans ou Liberation Sans), `zenity` ou `kdialog` ; pour
  dessiner la skin, Python avec Pillow et fontTools.

## Premier lancement : installer le firmware

```sh
scripts/prime.sh --nand NOM
```

Sans calculatrice `NOM` (`prive/nand/NOM.journal`), la fenetre s'ouvre sur un
ecran d'accueil et propose de choisir le firmware telecharge chez Moravia : le
zip (quel que soit son nom, il doit contenir `HPPrime_OS.img`) ou
`HPPrime_OS.img`. Le deposer sur la fenetre revient au meme
(Calculatrice > Installer un firmware... le redemande). Le programme de mise
a jour du firmware l'ecrit alors dans une NAND neuve, sous vos yeux, puis la
calculatrice demarre. Un paquet refuse ne laisse rien : la fenetre revient a
l'accueil.

## La calculatrice dans sa skin

```sh
scripts/prime.sh                       # NAND usine, derniere skin choisie
scripts/prime.sh --nand NOM --skin Clavier_paysage.primeskin --zoom 2
```

La skin est le clavier dessine de l'app Android, en portrait et en paysage
(`scripts/clavier.py`, fait au premier lancement dans `prive/apparence/`).
Un clic sur une touche de la skin l'enfonce tant que le bouton est tenu ; un
clic sur l'ecran est un toucher. Deux doigts : la molette au-dessus de
l'ecran pince autour du pointeur (vers l'avant zoome, vers l'arriere
dezoome) ; le bouton droit tenu pose deux doigts symetriques par rapport au
centre de l'ecran.

Les menus (barre en haut, ou clic droit hors de l'ecran), en anglais ou en
francais (la langue du bureau au premier lancement) :
- Calculatrice : Masquer la barre de titre (on deplace alors la fenetre par
  la skin), Reinitialiser (remet la NAND comme a l'installation et relance ;
  l'ancienne est gardee dans `prive/nand/NOM-avant-reinit.journal`),
  Installer une mise a jour du firmware (plus bas), Langue, Quitter
  (Ctrl+Q) ;
- Edition : Coller (Ctrl+V) tape le presse-papiers sur les touches, Capture
  d'ecran ; Copier et Preferences sont grises ;
- Apparences : Clavier portrait, Clavier paysage ; **Vue 1:1** (un pixel de
  l'ecran de la calculatrice sur un pixel du PC) et **Vue 2:1** (sur deux,
  par defaut) ;
- Aide : guides et aide de l'emulateur HP s'il est installe sur le PC (rien
  n'est fourni), HPCalcs.com, A propos d'Emu_G2_Linux.

Skin, vue, langue et barre masquee sont gardees dans `prive/front.conf`
(`--zoom N` remplace la vue). Les textes sont ceux d'Emu_G2_Linux
(`front/conf.c`), dans une police libre du systeme. Le clavier du PC suit les raccourcis de la skin, comme
`prime-emu` : une touche que la skin range sous Shift ou Alpha est tapee
Shift (ou Alpha) puis la touche ; Ctrl est Shift. Quand la calculatrice
s'est eteinte, la touche On de la skin la redemarre (demarrage a froid, sur
sa NAND). Fermer la fenetre arrete la VM. Une calculatrice ne s'ouvre que
dans une fenetre a la fois : deux VM sur la meme NAND la detruiraient.

QEMU y tourne sans fenetre, sa DDR dans un fichier de `/dev/shm` que la
facade (`front/`, `prive/build/prime-arm-front`) lit directement.

## La mise a jour du firmware

Calculatrice > Installer une mise a jour du firmware fait choisir un
firmware deja telecharge chez Moravia : le zip, ou son `HPPrime_OS.img`. Le
deposer sur la fenetre revient au meme. Le programme de mise a jour HP de la
version installee recoit alors le paquet, verifie sa signature et ecrit la NAND,
sous vos yeux dans la fenetre, puis la calculatrice repart ; une quinzaine de
secondes, une trentaine la premiere fois pour une version. Applications et
reglages restent, et une version plus ancienne est acceptee.

Un paquet modifie est refuse par HP sans rien ecrire. La NAND d'avant est gardee
dans `prive/nand/NOM-avant-maj-<date>.journal`, jamais effacee d'office ; Reinit.
reste a la version installee. Rien ne part vers une vraie G2. Sans fenetre, VM
arretee, depuis l'hote : `scripts/maj.sh [--nand NOM] SOURCE` (sans NAND
`NOM`, il installe une calculatrice neuve).

## Le lien USB vers le PC

La G2 virtuelle se branche au PC comme une vraie : `ck-linux` (et tout
programme qui parle a une G2 par hidraw) la trouve parmi les calculatrices,
pour le contenu, le Moniteur, les envois et les sauvegardes. Une fois, avec
sudo :

```sh
sudo systeme/installer.sh            # --retirer pour tout enlever
```

Un service systemd (`prime-emu-arm-gadget@UTILISATEUR`) prepare au
demarrage un peripherique USB virtuel (gadget HID sur `dummy_hcd`) et le
confie a l'utilisateur. `prime.sh` lance alors le pont
(`scripts/pont-usb.py`, journal `prive/pont-usb.log`) : il decrit ce
peripherique avec ce que la G2 de la VM annonce, le branche et relaie les
rapports, au rythme de l'USB. Le lien tourne en haute vitesse, comme une vraie
G2 : rapports de 1 024 octets.
Apres un redemarrage de la VM, il la rebranche.
Si une vraie G2 est branchee en meme temps, `ck-linux` voit les deux.
Ce gadget est commun aux emulateurs : si un autre tient deja le lien,
celui-ci demarre sans.

Un fichier glisse depuis le gestionnaire de fichiers et depose sur la
fenetre part dans la calculatrice par ce lien, comme `ck-linux` l'envoie
(programmes, notes, listes, applications `.hpappdir`...). Plusieurs fichiers
deposes ensemble partent en un envoi ; un fichier depose pendant le
demarrage attend que la G2 soit branchee et reponde (une minute au plus). Seule la G2 virtuelle est visee,
jamais une vraie. Si la fenetre de `ck-linux` est ouverte, elle tient la G2 :
envoyer depuis elle.

**La touche Envoi relie une vraie G2 et la G2 virtuelle**, dans les deux sens
(essayee avec une vraie G2). Ce sont deux
peripheriques du PC, que rien ne relie : `prime.sh` lance
`prime-arm-recoit`, un processus par sens, qui lit ce que la touche Envoi de
l'une emet et le donne a l'autre (journal `prive/recoit.log`). Vers la vraie
G2 ne passent que des objets que la virtuelle vient d'envoyer : application,
liste, matrice, note, programme ; jamais une suppression, une restauration,
un reglage ni un firmware. La fenetre reste ouverte pendant l'envoi ; un
objet du meme nom peut etre remplace.

Branchee au PC, une vraie G2 ne s'endort jamais entre deux touches : son
processeur tourne a vide. QEMU la met en pause a chaque tour de cette boucle
jusqu'a l'interruption suivante (`qemu/patches/06-repos-usb.patch`), sinon la
VM prenait un coeur entier du PC (ventilateurs, ~80 °C). Il faut pour cela
l'adresse de la boucle dans le firmware lance : `run.sh` la connait pour la
version 2026-09-09 ; une autre version tourne sans, a un coeur entier, tant
qu'on ne l'a pas cherchee. `EMU_G2_LINUX_IDLE=off` enleve cette pause
(pour mesurer des temps).

## Utilisation

```sh
qemu/build.sh            # une fois, puis a chaque correctif du modele
scripts/prime.sh --nand NOM   # sans NAND : installe le firmware
scripts/maj.sh SOURCE    # installation ou mise a jour du firmware, VM arretee, sur l'hote
scripts/run.sh --nand usine   # l'OS sur cette NAND
scripts/run.sh           # fenetre SDL ; --headless sans fenetre
python3 scripts/shot.py  # capture de l'ecran de l'execution en cours
```

La fenetre ne capture jamais la souris ni le clavier du bureau
(`qemu/patches/01-sdl-sans-capture.patch`, valide le 2026-10-30) ; on quitte
en la fermant.

Dans la fenetre, la souris est le doigt (bouton gauche enfonce = toucher,
glisser = deplacer) et le clavier du PC actionne les touches de la Prime :

| PC | Prime | PC | Prime |
| --- | --- | --- | --- |
| Echap | Esc | F1 | Help |
| Retour arriere, Suppr | Del | F2 | Symb |
| Entree | Enter | F3 | Plot |
| fleches | fleches | F4 | Num |
| 0-9, pave numerique | 0-9 | F5 | View |
| `.` `,` | `.` `,` | F6 | Menu |
| pave `+` `-` `*` `/`, `-` `/` | operations | F7 | Apps |
| Espace | Space | F8 | CAS |
| Maj | Shift | F9 | Toolbox |
| Ctrl | Alpha | Debut | Home |
| F12 | ON | | |

Sans action, l'ecran d'accueil et celui de la langue s'eteignent au bout de
30 s, comme sur une G2 neuve.

`run.sh` charge par defaut l'OS tel quel (`--os`). `--fast` charge la copie
sans la temporisation calibree, `--bootloader` le programme de mise a jour.
Chaque execution range ses journaux et ses sockets (QMP, gdb, qtest, USB,
moniteur) dans `prive/runs/<date>/`.

`prive/` (ignore par git) garde les fichiers du firmware, les NAND et les
executions ; il peut etre un lien vers un dossier hors de l'arbre.

## AppImage

Une AppImage, sur le modele de celle de CK_Linux : un seul fichier, qui
tourne sur les distributions de 2020 et apres (essayee dans Ubuntu 20.04,
22.04, 24.04, Debian 11 et 13, Rocky 9, Fedora, Arch, openSUSE
Tumbleweed). QEMU y est entierement statique ; la fenetre ne demande que
la glibc 2.29 ou plus. Python 3 (3.7 ou plus) doit etre installe : les
scripts qui installent le firmware sont en Python.

```sh
Emu_G2_Linux-*.AppImage                      # la calculatrice (sans : l'accueil)
Emu_G2_Linux-*.AppImage --update FICHIER     # installer le firmware sans fenetre
Emu_G2_Linux-*.AppImage --install            # entree du menu et lien USB (--uninstall)
Emu_G2_Linux-*.AppImage --version            # version (fichier VERSION) et commit
```

Au premier lancement, elle propose ce qui manque, en une question : son
entree dans le menu des applications et le lien USB (voir « Le lien USB vers
le PC » : la calculatrice branchee au PC comme une vraie G2, `ck-linux` la
voit, un fichier depose sur la fenetre y part). Le lien demande le mot de
passe administrateur (fenetre du bureau par `pkexec` ; dans un terminal,
`sudo`, et s'il refuse `pkexec` puis `su`), systemd et le module `dummy_hcd` du noyau ; c'est le meme que celui de
`systeme/installer.sh` : deja installe par le depot, il sert tel quel. Un
refus est retenu ; `--install` le fait plus tard, `--uninstall` retire
l'entree du menu et le lien, s'il a ete installe par l'AppImage. Sans lien,
un fichier depose sur la fenetre affiche comment l'installer.
Calculatrices, firmwares et reglages vont dans `~/.local/share/emu-g2-linux`.

La construire (Docker, sur ce PC) :

```sh
appimage/build.sh            # prepare, docker (Debian 11), pack -> prive/appimage/
appimage/test.sh prive/appimage/Emu_G2_Linux-*-x86_64.AppImage HP_Prime_Calculator_G2_Firmware_20260909.zip
```

`build.sh` reprend la recette de CK_Linux (`ck-linux/CK_Linux/appimage/`)
pour SDL ; il ecrit aussi l'archive des sources a diffuser avec l'AppImage
(GPL) : ce depot sans les notes ni les outils d'etude du firmware, l'arbre
QEMU compile, les seuls fichiers de CK_Linux qui servent ici et les sources
Debian des bibliotheques liees a QEMU. L'AppImage se refait depuis cette
archive par le meme `appimage/build.sh` (Docker ; Python avec Pillow et
fontTools ; resultat dans `build/`). `test.sh` lance l'AppImage dans neuf distributions ; avec le zip de
HP (lu par les conteneurs, jamais copie ailleurs), chacune installe le
firmware et demarre la calculatrice.

## Depots et code commun

Emu_G2_Linux et Emu_G1_Linux sont deux depots git complets, chacun se
construit seul ; leurs depots publics sont github.com/albud44/Emu_G2_Linux et
github.com/albud44/Emu_G1_Linux. Ils partagent une partie de leur code a
l'identique : la fenetre hors modele (`front/capture.*`, `desktop.*`,
`menu.*`, `skin.h`, `depli.h`), la skin (`scripts/clavier.py`), le lien USB
(`systeme/`, `udev/71-prime-emu-arm.rules`), la licence, ces scripts, et
`ck-linux/` : la copie des fichiers de CK_Linux (meme auteur) dont l'envoi
est fait, de sa recette des bibliotheques et de sa regle udev, fournis ici
sous GPL.

```sh
scripts/commun.sh               # compare avec l'autre emulateur et CK_Linux
scripts/commun.sh --copier      # recopie le code commun vers l'autre emulateur
scripts/commun.sh --depuis-ck   # recopie ck-linux/ depuis CK_Linux
scripts/depot_public.sh DOSSIER # le commit courant vers le clone du depot public
```

Le depot public a son propre historique, commence a la version 1.0 (tag
`v1.0` sur les sources publiees) ; il n'a pas ce que `scripts/hors_public.txt`
nomme (notes et outils d'etude du firmware).

## Licence

Emu_G2_Linux est un logiciel libre : Copyright (C) 2026 Albud44, sous la
GNU General Public License version 3 ou (a votre choix) toute version
ulterieure (`LICENSE`, SPDX `GPL-3.0-or-later`), sans aucune garantie. Cela
couvre tout le depot (`front/`, `scripts/`, `systeme/`, `udev/`,
`appimage/`, `ck-linux/`), y compris les fichiers repris d'autres projets
du meme auteur et la copie `ck-linux/` du code de CK_Linux que
`front/Makefile` compile dans `prime-arm-envoi` et `prime-arm-recoit`, fournis ici sous cette
licence.

Ce qui garde sa propre licence :
- QEMU et le modele `hp-prime-g2` de Lefony-OS (GPL-2.0-or-later, avec les
  mentions de leurs fichiers) ; les correctifs de `qemu/patches/` portent la
  licence des fichiers qu'ils modifient. Un QEMU compile se diffuse avec ses
  sources (GPL).
- Les bibliotheques liees dans les programmes de l'AppImage (GLib et glibc,
  LGPL ; SDL, libpng, FreeType, pixman...) : leurs licences sont dans son
  dossier `notices/`.
- Les scripts de Lefony-OS appeles ou importes (GPL-3.0-or-later).
- Le firmware de la HP Prime G2 : **non fourni**, a telecharger chez
  Moravia Consulting (hpcalcs.com), sous ses conditions. HP et HP Prime
  sont des marques de HP Inc., utilisees par Moravia Consulting sous
  licence de HP Inc. ; Emu_G2_Linux n'a aucun lien avec HP Inc. ni avec Moravia.
- Les polices du systeme utilisees pour les menus et la skin (Noto Sans,
  DejaVu Sans...) : non fournies.

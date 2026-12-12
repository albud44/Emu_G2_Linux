# Emu_G2_Linux

The HP Prime G2 on Linux: the calculator's own ARM firmware runs in QEMU, on
the `hp-prime-g2` machine of [Lefony-OS](https://github.com/maikopruett/Lefony-OS),
in a window with a drawn keyboard and the touch screen.

**No HP file is included.** The firmware is distributed by Moravia
Consulting (hpcalcs.com), which distributes HP calculators under license
from HP Inc.: the HP Prime G2 firmware zip, or its `HPPrime_OS.img`. The
window installs it with the firmware's own update program, inside the
emulator; only the official firmware installs.

Its companion for the first model is
[Emu_G1_Linux](https://github.com/albud44/Emu_G1_Linux). The detailed
documentation, in French, is [README.fr.md](README.fr.md).

## Using it

Download `Emu_G2_Linux-<version>-x86_64.AppImage` from this repository's
Releases page, make it executable (`chmod +x`) and start it. It runs on
x86_64 distributions from 2020 on and needs Python 3.

- The first start offers to add it to the applications menu and to
  install the USB link (administrator password; systemd and the
  `dummy_hcd` kernel module). Everything else works without the link.
- The window asks for the firmware: Calculator > Install a firmware..., or
  drop the zip on the window (about 2 minutes, before your eyes).
- The mouse is your finger; the wheel over the screen is a two-finger
  pinch. PC keys: Enter, Backspace = Del, Esc, arrows, Shift = Shift,
  Ctrl = Alpha, F1 Help, F2 Symb, F3 Plot, F4 Num, F5 View, F6 Menu, F7
  Apps, F8 CAS, F9 Toolbox, Home = Home, F12 = On. Edit > Paste types the
  clipboard's text.
- Drop programs, notes, applications or zip files on the window: they go
  to the calculator through the USB link. With a real G2 plugged in, the
  two exchange objects with their Send key, both ways.
- `--update FILE` installs a firmware without the window, `--install` and
  `--uninstall` add or remove the menu entry and the USB link, `--version`
  prints the version.

## Building from source

```sh
qemu/build.sh         # QEMU v11.1.1, Lefony-OS's patches, then ours (qemu/patches/)
make -C front         # the window, the sender and the relay of the Send key
scripts/prime.sh      # the calculator; without one yet, the welcome window
appimage/build.sh     # the AppImage, in Debian 11 (Docker), into prive/appimage/
appimage/test.sh prive/appimage/Emu_G2_Linux-*-x86_64.AppImage [FIRMWARE.zip]
```

Prerequisites: for QEMU `gcc`, `ninja`, `meson`, `pkg-config`, `glib2`,
`pixman`, `sdl2`; for the window `sdl2`, `sdl2_image`, `sdl2_ttf`, a free
font (Noto Sans, DejaVu Sans or Liberation Sans), `zenity` or `kdialog`; to
draw the skin, Python with Pillow and fontTools; Docker for the AppImage.
`qemu/build.sh` clones Lefony-OS at commit `1b05d9a` into `prive/Lefony-OS`
the first time (`LEFONY_DIR=...` to use an existing clone, which is only
read). `prive/` (ignored by git) keeps the firmware's files, the
calculators and the runs.

## Shared code

Emu_G2_Linux and Emu_G1_Linux are two complete repositories; each one
builds alone. Part of their code is the same in both, byte for byte: the
model-independent parts of the window, the skin (`scripts/clavier.py`), the
USB link (`systeme/`, `udev/71-prime-emu-arm.rules`), the licence, the
scripts below, and `ck-linux/`: the files of CK_Linux (a connectivity kit
by the same author) that the sender is built of, its recipe for the
libraries and its udev rule, provided here under the GPL.

```sh
scripts/commun.sh               # compare with the other emulator (and CK_Linux)
scripts/commun.sh --copier      # copy the shared code to the other emulator
scripts/depot_public.sh DIR     # the current commit into a clone of this repository
```

## Licence

Emu_G2_Linux is free software: Copyright (C) 2026 Albud44, under the GNU
General Public License version 3 or (at your option) any later version
(`LICENSE`, SPDX `GPL-3.0-or-later`), without any warranty. QEMU and
Lefony-OS's `hp-prime-g2` model keep their own licence (GPL-2.0-or-later),
as do Lefony-OS's scripts (GPL-3.0-or-later) and the libraries linked in
the AppImage (their licences are in its `notices/` folder). The firmware is
not included.

HP and HP Prime are trademarks of HP Inc., used by Moravia Consulting under
license from HP Inc. This project is not affiliated with HP Inc. or Moravia.

/*
 * conf.c - the window's settings (prive/front.conf) and its texts, ours,
 * in English and French: nothing of HP's emulator is read.
 */
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "front.h"

/* ---- texts --------------------------------------------------------------- */

/* By id (the numbers prime-emu's menus used, and T_* of front.h for ours):
   English, French. */
static const struct { int id; const char *en, *fr; } texts[] = {
    { 0x2da, "Calculator", "Calculatrice" },
    { 0x5, "Edit", "Édition" },
    { 0x2d9, "Skins", "Apparences" },
    { 0x614, "Help", "Aide" },
    { 0x2db, "Hide title bar", "Masquer la barre de titre" },
    { 0x11, "Reset", "Réinitialiser" },
    { 0x240, "Install a firmware update…", "Installer une mise à jour du firmware…" },
    { 0xc3b, "Language", "Langue" },
    { 0x206, "Quit", "Quitter" },
    { 0xe, "Copy", "Copier" },
    { 0x29, "Paste", "Coller" },
    { 0x269, "Screen capture", "Capture d'écran" },
    { 0x217, "Preferences", "Préférences" },
    { 0x2d8, "Quick start guide", "Guide de démarrage" },
    { 0x2d7, "User guide", "Guide de l'utilisateur" },
    { 0x1e6c, "DataStreamer", "DataStreamer" },
    { 0x232, "Go to HPCalcs.com", "Aller sur HPCalcs.com" },
    { 0x230, "About", "À propos de" },
    { 0x632, "Erase the whole calculator memory?",
      "Effacer toute la mémoire de la calculatrice ?" },
    { 0x2a8, "Yes", "Oui" },
    { 0x2a9, "No", "Non" },
    { 0x2, "Cancel", "Annuler" },
    { 0x3, "OK", "OK" },
    { 0x26a, "Close", "Fermer" },
    { 0x23c, "Refresh", "Actualiser" },
    { 0x307, "Copy", "Copier" },
    { 0x264, "Save as", "Enregistrer sous" },
    { 0x26b, "Border", "Bordure" },
    { 0x26c, "Size", "Taille" },
    { 0x25f, "Save the picture", "Enregistrer l'image" },
    { 0x260, "PNG picture (*.png);;BMP picture (*.bmp);;JPEG picture (*.jpg)",
      "Image PNG (*.png);;Image BMP (*.bmp);;Image JPEG (*.jpg)" },
    { T_INSTALL, "Install a firmware…", "Installer un firmware…" },
    { T_FIRMWARE, "HP Prime G2 firmware, from Moravia", "Firmware G2, de Moravia" },
    { T_FILTER, "G2 firmware (*.zip *.img)", "Firmware G2 (*.zip *.img)" },
    { T_VIEW1, "1:1 view", "Vue 1:1" },
    { T_VIEW2, "2:1 view", "Vue 2:1" },
    { T_WELCOME,
      "No firmware installed.\n\nDownload the HP Prime G2 firmware\n"
      "from Moravia (zip or HPPrime_OS.img).\n\n"
      "Calculator > Install a firmware…\nor drop it on the window.",
      "Aucun firmware installé.\n\nTéléchargez chez Moravia le firmware\n"
      "de la HP Prime G2 (zip ou HPPrime_OS.img).\n\n"
      "Calculatrice > Installer un firmware…\nou déposez-le sur la fenêtre." },
    { T_NEW,
      "Install this firmware in a new calculator?\n"
      "Its own update program writes it in its NAND,\n"
      "before your eyes (about 2 minutes).",
      "Installer ce firmware dans une calculatrice neuve ?\n"
      "Le programme de mise à jour du firmware l'écrit dans sa NAND,\n"
      "sous vos yeux (environ 2 minutes)." },
    { T_UPDATE,
      "Install this firmware? The calculator restarts;\n"
      "its applications stay, and the NAND from before is kept.",
      "Installer ce firmware ? La calculatrice redémarre ;\n"
      "ses applications restent, et la NAND d'avant est gardée." },
    { T_ABOUT, "the HP Prime G2's firmware in QEMU.\n\n"
      "Copyright (C) 2026 Albud44.\n"
      "Free software under the GNU GPL, version 3 or later,\n"
      "WITHOUT ANY WARRANTY.\n"
      "Firmware not included; not affiliated with HP Inc. or Moravia.",
      "le firmware de la HP Prime G2 dans QEMU.\n\n"
      "Copyright (C) 2026 Albud44.\n"
      "Logiciel libre sous GNU GPL, version 3 ou ultérieure,\n"
      "SANS AUCUNE GARANTIE.\n"
      "Firmware non fourni ; sans lien avec HP Inc. ni avec Moravia." },
    { T_HELP_EMU, "HP emulator help", "Aide de l'émulateur HP" },
    { T_ABOUT_MENU, "About Emu_G2_Linux", "À propos d'Emu_G2_Linux" },
    { T_NO_USB,
      "Files are sent to the calculator over the USB link,\n"
      "which is not installed (Emu_G2_Linux-*.AppImage --install;\n"
      "it needs systemd and the dummy_hcd module).",
      "Les fichiers partent dans la calculatrice par le lien USB,\n"
      "qui n'est pas installé (Emu_G2_Linux-*.AppImage --install ;\n"
      "il faut systemd et le module dummy_hcd)." },
    { T_NOT_FOUND, "File not found", "Fichier introuvable" },
    { T_SKIN_PORTRAIT, "Portrait keyboard", "Clavier portrait" },
    { T_SKIN_LANDSCAPE, "Landscape keyboard", "Clavier paysage" },
    { T_SEND_FAILED, "sending failed", "envoi impossible" },
};

static int cur_language = LANG_EN;

void labels_language(int language)
{
    cur_language = language;
}

char *front_label(int id)
{
    unsigned i;
    char buf[16];

    for (i = 0; i < sizeof(texts) / sizeof(texts[0]); i++)
        if (texts[i].id == id)
            return strdup(cur_language == LANG_FR ? texts[i].fr
                                                  : texts[i].en);
    snprintf(buf, sizeof(buf), "#%x", id);
    return strdup(buf);
}

/* The menus' typeface: a free font of the system, the first found. */
const char *front_font_path(void)
{
    static const char *const known[] = {
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/google-noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
    };
    static char found[1024];
    unsigned i;
    FILE *p;

    if (found[0])
        return found;
    for (i = 0; i < sizeof(known) / sizeof(known[0]); i++)
        if (access(known[i], R_OK) == 0) {
            snprintf(found, sizeof(found), "%s", known[i]);
            return found;
        }
    /* else what fontconfig gives for a sans-serif */
    p = popen("fc-match -f '%{file}' sans-serif:fontformat=TrueType 2>/dev/null",
              "r");
    if (p) {
        if (!fgets(found, sizeof(found), p))
            found[0] = 0;
        pclose(p);
    }
    return found;
}

/* ---- settings ------------------------------------------------------------ */

#define MAX_CONF 32
static struct { char key[32], value[256]; } conf[MAX_CONF];
static int n_conf;
static char *conf_path;

void conf_load(const char *path)
{
    FILE *f;
    char line[300];

    free(conf_path);
    conf_path = strdup(path);
    n_conf = 0;
    if (!(f = fopen(path, "r")))
        return;
    while (n_conf < MAX_CONF && fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');

        if (!eq || eq - line >= (int)sizeof(conf[0].key))
            continue;
        *eq = 0;
        eq[1 + strcspn(eq + 1, "\n")] = 0;
        snprintf(conf[n_conf].key, sizeof(conf[0].key), "%s", line);
        snprintf(conf[n_conf].value, sizeof(conf[0].value), "%s", eq + 1);
        n_conf++;
    }
    fclose(f);
}

const char *conf_get_str(const char *key, const char *def)
{
    int i;

    for (i = 0; i < n_conf; i++)
        if (!strcmp(conf[i].key, key))
            return conf[i].value;
    return def;
}

void conf_set_str(const char *key, const char *v)
{
    FILE *f;
    int i;

    for (i = 0; i < n_conf && strcmp(conf[i].key, key); i++)
        ;
    if (i == MAX_CONF)
        return;
    if (i == n_conf) {
        snprintf(conf[i].key, sizeof(conf[0].key), "%s", key);
        n_conf++;
    }
    snprintf(conf[i].value, sizeof(conf[0].value), "%s", v);
    if (!conf_path || !(f = fopen(conf_path, "w")))
        return;
    for (i = 0; i < n_conf; i++)
        fprintf(f, "%s=%s\n", conf[i].key, conf[i].value);
    fclose(f);
}

int conf_get_int(const char *key, int def)
{
    const char *v = conf_get_str(key, NULL);

    return v ? atoi(v) : def;
}

void conf_set_int(const char *key, int v)
{
    char buf[16];

    snprintf(buf, sizeof(buf), "%d", v);
    conf_set_str(key, buf);
}

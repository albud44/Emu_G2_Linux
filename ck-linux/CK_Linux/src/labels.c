/*
 * labels.c - ck-linux's texts in English and French (labels.h).
 */
#include <stdlib.h>
#include <string.h>

#include "labels.h"
#include "log.h"

static int french;

/* The French of the CK's text numbers the interface uses. */
static const struct { int id; const char *fr; } fr_texts[] = {
    { 0x5, "Édition" },
    { 0xe, "Copier" },
    { 0x10, "Enregistrer" },
    { 0x11, "Réinitialiser" },
    { 0x13, "Envoyer" },
    { 0x14, "Démarrer" },
    { 0x15, "Bibliothèque d'applications" },
    { 0x16, "Par ordre alphabétique" },
    { 0x17, "Par ordre chronologique" },
    { 0x1a, "Programme" },
    { 0x1d, "Tout" },
    { 0x21, "Supprimer" },
    { 0x29, "Coller" },
    { 0x3c, "Effacer" },
    { 0x3d, "Couper" },
    { 0x203, "Variables" },
    { 0x206, "Quitter" },
    { 0x211, "Fichier de sauvegarde" },
    { 0x212, "Sauvegarde" },
    { 0x215, "Restauration" },
    { 0x216, "Propriétés" },
    { 0x217, "Préférences" },
    { 0x218, "Sondage" },
    { 0x21a, "Modes examen" },
    { 0x223, "Dossier de travail :" },
    { 0x226, "Contenu" },
    { 0x227, "Calculatrices" },
    { 0x22b, "Sondages" },
    { 0x22d, "Kit de connexion HP Prime" },
    { 0x230, "À propos de" },
    { 0x231, "Mettre à jour la calculatrice" },
    { 0x232, "Aller sur HPCalcs.com" },
    { 0x235, "Tout enregistrer" },
    { 0x237, "Fichier" },
    { 0x239, "Ouvrir" },
    { 0x23a, "Capture d'écran" },
    { 0x23b, "Moniteur" },
    { 0x23c, "Actualiser" },
    { 0x23d, "Cloner à partir d'ici" },
    { 0x23f, "Envoyer à la classe" },
    { 0x240, "Rechercher une mise à jour" },
    { 0x241, "Fenêtre" },
    { 0x25f, "Enregistrer l'image" },
    { 0x260, "Image PNG (*.png)" },
    { 0x261, "Taille de l'image" },
    { 0x262, "Envoyer un message" },
    { 0x263, "Copier dans le presse-papiers" },
    { 0x264, "Enregistrer sous" },
    { 0x265, "Projeter" },
    { 0x266, "Grande" },
    { 0x267, "Moyenne" },
    { 0x268, "Petite" },
    { 0x26a, "Fermer" },
    { 0x28f, "Configurations d'examen" },
    { 0x293, "Guide de l'utilisateur" },
    { 0x294, "Tout fermer" },
    { 0x295, "Mosaïque" },
    { 0x296, "Cascade" },
    { 0x29f, "Suivante" },
    { 0x2a0, "Précédente" },
    { 0x2a1, "Messages" },
    { 0x2c5, "Actualisation automatique" },
    { 0x2c7, "Dossier" },
    { 0x2c8, "Note" },
    { 0x2c9, "Nouveau dossier" },
    { 0x2cf, "Très petite" },
    { 0x2d0, "Ajouter un fichier" },
    { 0x2d2, "Ajouter une icône" },
    { 0x2d4, "Supprimer ce fichier ?" },
    { 0x2d5, "Fichiers" },
    { 0x2d6, "Documentation" },
    { 0x2e2, "Local" },
    { 0x2e3, "Sans fil" },
    { 0x2e4, "Réseau" },
    { 0x2e5, "USB" },
    { 0x2ec, "Émulateur" },
    { 0x2ef, "Ajouter un fond" },
    { 0x2f6, "Créer un élément" },
    { 0x300, "Aucune calculatrice connectée" },
    { 0x601, "Complexes" },
    { 0x602, "Listes" },
    { 0x607, "Réels" },
    { 0x60d, "Variables du CAS" },
    { 0x614, "Aide" },
    { 0x621, "Programmes" },
    { 0x622, "Notes" },
    { 0x623, "Matrices" },
    { 0xc31, "Mode examen" },
    { 0xc3b, "Langue" },
    { 0xcc9, "Mode surveillant" },
    { 0x1207, "Ordre de tri" },
    { 0x1c52, "Arrêter" },
    { 0x3201, "Nouveau" },
    { 0x3213, "Renommer" },
    { 0x3215, "Nouveau nom" },
};

/* The built-in applications, as a calculator names them ("&" first), and
   how they are shown. */
static const struct { const char *name, *en, *fr; } apps[] = {
    { "&Function", "Function", "Fonction" },
    { "&Solve", "Solve", "Résoudre" },
    { "&Statistics 1Var", "Statistics 1Var", "Statistiques 1Var" },
    { "&Statistics 2Var", "Statistics 2Var", "Statistiques 2Var" },
    { "&Inference", "Inference", "Inférence" },
    { "&Parametric", "Parametric", "Paramétrique" },
    { "&Polar", "Polar", "Polaire" },
    { "&Sequence", "Sequence", "Suites" },
    { "&Finance", "Finance", "Finance" },
    { "&Linear Solver", "Linear Solver", "Solveur linéaire" },
    { "&Triangle Solver", "Triangle Solver", "Solveur de triangle" },
    { "&Data Streamer", "Data Streamer", "Data Streamer" },
    { "&Geometry", "Geometry", "Géométrie" },
    { "&Spreadsheet", "Spreadsheet", "Tableur" },
    { "&Advanced Graphing", "Advanced Graphing", "Graphiques avancés" },
    { "&Graph 3D", "Graph 3D", "Graphique 3D" },
    { "&Explorer", "Explorer", "Explorateur" },
    { "&Python", "Python", "Python" },
};

void labels_set_language(int language)
{
    french = language == 3;
}

int labels_french(void)
{
    return french;
}

static char *copy(const char *s)
{
    char *c = strdup(s);

    if (!c)
        fatal("out of memory");
    return c;
}

char *label(const char *english, int id)
{
    size_t i;

    if (french)
        for (i = 0; i < sizeof(fr_texts) / sizeof(fr_texts[0]); i++)
            if (fr_texts[i].id == id)
                return copy(fr_texts[i].fr);
    return copy(english);
}

char *label_app(const char *name)
{
    size_t i;

    for (i = 0; i < sizeof(apps) / sizeof(apps[0]); i++)
        if (!strcmp(apps[i].name, name))
            return copy(french ? apps[i].fr : apps[i].en);
    return NULL;
}

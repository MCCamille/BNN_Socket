#include <stdio.h>       /* printf, sprintf */
#include <stdlib.h>      /* rand, strtol */
#include <string.h>      /* strlen */
#include <ctype.h>       /* toupper */
#include "grille.h"


/* Remplit la grille de '.' (case jamais jouée). */
void init_grille(char g[N][N]) {
    for (int l = 0; l < N; l++)
        for (int c = 0; c < N; c++)
            g[l][c] = '.';
}

/* Couleurs ANSI */
#define TEXTE_GRIS  "\033[90m"
#define TEXTE_ROUGE "\033[91;1m"
#define TEXTE_BLEU  "\033[94;1m"
#define BANNIERE    "\033[41;97;1m"                     /* fond rouge, texte blanc gras */
#define RESET       "\033[0m"

/* Chaque case fait 2 caractères de large sur 1 ligne. */
#define LARGEUR_CASE 2
#define LARGEUR_ETIQ 3                                   /* "10 " */
#define LARGEUR_GRILLE (LARGEUR_ETIQ + N * LARGEUR_CASE)
#define ECART "      "                                   /* espace entre les 2 grilles */

/* Affiche un message bien visible (bandeau rouge) quand un bateau coule. */
static void message_coule(const char *texte) {
    printf("\n" BANNIERE "  %s  " RESET "\n\n", texte);
}

/* Identifiant du bateau (0..4) ou -1. */
static int id_bateau(char v) {
    if (v >= 'a' && v <= 'e') return v - 'a';
    if (v >= 'A' && v <= 'E') return v - 'A';
    return -1;
}

/* Vrai si le bateau de la case (l, c) est vertical : une case voisine
 * (au-dessus ou en dessous) appartient au même bateau. */
static int est_vertical(char g[N][N], int l, int c) {
    char haut = (l > 0)     ? g[l - 1][c] : 0;
    char bas  = (l < N - 1) ? g[l + 1][c] : 0;
    int id = id_bateau(g[l][c]);
    return (id_bateau(haut) == id || id_bateau(bas) == id);
}

/* Affiche la case (l, c).
 * Un bateau est un trait gras gris : "━━" à l'horizontale, "┃" à la verticale
 * (même épaisseur dans les deux sens, cases d'un même bateau collées).
 * Un bateau touché ou coulé est une croix rouge : au coulé, la couleur ne
 * change pas, un message est affiché à la place. */
static void afficher_case(char g[N][N], int l, int c) {
    char v = g[l][c];

    if (v >= 'a' && v <= 'e') {                          /* bateau intact : trait gris */
        if (est_vertical(g, l, c))
            printf(TEXTE_GRIS "┃ " RESET);
        else
            printf(TEXTE_GRIS "━━" RESET);
    }
    else if ((v >= 'A' && v <= 'E') || v == 'X' || v == '#') {   /* touché / coulé : croix rouge */
        printf(TEXTE_ROUGE "X " RESET);
    }
    else if (v == 'O') {                                 /* tir à l'eau : rond bleu */
        printf(TEXTE_BLEU "● " RESET);
    }
    else {                                               /* case vide : point */
        printf(TEXTE_GRIS ". " RESET);
    }
}

/* Affiche un texte centré dans une zone de 'largeur' caractères */
static void afficher_centre(const char *s, int largeur) {
    int len = (int)strlen(s);
    int gauche = (largeur - len) / 2;
    int droite = largeur - len - gauche;
    printf("%*s%s%*s", gauche, "", s, droite, "");
}

/* Affiche la ligne des lettres de colonnes d'une grille */
static void afficher_lettres(void) {
    printf("%*s", LARGEUR_ETIQ, "");
    for (int c = 0; c < N; c++)
        printf("%c ", 'A' + c);
}

/* Affiche une ligne (numéro + cases) d'une grille */
static void afficher_ligne(char g[N][N], int l) {
    printf("%2d ", l + 1);
    for (int c = 0; c < N; c++)
        afficher_case(g, l, c);
}

/* Affiche le titre général */
static void afficher_titre(void) {
    int total = 2 * LARGEUR_GRILLE + (int)strlen(ECART);
    printf("\n");
    afficher_centre("BATAILLE NAVALE", total);
    printf("\n\n");
}

/* Affiche la légende */
static void afficher_legende(void) {
    printf("\n");
    printf("  " TEXTE_GRIS "━━" RESET " bateau   ");
    printf(TEXTE_ROUGE "X " RESET " touché   ");
    printf(TEXTE_BLEU "● " RESET " à l'eau   ");
    printf(TEXTE_GRIS ". " RESET " vide\n\n");
}

/* Affiche deux grilles côte à côte : bateaux (gauche) et tirs (droite). */
void afficher_jeu(char bateaux[N][N], char tirs[N][N]) {
    afficher_titre();

    afficher_centre("BATEAUX", LARGEUR_GRILLE);
    printf(ECART);
    afficher_centre("TIRS", LARGEUR_GRILLE);
    printf("\n\n");

    afficher_lettres();
    printf(ECART);
    afficher_lettres();
    printf("\n");

    for (int l = 0; l < N; l++) {
        afficher_ligne(bateaux, l);
        printf(ECART);
        afficher_ligne(tirs, l);
        printf("\n");
    }

    afficher_legende();
}

/* Affiche une seule grille (même style, sans lignes de séparation). */
void afficher_grille(char g[N][N]) {
    printf("\n");
    afficher_centre("BATAILLE NAVALE", LARGEUR_GRILLE);
    printf("\n\n");
    afficher_lettres();
    printf("\n");
    for (int l = 0; l < N; l++) {
        afficher_ligne(g, l);
        printf("\n");
    }
    afficher_legende();
}


/* Convertit un texte en coordonnées : "B7" -> ligne=6, col=1.
 * Retourne 0 si la case est valide, -1 sinon. */
int parse_case(const char *s, int *ligne, int *col) {
    if (s == NULL || strlen(s) < 2) return -1;

    char lettre = toupper((unsigned char)s[0]);
    if (lettre < 'A' || lettre > 'J') return -1;

    char *fin;
    long num = strtol(s + 1, &fin, 10);
    if (fin == s + 1) return -1;                          /* pas de chiffre */
    while (*fin == '\n' || *fin == '\r' || *fin == ' ') fin++;
    if (*fin != '\0') return -1;                          /* caractères en trop */
    if (num < 1 || num > N) return -1;

    *col = lettre - 'A';
    *ligne = (int)num - 1;
    return 0;
}

/* Inverse de parse_case : ligne=6, col=1 -> "B7". buf doit faire au moins 4 octets. */
void case_vers_texte(int ligne, int col, char *buf) {
    sprintf(buf, "%c%d", 'A' + col, ligne + 1);
}

/* Place les bateaux au hasard, sans chevauchement. */
void placer_bateaux(char g[N][N]) {
    int tailles[] = {5, 4, 3, 3, 2};
    init_grille(g);

    for (int b = 0; b < 5; b++) {
        int t = tailles[b];
        int place = 0;
        while (!place) {
            int horiz = rand() % 2;
            int l = rand() % (horiz ? N : N - t + 1);
            int c = rand() % (horiz ? N - t + 1 : N);

            int libre = 1;
            for (int i = 0; i < t; i++)
                if (g[l + (horiz ? 0 : i)][c + (horiz ? i : 0)] != '.')
                    libre = 0;

            if (libre) {
                for (int i = 0; i < t; i++)
                    g[l + (horiz ? 0 : i)][c + (horiz ? i : 0)] = 'a' + b;          /* 'a' à 'e' : numéro du bateau */
                place = 1;
            }
        }
    }
}

/* Tir adverse sur mes bateaux. Écrit dans res (LG_RES octets) :
 * "O" à l'eau, "X" touché, "C B7 B9" coulé (première et dernière case). */
void recevoir_tir(char g[N][N], int l, int c, char *res) {
    char v = g[l][c];

    if (v < 'a' || v > 'e') {
        if (v == '.') g[l][c] = 'O';
        strcpy(res, (g[l][c] == 'O') ? "O" : "X");
        return;
    }

    g[l][c] = toupper((unsigned char)v);          /* case touchée */

    for (int i = 0; i < N; i++)                   /* reste-t-il une case intacte ? */
        for (int j = 0; j < N; j++)
            if (g[i][j] == v) {
                strcpy(res, "X");
                return;
            }

    /* Coulé : on remplace tout le bateau par '#' et on retient ses extrémités */
    int l1 = -1, c1 = -1, l2 = -1, c2 = -1;
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            if (g[i][j] == toupper((unsigned char)v)) {
                g[i][j] = '#';
                if (l1 < 0) { l1 = i; c1 = j; }
                l2 = i; c2 = j;
            }

    char debut[4], fin[4];
    case_vers_texte(l1, c1, debut);
    case_vers_texte(l2, c2, fin);
    snprintf(res, LG_RES, "C %s %s", debut, fin);

    char msg[80];
    snprintf(msg, sizeof msg, "UN DE VOS BATEAUX A COULE (%s - %s)", debut, fin);
    message_coule(msg);
}

/* Reporte sur ma grille de tirs le résultat de mon tir en (l, c).
 * Retourne 0 si le résultat est compris, -1 sinon. */
int noter_resultat(char g[N][N], int l, int c, const char *res) {
    if (strcmp(res, "O") == 0) {
        g[l][c] = 'O';
        printf("À l'eau.\n");
    } else if (strcmp(res, "X") == 0) {
        g[l][c] = 'X';
        printf("Touché !\n");
    } else {
        char debut[4], fin[4];
        int l1, c1, l2, c2;
        if (sscanf(res, "C %3s %3s", debut, fin) != 2 ||
            parse_case(debut, &l1, &c1) < 0 || parse_case(fin, &l2, &c2) < 0)
            return -1;
        for (int i = l1; i <= l2; i++)
            for (int j = c1; j <= c2; j++)
                g[i][j] = '#';
        char msg[80];
        snprintf(msg, sizeof msg, "TOUCHE COULE ! Bateau de %s a %s", debut, fin);
        message_coule(msg);
    }
    return 0;
}

/* Retourne 1 s'il ne reste plus aucune case de bateau intacte. */
int tous_coules(char g[N][N]) {
    for (int l = 0; l < N; l++)
        for (int c = 0; c < N; c++)
            if (g[l][c] >= 'a' && g[l][c] <= 'e') return 0;
    return 1;
}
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

/* Affiche un symbole selon le contenu de la case (couleurs ANSI). */
static void afficher_case(char v) {
    if (v >= 'a' && v <= 'e')      printf("\033[90m▒\033[0m ");   /* bateau : gris */
    else if (v >= 'A' && v <= 'E') printf("\033[31mX\033[0m ");   /* touché : croix */
    else if (v == 'X')             printf("\033[31mX\033[0m ");
    else if (v == 'O')             printf("\033[34mO\033[0m ");   /* à l'eau : rond */
    else if (v == '#')             printf("\033[41;97m#\033[0m ");/* coulé : fond rouge */
    else                           printf(". ");
}

/* Affiche la grille : lettres des colonnes en haut, numéros de lignes à gauche. */
void afficher_grille(char g[N][N]) {
    printf("\n    A B C D E F G H I J\n");
    for (int l = 0; l < N; l++) {
        printf("%2d  ", l + 1);
        for (int c = 0; c < N; c++)
            afficher_case(g[l][c]);
        printf("\n");
    }
    printf("\n");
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
        printf("*** TOUCHÉ COULÉ ! Bateau de %s à %s ***\n", debut, fin);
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

/* Affiche les deux grilles : bateaux puis tirs. */
void afficher_jeu(char bateaux[N][N], char tirs[N][N]) {
    printf("\n--- Mes bateaux ---");
    afficher_grille(bateaux);
    printf("--- Mes tirs ---");
    afficher_grille(tirs);
    printf("▒ bateau   X touché   O à l'eau   # coulé\n\n");
}
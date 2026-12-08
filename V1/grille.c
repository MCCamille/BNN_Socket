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

/* Affiche la grille : lettres des colonnes en haut, numéros de lignes à gauche. */
void afficher_grille(char g[N][N]) {
    printf("\n    A B C D E F G H I J\n");
    for (int l = 0; l < N; l++) {
        printf("%2d  ", l + 1);
        for (int c = 0; c < N; c++)
            printf("%c ", g[l][c]);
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

/* Marque une case comme jouée. */
void marquer(char g[N][N], int ligne, int col) {
    g[ligne][col] = 'X';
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
                    g[l + (horiz ? 0 : i)][c + (horiz ? i : 0)] = 'B';
                place = 1;
            }
        }
    }
}

/* Tir adverse : 'X' = bateau touché, 'O' = dans l'eau. */
void recevoir_tir(char g[N][N], int l, int c) {
    if (g[l][c] == 'B') g[l][c] = 'X';
    else if (g[l][c] == '.') g[l][c] = 'O';
}

/* Retourne 1 s'il ne reste plus aucune case de bateau intacte. */
int tous_coules(char g[N][N]) {
    for (int l = 0; l < N; l++)
        for (int c = 0; c < N; c++)
            if (g[l][c] == 'B') return 0;
    return 1;
}

/* Affiche les deux grilles : bateaux puis tirs. */
void afficher_jeu(char bateaux[N][N], char tirs[N][N]) {
    printf("\n--- Mes bateaux ---");
    afficher_grille(bateaux);
    printf("--- Mes tirs ---");
    afficher_grille(tirs);
}
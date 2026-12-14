#include <stdio.h>       /* printf, sprintf, snprintf */
#include <stdlib.h>      /* rand, strtol */
#include <string.h>      /* strlen, strcmp, strcpy */
#include <ctype.h>       /* toupper */
#include "grille.h"


/* Remplit la grille de '.' (case jamais jouée). */
void init_grille(char g[N][N]) {
    for (int l = 0; l < N; l++)
        for (int c = 0; c < N; c++)
            g[l][c] = '.';
}

/* Couleurs ANSI utilisées pour l'affichage */
#define GRIS   "\033[47m"        /* fond gris clair : barre de bateau */
#define ROUGE  "\033[31m"        /* croix rouge : touché ou coulé */
#define BLEU   "\033[34m"        /* rond bleu : à l'eau */
#define RESET  "\033[0m"

/* Numéro du bateau (0 à 4) présent sur la case, intact ('a'..'e') ou
 * touché ('A'..'E').  Retourne -1 s'il n'y a pas de bateau. */
static int id_bateau(char v) {
    if (v >= 'a' && v <= 'e') return v - 'a';
    if (v >= 'A' && v <= 'E') return v - 'A';
    return -1;
}

/* Retourne 1 si les deux cases contiennent le même bateau (pour prolonger
 * la barre grise lors de l'affichage). */
static int meme_bateau(char v1, char v2) {
    return id_bateau(v1) >= 0 && id_bateau(v1) == id_bateau(v2);
}

/* Affiche l'intérieur d'une case (3 caractères) : barre grise si bateau,
 * croix rouge si touché/coulé, rond bleu si à l'eau. */
static void afficher_case(char v) {
    const char *fond = (id_bateau(v) >= 0) ? GRIS : "";

    if ((v >= 'A' && v <= 'E') || v == 'X')
        printf("%s " ROUGE "X" RESET "%s " RESET, fond, fond);
    else if (v == 'O')
        printf(" " BLEU "O" RESET " ");
    else
        printf("%s   " RESET, fond);
}

/* Affiche le trait horizontal situé au-dessus de la ligne k (k = N : bas).
 * Entre deux cases d'un même bateau vertical, le trait est remplacé par du
 * gris pour que la barre soit continue. */
static void afficher_trait(char g[N][N], int k) {
    const char *gauche  = (k == 0) ? "┌" : (k == N) ? "└" : "├";
    const char *milieu  = (k == 0) ? "┬" : (k == N) ? "┴" : "┼";
    const char *droite  = (k == 0) ? "┐" : (k == N) ? "┘" : "┤";

    printf("    ");
    for (int c = 0; c < N; c++) {
        printf("%s", (c == 0) ? gauche : milieu);
        if (k > 0 && k < N && meme_bateau(g[k - 1][c], g[k][c]))
            printf(GRIS "   " RESET);
        else
            printf("───");
    }
    printf("%s", droite);
}

/* Affiche la ligne des lettres de colonnes (sans retour à la ligne). */
#define LARGEUR (4 + 4 * N + 1)   /* largeur visible d'une grille */
#define ECART   "      "          /* espace entre les deux grilles côte à côte */
static void afficher_entete(void) {
    printf("    ");
    for (int c = 0; c < N; c++)
        printf("  %c ", 'A' + c);
    printf(" ");
}

/* Affiche la ligne de cases l (sans retour à la ligne).  Entre deux cases
 * d'un même bateau horizontal, le trait vertical est remplacé par du gris. */
static void afficher_ligne(char g[N][N], int l) {
    printf("%3d ", l + 1);
    for (int c = 0; c < N; c++) {
        if (c > 0 && meme_bateau(g[l][c - 1], g[l][c]))
            printf(GRIS " " RESET);
        else
            printf("│");
        afficher_case(g[l][c]);
    }
    printf("│");
}

/* Affiche une grille seule : entête + traits + lignes. */
void afficher_grille(char g[N][N]) {
    afficher_entete();
    printf("\n");
    for (int l = 0; l < N; l++) {
        afficher_trait(g, l);
        printf("\n");
        afficher_ligne(g, l);
        printf("\n");
    }
    afficher_trait(g, N);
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

/* Inverse de parse_case : ligne=6, col=1 -> "B7". buf doit faire au moins
 * 4 octets.  On utilise snprintf pour taire l'analyse statique de GCC
 * (qui suppose, à tort, que `ligne` peut valoir INT_MAX). */
void case_vers_texte(int ligne, int col, char *buf) {
    snprintf(buf, 4, "%c%d", 'A' + col, ligne + 1);
}

/* Marque une case comme jouée (résultat inconnu -> 'X'). */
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
                    g[l + (horiz ? 0 : i)][c + (horiz ? i : 0)] = 'a' + b;
                place = 1;
            }
        }
    }
}

/* Tir adverse sur mes bateaux.  Écrit dans res (LG_RES octets) :
 * "O" à l'eau, "X" touché, "C B7 B9" coulé (première et dernière case). */
void recevoir_tir(char g[N][N], int l, int c, char *res) {
    char v = g[l][c];

    if (v < 'a' || v > 'e') {
        /* Case sans bateau : on marque 'O' si elle était vierge. */
        if (v == '.') g[l][c] = 'O';
        strcpy(res, (g[l][c] == 'O') ? "O" : "X");
        return;
    }

    /* Bateau touché : on passe la case en majuscule. */
    g[l][c] = toupper((unsigned char)v);

    /* Reste-t-il une case intacte de ce bateau ? */
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            if (g[i][j] == v) {
                strcpy(res, "X");
                return;
            }

    /* Coulé : on retient les extrémités du bateau pour le message. */
    int l1 = -1, c1 = -1, l2 = -1, c2 = -1;
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            if (g[i][j] == toupper((unsigned char)v)) {
                if (l1 < 0) { l1 = i; c1 = j; }
                l2 = i; c2 = j;
            }

    char debut[4], fin[4];
    case_vers_texte(l1, c1, debut);
    case_vers_texte(l2, c2, fin);
    snprintf(res, LG_RES, "C %s %s", debut, fin);
    printf(ROUGE "Touché ! Le bateau a coulé." RESET "\n");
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
        for (int i = l1; i <= l2; i++)          /* tout le bateau en croix rouges */
            for (int j = c1; j <= c2; j++)
                g[i][j] = 'X';
        printf(ROUGE "Touché ! Le bateau a coulé." RESET "\n");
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

/* Affiche deux grilles côte à côte, chacune avec son titre.
 * Utilisée par afficher_jeu (joueur) et afficher_spectateur (V3). */
static void afficher_cote_a_cote(char g1[N][N], const char *titre1,
                                 char g2[N][N], const char *titre2) {
    printf("\n%-*s" ECART "%s\n", LARGEUR, titre1, titre2);

    afficher_entete();
    printf(ECART);
    afficher_entete();
    printf("\n");

    for (int l = 0; l < N; l++) {
        afficher_trait(g1, l);
        printf(ECART);
        afficher_trait(g2, l);
        printf("\n");

        afficher_ligne(g1, l);
        printf(ECART);
        afficher_ligne(g2, l);
        printf("\n");
    }
    afficher_trait(g1, N);
    printf(ECART);
    afficher_trait(g2, N);
    printf("\n\n");

    printf(GRIS " " RESET " bateau   " ROUGE "X" RESET " touché/coulé   "
           BLEU "O" RESET " à l'eau\n\n");
}

/* Affiche les deux grilles côte à côte : bateaux à gauche, tirs à droite. */
void afficher_jeu(char bateaux[N][N], char tirs[N][N]) {
    afficher_cote_a_cote(bateaux, "     --- Mes bateaux ---",
                         tirs,    "     --- Mes tirs ---");
}

/* V3 : affiche les grilles de tirs des deux joueurs côte à côte (vue du
 * spectateur, qui ne connaît pas la position des bateaux). */
void afficher_spectateur(char tirsJ1[N][N], char tirsJ2[N][N]) {
    afficher_cote_a_cote(tirsJ1, "     --- Tirs du joueur 1 ---",
                         tirsJ2, "     --- Tirs du joueur 2 ---");
}
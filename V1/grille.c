#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define N 10

char grille[N][N];

void init_grille(void) {
    for (int l = 0; l < N; l++)
        for (int c = 0; c < N; c++)
            grille[l][c] = '.';
}

void afficher_grille(void) {
    printf("\n    A B C D E F G H I J\n");
    for (int l = 0; l < N; l++) {
        printf("%2d  ", l + 1);
        for (int c = 0; c < N; c++)
            printf("%c ", grille[l][c]);
        printf("\n");
    }
}

/* "B7" -> ligne=6, col=1. Retourne 0 si valide, -1 sinon. */
int parse_case(const char *s, int *ligne, int *col) {
    if (s == NULL || strlen(s) < 2) return -1;

    char lettre = toupper((unsigned char)s[0]);
    if (lettre < 'A' || lettre > 'J') return -1;

    char *fin;
    long num = strtol(s + 1, &fin, 10);
    if (fin == s + 1) return -1;                      // pas de chiffre
    while (*fin == '\n' || *fin == '\r' || *fin == ' ') fin++;
    if (*fin != '\0') return -1;                      // caractères en trop
    if (num < 1 || num > N) return -1;

    *col = lettre - 'A';
    *ligne = (int)num - 1;
    return 0;
}

/* Inverse : ligne=6, col=1 -> "B7" */
void case_vers_texte(int ligne, int col, char *buf) {
    sprintf(buf, "%c%d", 'A' + col, ligne + 1);
}

/* Demande une case jusqu'à ce qu'elle soit valide ET jamais jouée. */
void saisir_case(char *buf, int *ligne, int *col) {
    char saisie[32];
    while (1) {
        printf("Case à attaquer (ex: B7) : ");
        if (fgets(saisie, sizeof(saisie), stdin) == NULL) exit(0);

        if (parse_case(saisie, ligne, col) < 0)
            printf("Case invalide.\n");
        else if (grille[*ligne][*col] != '.')
            printf("Case déjà jouée.\n");
        else {
            case_vers_texte(*ligne, *col, buf);
            return;
        }
    }
}

/* Tire une case au hasard parmi celles jamais jouées. */
void tirer_case(char *buf, int *ligne, int *col) {
    do {
        *ligne = rand() % N;
        *col = rand() % N;
    } while (grille[*ligne][*col] != '.');
    case_vers_texte(*ligne, *col, buf);
}

void marquer(int ligne, int col) {
    grille[ligne][col] = 'X';
}
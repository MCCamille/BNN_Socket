#ifndef GRILLE_H
#define GRILLE_H

#define N 10             /* taille de la grille : N x N */
#define LG_RES 16        /* taille du texte résultat d'un tir */
#define VIDE '.'       /* case jamais jouée */

/* Remplit la grille de '.' (case jamais jouée). */
void init_grille(char g[N][N]);

/* Affiche la grille : lettres des colonnes en haut, numéros de lignes à gauche. */
void afficher_grille(char g[N][N]);

/* Convertit un texte en coordonnées : "B7" -> ligne=6, col=1.
 * Retourne 0 si la case est valide, -1 sinon. */
int parse_case(const char *s, int *ligne, int *col);

/* Inverse de parse_case : ligne=6, col=1 -> "B7". buf doit faire au moins 4 octets. */
void case_vers_texte(int ligne, int col, char *buf);

/* Place les bateaux au hasard, sans chevauchement. */
void placer_bateaux(char g[N][N]);

/* Tir adverse sur mes bateaux. Écrit dans res (LG_RES octets) :
 * "O" à l'eau, "X" touché, "C B7 B9" coulé (première et dernière case). */
void recevoir_tir(char g[N][N], int l, int c, char *res);

/* Reporte sur ma grille de tirs le résultat de mon tir en (l, c).
 * Retourne 0 si le résultat est compris, -1 sinon. */
int noter_resultat(char g[N][N], int l, int c, const char *res);

/* Retourne 1 s'il ne reste plus aucune case de bateau intacte. */
int tous_coules(char g[N][N]);

/* Affiche les deux grilles : bateaux puis tirs. */
void afficher_jeu(char bateaux[N][N], char tirs[N][N]);

#endif
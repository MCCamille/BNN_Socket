#ifndef GRILLE_H
#define GRILLE_H

#include <stddef.h>       /* size_t, pour snprintf partout */

#define N 10               /* taille de la grille : N x N */
#define LG_RES 16          /* taille max d'un résultat de tir :
                            * "O", "X" ou "C B7 B9" + '\0' */

/* Remplit la grille de '.' (case jamais jouée). */
void init_grille(char g[N][N]);

/* Affiche une grille seule (lettre des colonnes en haut, numéros de lignes
 * à gauche).  Surtout utile pour le debug ; en jeu on préfère afficher_jeu. */
void afficher_grille(char g[N][N]);

/* Convertit un texte en coordonnées : "B7" -> ligne=6, col=1.
 * Retourne 0 si la case est valide, -1 sinon. */
int parse_case(const char *s, int *ligne, int *col);

/* Inverse de parse_case : ligne=6, col=1 -> "B7". buf doit faire au moins
 * 4 octets. */
void case_vers_texte(int ligne, int col, char *buf);

/* Marque une case de la grille de tirs comme jouée sans connaître le
 * résultat (par défaut 'X').  En V2 on préfère utiliser noter_resultat
 * qui distingue eau / touché / coulé. */
void marquer(char g[N][N], int ligne, int col);

/* Place les 5 bateaux (5, 4, 3, 3, 2) au hasard, sans chevauchement.
 * Les cases bateaux sont étiquetées 'a'..'e' (un bateau par lettre). */
void placer_bateaux(char g[N][N]);

/* Tir adverse sur ma grille de bateaux.  Écrit dans res (LG_RES octets) :
 *   "O"           à l'eau
 *   "X"           touché (mais pas coulé)
 *   "C B7 B9"     coulé : première et dernière case du bateau
 * Met à jour la grille : majuscule pour une case touchée, 'O' pour l'eau. */
void recevoir_tir(char g[N][N], int l, int c, char *res);

/* Reporte sur ma grille de tirs le résultat d'un tir que j'ai envoyé en
 * (l, c).  res est la chaîne produite par recevoir_tir côté adversaire.
 * Retourne 0 si le résultat est compris, -1 sinon. */
int noter_resultat(char g[N][N], int l, int c, const char *res);

/* Retourne 1 s'il ne reste plus aucune case de bateau intacte. */
int tous_coules(char g[N][N]);

/* Affiche les deux grilles côte à côte : bateaux à gauche, tirs à droite. */
void afficher_jeu(char bateaux[N][N], char tirs[N][N]);

/* V3 : affiche côte à côte les grilles de tirs des joueurs 1 et 2
 * (vue du spectateur). */
void afficher_spectateur(char tirsJ1[N][N], char tirsJ2[N][N]);

#endif
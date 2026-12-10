#include <stdio.h>
#include <stdlib.h>      /* exit, srand */
#include <unistd.h>      /* close, getpid */
#include <string.h>      /* memset, strncpy, strlen, strcmp, strchr */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>  /* struct sockaddr_in */
#include <arpa/inet.h>   /* htons, inet_aton */
#include <time.h>        /* time */

#include "grille.h"      /* N, LG_RES et fonctions de grille */

#define LG_MESSAGE 32    /* taille fixe de tous les messages échangés */


/* =====================================================================
 * Fonctions réseau
 * ===================================================================== */

int envoyer(int sock, const char *msg) {
    char buf[LG_MESSAGE];
    memset(buf, 0, LG_MESSAGE);
    strncpy(buf, msg, LG_MESSAGE - 1);

    int total = 0;
    while (total < LG_MESSAGE) {
        int n = send(sock, buf + total, LG_MESSAGE - total, 0);
        if (n <= 0) return n;
        total += n;
    }
    return total;
}

int recevoir(int sock, char *buf) {
    int total = 0;
    while (total < LG_MESSAGE) {
        int n = recv(sock, buf + total, LG_MESSAGE - total, 0);
        if (n <= 0) return n;
        total += n;
    }
    buf[LG_MESSAGE - 1] = '\0';
    return total;
}


/* =====================================================================
 * Saisie (propre au client)
 * ===================================================================== */

/* Demande une case à l'utilisateur jusqu'à ce qu'elle soit valide ET jamais jouée. */
static void saisir_case(char g[N][N], char *buf, int *ligne, int *col) {
    char saisie[32];
    while (1) {
        printf("Case à attaquer (ex: B7) : ");
        fflush(stdout);
        if (fgets(saisie, sizeof(saisie), stdin) == NULL) {
            printf("\nFin de la saisie, au revoir.\n");
            exit(0);
        }

        if (strchr(saisie, '\n') == NULL) {
            int ch;
            while ((ch = getchar()) != '\n' && ch != EOF);
        }

        if (parse_case(saisie, ligne, col) < 0)
            printf("Case invalide.\n");
        else if (g[*ligne][*col] != '.')
            printf("Case déjà jouée.\n");
        else {
            case_vers_texte(*ligne, *col, buf);
            return;
        }
    }
}

/* Marque une case comme jouée (le protocole actuel ne renvoie pas le résultat du tir). */
static void marquer(char g[N][N], int ligne, int col) {
    g[ligne][col] = 'X';
}


/* =====================================================================
 * Programme principal
 * ===================================================================== */

int main(int argc, char *argv[]) {
    int descripteurSocket;
    struct sockaddr_in sockaddrDistant;
    socklen_t longueurAdresse;

    char ip_dest[16];
    int port_dest;

    char buffer[LG_MESSAGE];
    char maCase[LG_MESSAGE];
    char tirs[N][N];
    int l, c;
    char bateaux[N][N];
    int numJoueur;
    int monTour;
    char msgFin[LG_MESSAGE];
    char res[LG_RES];                          /* résultat du tir reçu (O, X ou C ...) */

    if (argc > 2) {
        strncpy(ip_dest, argv[1], 15);
        ip_dest[15] = '\0';
        sscanf(argv[2], "%d", &port_dest);
    } else {
        printf("USAGE : %s ip port\n", argv[0]);
        printf("  ex  : %s 127.0.0.1 5000\n", argv[0]);
        exit(-1);
    }

    descripteurSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (descripteurSocket < 0) {
        perror("Erreur en création de la socket...");
        exit(-1);
    }

    longueurAdresse = sizeof(sockaddrDistant);
    memset(&sockaddrDistant, 0x00, longueurAdresse);
    sockaddrDistant.sin_family = AF_INET;
    sockaddrDistant.sin_port = htons(port_dest);
    if (inet_aton(ip_dest, &sockaddrDistant.sin_addr) == 0) {
        fprintf(stderr, "Adresse IP invalide : %s\n", ip_dest);
        close(descripteurSocket);
        exit(-1);
    }

    if (connect(descripteurSocket, (struct sockaddr *)&sockaddrDistant, longueurAdresse) == -1) {
        perror("Erreur de connexion avec le serveur distant...");
        close(descripteurSocket);
        exit(-2);
    }
     if (envoyer(descripteurSocket, "CODE bataille42") <= 0) {
        printf("Impossible d'envoyer le code au serveur.\n");
        close(descripteurSocket);
        exit(EXIT_FAILURE);
    }

    char reponse[64];
    int lus = recevoir(descripteurSocket, reponse);
    if (lus <= 0 || strcmp(reponse, "OK") != 0) {
        printf("Connexion refusée par le serveur.\n");
        close(descripteurSocket);
        exit(EXIT_FAILURE);
    }
    printf("Code accepté, en attente du début de la partie...\n");
    
    printf("Connexion au serveur %s:%d réussie !\n", ip_dest, port_dest);
    printf("En attente du début de la partie...\n");

    if (recevoir(descripteurSocket, buffer) <= 0) {
        fprintf(stderr, "Le serveur a fermé la connexion avant le début de la partie.\n");
        close(descripteurSocket);
        exit(-3);
    }
    if (strcmp(buffer, "start 1") == 0) {
        numJoueur = 1;
    } else if (strcmp(buffer, "start 2") == 0) {
        numJoueur = 2;
    } else {
        fprintf(stderr, "Message inattendu : \"%s\" (\"start 1\" ou \"start 2\" attendu).\n", buffer);
        close(descripteurSocket);
        exit(-4);
    }
    monTour = (numJoueur == 1);
    printf("La partie commence ! Tu es le joueur %d.\n", numJoueur);

    srand(time(NULL) ^ getpid());
    placer_bateaux(bateaux);
    init_grille(tirs);
    afficher_jeu(bateaux, tirs);

    while (1) {
        if (monTour) {
            saisir_case(tirs, maCase, &l, &c);
            if (envoyer(descripteurSocket, maCase) <= 0) {
                fprintf(stderr, "Impossible d'envoyer la case au serveur.\n");
                break;
            }
            marquer(tirs, l, c);
            afficher_jeu(bateaux, tirs);
        }
        monTour = 1;
        printf("Attente de l'adversaire...\n");

        if (recevoir(descripteurSocket, buffer) <= 0) {
            printf("Connexion perdue avec le serveur.\n");
            break;
        }

        if (strcmp(buffer, "1wins") == 0 || strcmp(buffer, "2wins") == 0) {
            printf("Tu as gagné !\n");
            break;
        }

        if (strncmp(buffer, "continue ", 9) != 0 ||
            parse_case(buffer + 9, &l, &c) < 0) {
            fprintf(stderr, "Message inattendu : \"%s\"\n", buffer);
            break;
        }

        printf("L'adversaire a tiré en %s\n", buffer + 9);
        recevoir_tir(bateaux, l, c, res);
        afficher_jeu(bateaux, tirs);

        if (tous_coules(bateaux)) {
            snprintf(msgFin, sizeof(msgFin), "%dwins", 3 - numJoueur);
            envoyer(descripteurSocket, msgFin);
            printf("Tu as perdu.\n");
            break;
        }
    }

    close(descripteurSocket);
    return 0;
}
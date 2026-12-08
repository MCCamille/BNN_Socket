#include <stdio.h>
#include <stdlib.h>      /* exit */
#include <unistd.h>      /* close */
#include <string.h>      /* memset, strncpy, strlen, strcmp, strchr */
#include <ctype.h>       /* toupper */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>  /* struct sockaddr_in */
#include <arpa/inet.h>   /* htons, inet_aton */

#include <time.h>        /* time */
#include "grille.h"

#define LG_MESSAGE 32    /* taille fixe de tous les messages échangés */


/* =====================================================================
 * Fonctions réseau
 * ===================================================================== */

/* Envoie exactement LG_MESSAGE octets : le message suivi de '\0'.
 * TCP peut n'envoyer qu'une partie des octets : on boucle jusqu'à tout envoyer.
 * Retourne le nombre d'octets envoyés, ou <= 0 en cas d'erreur. */
int envoyer(int sock, const char *msg) {
    char buf[LG_MESSAGE];
    memset(buf, 0, LG_MESSAGE);
    strncpy(buf, msg, LG_MESSAGE - 1);

    int total = 0;
    while (total < LG_MESSAGE) {
        int n = send(sock, buf + total, LG_MESSAGE - total, 0);
        if (n <= 0) return n;          /* erreur ou socket fermée */
        total += n;
    }
    return total;
}

/* Reçoit exactement LG_MESSAGE octets dans buf (tableau de taille LG_MESSAGE).
 * TCP peut livrer un message en plusieurs morceaux : on boucle jusqu'à tout avoir.
 * Retourne 0 si l'autre côté a fermé la connexion, -1 en cas d'erreur. */
int recevoir(int sock, char *buf) {
    int total = 0;
    while (total < LG_MESSAGE) {
        int n = recv(sock, buf + total, LG_MESSAGE - total, 0);
        if (n <= 0) return n;          /* 0 = déconnexion, -1 = erreur */
        total += n;
    }
    buf[LG_MESSAGE - 1] = '\0';        /* sécurité : chaîne toujours terminée */
    return total;
}


/* =====================================================================
 * Fonctions de grille
 * ===================================================================== */


/* Demande une case à l'utilisateur jusqu'à ce qu'elle soit valide ET jamais jouée.
 * Remplit buf avec la case normalisée (ex : "b7" -> "B7"). */
void saisir_case(char g[N][N], char *buf, int *ligne, int *col) {
    char saisie[32];
    while (1) {
        printf("Case à attaquer (ex: B7) : ");
        fflush(stdout);
        if (fgets(saisie, sizeof(saisie), stdin) == NULL) {
            printf("\nFin de la saisie, au revoir.\n");
            exit(0);
        }

        /* Ligne trop longue : on vide le reste pour ne pas le relire au tour suivant */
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


/* =====================================================================
 * Programme principal
 * ===================================================================== */

int main(int argc, char *argv[]) {
    int descripteurSocket;
    struct sockaddr_in sockaddrDistant;
    socklen_t longueurAdresse;

    char ip_dest[16];
    int port_dest;

    char buffer[LG_MESSAGE];                   /* message reçu du serveur */
    char maCase[LG_MESSAGE];                   /* case choisie par le joueur */
    char tirs[N][N];                           /* grille des tirs du joueur */
    int l, c;                                  /* coordonnées d'une case */
    char res[LG_RES];                          /* résultat d'un tir reçu */
    char message[LG_MESSAGE];                  /* "res " + résultat */
    char bateaux[N][N];                        /* grille des bateaux du joueur */

    /* L'IP et le port du serveur sont passés sur la ligne de commande.
     * Il faut 2 arguments, donc argc doit valoir au moins 3. */
    if (argc > 2) {
        strncpy(ip_dest, argv[1], 15);
        ip_dest[15] = '\0';
        sscanf(argv[2], "%d", &port_dest);
    } else {
        printf("USAGE : %s ip port\n", argv[0]);
        printf("  ex  : %s 127.0.0.1 5000\n", argv[0]);
        exit(-1);
    }

    /* --- Création de la socket --- */
    descripteurSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (descripteurSocket < 0) {
        perror("Erreur en création de la socket...");
        exit(-1);
    }

    /* --- Adresse du serveur --- */
    longueurAdresse = sizeof(sockaddrDistant);
    memset(&sockaddrDistant, 0x00, longueurAdresse);
    sockaddrDistant.sin_family = AF_INET;
    sockaddrDistant.sin_port = htons(port_dest);
    if (inet_aton(ip_dest, &sockaddrDistant.sin_addr) == 0) {
        fprintf(stderr, "Adresse IP invalide : %s\n", ip_dest);
        close(descripteurSocket);
        exit(-1);
    }

    /* --- Connexion au serveur --- */
    if (connect(descripteurSocket, (struct sockaddr *)&sockaddrDistant, longueurAdresse) == -1) {
        perror("Erreur de connexion avec le serveur distant...");
        close(descripteurSocket);
        exit(-2);
    }
    printf("Connexion au serveur %s:%d réussie !\n", ip_dest, port_dest);
    printf("En attente du début de la partie...\n");

    /* --- 1. Attente du message "start" --- */
    if (recevoir(descripteurSocket, buffer) <= 0) {
        fprintf(stderr, "Le serveur a fermé la connexion avant le début de la partie.\n");
        close(descripteurSocket);
        exit(-3);
    }
    if (strcmp(buffer, "start") != 0) {
        fprintf(stderr, "Message inattendu : \"%s\" (\"start\" attendu).\n", buffer);
        close(descripteurSocket);
        exit(-4);
    }
    printf("La partie commence !\n");

    /* --- 2. Affichage de la grille --- */
    srand(time(NULL) ^ getpid());
    placer_bateaux(bateaux);
    init_grille(tirs);
    afficher_jeu(bateaux, tirs);

    /* =================================================================
     * --- 3. Boucle de jeu : jusqu'à "1wins" ou "2wins" ---
     * ================================================================= */
    while (1) {
        /* a. Je tire */
        saisir_case(tirs, maCase, &l, &c);
        if (envoyer(descripteurSocket, maCase) <= 0) {
            fprintf(stderr, "Impossible d'envoyer la case au serveur.\n");
            break;
        }
        printf("Attente du serveur...\n");

        /* b. Résultat de mon tir : "res ..." */
        if (recevoir(descripteurSocket, buffer) <= 0 ||
            strncmp(buffer, "res ", 4) != 0 ||
            noter_resultat(tirs, l, c, buffer + 4) < 0) {
            fprintf(stderr, "Résultat du tir non reçu.\n");
            break;
        }
        afficher_jeu(bateaux, tirs);

        /* c. Suite : "1wins" ou "continue" + case */
        if (recevoir(descripteurSocket, buffer) <= 0) {
            printf("Connexion perdue avec le serveur.\n");
            break;
        }

        if (strcmp(buffer, "1wins") == 0) {
            printf("Tu as gagné !\n");
            break;
        }

        if (strncmp(buffer, "continue ", 9) != 0 ||
            parse_case(buffer + 9, &l, &c) < 0) {
            fprintf(stderr, "Message inattendu : \"%s\"\n", buffer);
            break;
        }

        /* d. Tir du serveur sur mes bateaux */
        printf("Le serveur a tiré en %s\n", buffer + 9);
        recevoir_tir(bateaux, l, c, res);
        if (res[0] == 'O')      printf("À l'eau.\n");
        else if (res[0] == 'X') printf("Un de tes bateaux est touché !\n");
        else                    printf("*** UN DE TES BATEAUX EST COULÉ ! ***\n");
        afficher_jeu(bateaux, tirs);

        snprintf(message, sizeof(message), "res %s", res);
        if (envoyer(descripteurSocket, message) <= 0) {
            fprintf(stderr, "Impossible d'envoyer le résultat au serveur.\n");
            break;
        }

        /* e. Ai-je perdu ? */
        if (tous_coules(bateaux)) {
            envoyer(descripteurSocket, "2wins");
            printf("Le serveur a gagné.\n");
            break;
        }
    }

    /* On ferme la ressource avant de quitter */
    close(descripteurSocket);
    return 0;
}
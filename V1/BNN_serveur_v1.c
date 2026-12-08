#include <stdio.h>
#include <stdlib.h>      /* exit, rand, srand */
#include <unistd.h>      /* close */
#include <string.h>      /* memset, strncpy, strlen, strcmp */
#include <ctype.h>       /* toupper */
#include <time.h>        /* time (pour srand) */
#include <signal.h>      /* signal (pour ignorer SIGPIPE) */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>  /* struct sockaddr_in */
#include <arpa/inet.h>   /* htons, htonl, inet_ntoa */
#include "grille.h"

#define PORT 5000        /* port d'écoute du serveur */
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


/* Tire une case au hasard parmi celles jamais jouées. */
void tirer_case(char g[N][N], char *buf, int *ligne, int *col) {
    do {
        *ligne = rand() % N;
        *col = rand() % N;
    } while (g[*ligne][*col] != '.');
    case_vers_texte(*ligne, *col, buf);
}


/* =====================================================================
 * Programme principal
 * ===================================================================== */

int main(void) {
    int socketEcoute;                          /* socket d'attente des connexions */
    int socketDialogue;                        /* socket de dialogue avec un client */
    struct sockaddr_in pointDeRencontreLocal;
    struct sockaddr_in pointDeRencontreDistant;
    socklen_t longueurAdresse;

    char messageRecu[LG_MESSAGE];              /* message reçu du client */
    char caseServeur[LG_MESSAGE];              /* case choisie par le serveur */
    char reponse[LG_MESSAGE];                  /* message envoyé au client */
    char tirs[N][N];                           /* grille des tirs du serveur */
    char bateaux[N][N];                        /* grille des bateaux du serveur */
    int l, c;                                  /* coordonnées d'une case */
    int lTir = 0, cTir = 0;                    /* dernier tir du serveur */
    int nbTirs;                                /* nombre de tirs du serveur */
    char res[LG_RES];                          /* résultat d'un tir reçu */

    /* Sans cette ligne, un send() vers un client déjà déconnecté
     * tuerait le serveur (signal SIGPIPE). Là, send() renvoie juste -1. */
    signal(SIGPIPE, SIG_IGN);

    srand(time(NULL) ^ getpid());

    /* --- Création de la socket d'écoute --- */
    socketEcoute = socket(AF_INET, SOCK_STREAM, 0);
    if (socketEcoute < 0) {
        perror("socket");
        exit(-1);
    }
    printf("Socket créée avec succès ! (%d)\n", socketEcoute);

    /* Permet de relancer le serveur tout de suite après un Ctrl-C */
    int opt = 1;
    setsockopt(socketEcoute, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    /* --- Attachement de la socket au port local --- */
    longueurAdresse = sizeof(pointDeRencontreLocal);
    memset(&pointDeRencontreLocal, 0x00, longueurAdresse);
    pointDeRencontreLocal.sin_family = AF_INET;
    pointDeRencontreLocal.sin_addr.s_addr = htonl(INADDR_ANY);
    pointDeRencontreLocal.sin_port = htons(PORT);

    if (bind(socketEcoute, (struct sockaddr *)&pointDeRencontreLocal, longueurAdresse) < 0) {
        perror("bind");
        exit(-2);
    }
    printf("Socket attachée avec succès au port %d !\n", PORT);

    /* --- Mise en écoute --- */
    if (listen(socketEcoute, 5) < 0) {
        perror("listen");
        exit(-3);
    }
    printf("Socket placée en écoute passive ...\n");

    /* =================================================================
     * Boucle externe : attente des clients.
     * ================================================================= */
    while (1) {
        printf("\nAttente d'une demande de connexion (quitter avec Ctrl-C)\n");

        longueurAdresse = sizeof(pointDeRencontreDistant);
        socketDialogue = accept(socketEcoute, (struct sockaddr *)&pointDeRencontreDistant,
                                &longueurAdresse);
        if (socketDialogue < 0) {
            perror("accept");
            continue;
        }
        printf("Client connecté : %s:%d\n",
               inet_ntoa(pointDeRencontreDistant.sin_addr),
               ntohs(pointDeRencontreDistant.sin_port));

        /* Nouvelle partie */
        placer_bateaux(bateaux);
        init_grille(tirs);
        nbTirs = 0;

        if (envoyer(socketDialogue, "start") <= 0) {
            perror("envoi start");
            close(socketDialogue);
            continue;
        }
        printf("La partie commence.\n");
        afficher_jeu(bateaux, tirs);

        /* =============================================================
         * Boucle interne : jusqu'à "1wins" ou "2wins"
         * ============================================================= */
        while (1) {
            /* 1. Attente du message du client */
            int lus = recevoir(socketDialogue, messageRecu);
            if (lus == 0) {
                printf("Le client s'est déconnecté.\n");
                break;
            }
            if (lus < 0) {
                perror("recevoir");
                break;
            }

            /* Résultat du dernier tir du serveur : "res ..." */
            if (strncmp(messageRecu, "res ", 4) == 0) {
                if (nbTirs == 0 ||
                    noter_resultat(tirs, lTir, cTir, messageRecu + 4) < 0) {
                    printf("Résultat invalide, fin de la partie.\n");
                    break;
                }
                afficher_jeu(bateaux, tirs);
                continue;
            }

            /* 2. Le client annonce que le serveur a gagné */
            if (strcmp(messageRecu, "2wins") == 0) {
                printf("Le serveur a gagné !\n");
                break;
            }

            /* 3. Sinon c'est une case : tir sur les bateaux du serveur */
            if (parse_case(messageRecu, &l, &c) < 0) {
                printf("Message inattendu : \"%s\", fin de la partie.\n", messageRecu);
                break;
            }
            printf("Le client a tiré en %s\n", messageRecu);
            recevoir_tir(bateaux, l, c, res);
            if (res[0] == 'C') printf("*** UN BATEAU DU SERVEUR EST COULÉ ! ***\n");

            snprintf(reponse, sizeof(reponse), "res %s", res);
            if (envoyer(socketDialogue, reponse) <= 0) {
                printf("Impossible d'envoyer au client, fin de la partie.\n");
                break;
            }

            /* 4. Le serveur a-t-il perdu ? */
            if (tous_coules(bateaux)) {
                afficher_jeu(bateaux, tirs);
                envoyer(socketDialogue, "1wins");
                printf("Le client a gagné.\n");
                break;
            }

            /* Sécurité : évite une boucle infinie dans tirer_case */
            if (nbTirs == N * N) {
                printf("Plus aucune case à jouer, fin de la partie.\n");
                break;
            }

            /* 5. Le serveur tire et envoie "continue " + case */
            tirer_case(tirs, caseServeur, &lTir, &cTir);
            nbTirs++;
            printf("Le serveur tire en %s\n", caseServeur);
            afficher_jeu(bateaux, tirs);

            snprintf(reponse, sizeof(reponse), "continue %.3s", caseServeur);
            if (envoyer(socketDialogue, reponse) <= 0) {
                printf("Impossible d'envoyer au client, fin de la partie.\n");
                break;
            }
        }

        close(socketDialogue);
    }

    close(socketEcoute);
    return 0;
}
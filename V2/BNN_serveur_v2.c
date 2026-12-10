#include <stdio.h>
#include <stdlib.h>      /* exit */
#include <unistd.h>      /* close */
#include <string.h>      /* memset, strncpy, strcmp */
#include <signal.h>      /* signal (pour ignorer SIGPIPE) */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>  /* struct sockaddr_in */
#include <arpa/inet.h>   /* htons, htonl, inet_ntoa */

#include "grille.h"      /* N et parse_case */

#define PORT 5000        /* port d'écoute du serveur */
#define LG_MESSAGE 32    /* taille fixe de tous les messages échangés */

#define CODE_PARTIE "bataille42"      // à changer
#define PREFIXE_RESEAU "10.209."      // ton réseau local

/* =====================================================================
 * Fonctions réseau
 * ===================================================================== */

/* Envoie exactement LG_MESSAGE octets : le message suivi de '\0'.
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

/* Reçoit exactement LG_MESSAGE octets dans buf.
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
 * Programme principal
 * ===================================================================== */

int main(void) {
    int socketEcoute;                          /* socket d'attente des connexions */
    int socketJoueur[2];                       /* [0] = joueur 1, [1] = joueur 2 */
    struct sockaddr_in pointDeRencontreLocal;
    struct sockaddr_in pointDeRencontreDistant;
    socklen_t longueurAdresse;

    char messageRecu[LG_MESSAGE];              /* message reçu du joueur dont c'est le tour */
    char reponse[LG_MESSAGE];                  /* "continue " + case, relayé à l'autre joueur */
    int l, c;                                  /* coordonnées d'une case */
    int courant;                               /* indice du joueur qui parle (0 ou 1) */

    /* Évite que send() vers un client déconnecté tue le serveur (SIGPIPE). */
    signal(SIGPIPE, SIG_IGN);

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

    /* Boucle externe : une partie par tour de boucle, le serveur ne quitte jamais. */
    while (1) {

    int nbJoueurs = 0;
    while (nbJoueurs < 2) {
        printf("\nAttente du joueur %d (quitter avec Ctrl-C)\n", nbJoueurs + 1);

        longueurAdresse = sizeof(pointDeRencontreDistant);
        int sock = accept(socketEcoute,
                          (struct sockaddr *)&pointDeRencontreDistant,
                          &longueurAdresse);
        if (sock < 0) {
            perror("accept");
            continue;
        }

        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &pointDeRencontreDistant.sin_addr, ip, sizeof(ip));

        /* 1) Filtrage par réseau */
        if (strncmp(ip, PREFIXE_RESEAU, strlen(PREFIXE_RESEAU)) != 0) {
            printf("Connexion refusée (IP non autorisée) : %s\n", ip);
            close(sock);
            continue;
        }

        /* 2) Timeout : un client muet ne bloque pas le serveur (10 s) */
        struct timeval tv = {10, 0};
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        /* 3) Vérification du code de partie */
        char buf[LG_MESSAGE];
        int n = recevoir(sock, buf);        // timeout de 10 s déjà posé avant
        if (n <= 0) {
            printf("Pas de code reçu de %s, connexion fermée\n", ip);
            close(sock);
            continue;
        }

        char attendu[LG_MESSAGE];
        snprintf(attendu, sizeof(attendu), "CODE %s", CODE_PARTIE);
        if (strcmp(buf, attendu) != 0) {
            printf("Mauvais code de %s, connexion fermée\n", ip);
            envoyer(sock, "REFUSE");
            close(sock);
            continue;
        }
        envoyer(sock, "OK");

        /* Joueur validé */
        send(sock, "OK\n", 3, 0);

        /* On retire le timeout de 10 s ou on met celui du jeu (ex. 60 s) */
        struct timeval tvJeu = {60, 0};
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tvJeu, sizeof(tvJeu));

        socketJoueur[nbJoueurs] = sock;
        printf("Joueur %d connecté : %s:%d\n", nbJoueurs + 1, ip,
               ntohs(pointDeRencontreDistant.sin_port));
        nbJoueurs++;
    }

        /* --- Envoi de "start" avec le numéro de joueur --- */
        if (envoyer(socketJoueur[0], "start 1") <= 0 ||
            envoyer(socketJoueur[1], "start 2") <= 0) {
            printf("Impossible d'envoyer start, partie annulée.\n");
            close(socketJoueur[0]);
            close(socketJoueur[1]);
            continue;
        }
        struct timeval tv = {120, 0};   // 2 minutes par tour
        setsockopt(socketJoueur[0], SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(socketJoueur[1], SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        printf("La partie commence.\n");

        /* Boucle interne : le serveur lit le joueur dont c'est le tour
         * et relaie son message à l'autre, puis les rôles s'inversent. J1 commence. */
        courant = 0;
        while (1) {
            int autre = 1 - courant;

            /* 1. Attente du message du joueur courant */
            int lus = recevoir(socketJoueur[courant], messageRecu);
            if (lus == 0) {
                printf("Le joueur %d s'est déconnecté, fin de la partie.\n", courant + 1);
                break;
            }
            if (lus < 0) {
                perror("recevoir");
                break;
            }

            /* 2. Le joueur courant annonce la victoire de l'autre : on le relaie au gagnant */
            if (strcmp(messageRecu, "1wins") == 0 || strcmp(messageRecu, "2wins") == 0) {
                printf("Fin de la partie : %s\n", messageRecu);
                envoyer(socketJoueur[autre], messageRecu);
                break;
            }

            /* 3. Sinon c'est une case : on vérifie qu'elle est valide puis on la relaie */
            if (parse_case(messageRecu, &l, &c) < 0) {
                printf("Message inattendu du joueur %d : \"%s\", fin de la partie.\n",
                       courant + 1, messageRecu);
                break;
            }
            printf("Le joueur %d tire en %s\n", courant + 1, messageRecu);

            snprintf(reponse, sizeof(reponse), "continue %.3s", messageRecu);
            if (envoyer(socketJoueur[autre], reponse) <= 0) {
                printf("Impossible d'envoyer au joueur %d, fin de la partie.\n", autre + 1);
                break;
            }

            /* 4. C'est maintenant à l'autre joueur de parler */
            courant = autre;
        }

        close(socketJoueur[0]);
        close(socketJoueur[1]);
    }

    close(socketEcoute);
    return 0;
}
#include <stdio.h>
#include <stdlib.h>      /* exit, strtol */
#include <unistd.h>      /* close */
#include <string.h>      /* memset, strncpy, strlen, strcmp */
#include <ctype.h>       /* toupper */
#include <signal.h>      /* signal (pour ignorer SIGPIPE) */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>  /* struct sockaddr_in */
#include <arpa/inet.h>   /* htons, htonl, inet_ntoa */

#define PORT 5000        /* port d'écoute du serveur */
#define N 10             /* taille de la grille : N x N */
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
 * Validation d'une case (le serveur arbitre vérifie ce que les clients envoient)
 * ===================================================================== */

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


/* =====================================================================
 * Programme principal
 * ===================================================================== */

int main(void) {
    int socketEcoute;                          /* socket d'attente des connexions */
    int socketJoueur[2];                       /* sockets de dialogue : [0] = joueur 1, [1] = joueur 2 */
    struct sockaddr_in pointDeRencontreLocal;
    struct sockaddr_in pointDeRencontreDistant;
    socklen_t longueurAdresse;

    char messageRecu[LG_MESSAGE];              /* message reçu du joueur dont c'est le tour */
    char reponse[LG_MESSAGE];                  /* "continue " + case, relayé à l'autre joueur */
    int l, c;                                  /* coordonnées d'une case */
    int courant;                               /* indice du joueur qui parle (0 ou 1) */

    /* Sans cette ligne, un send() vers un client déjà déconnecté
     * tuerait le serveur (signal SIGPIPE). Là, send() renvoie juste -1. */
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

    /* =================================================================
     * Boucle externe : une partie par tour de boucle, le serveur ne quitte jamais.
     * ================================================================= */
    while (1) {

        /* --- Attente des 2 joueurs : le 1er connecté est J1, le 2e est J2 --- */
        int nbJoueurs = 0;
        while (nbJoueurs < 2) {
            printf("\nAttente du joueur %d (quitter avec Ctrl-C)\n", nbJoueurs + 1);

            longueurAdresse = sizeof(pointDeRencontreDistant);
            socketJoueur[nbJoueurs] = accept(socketEcoute,
                                             (struct sockaddr *)&pointDeRencontreDistant,
                                             &longueurAdresse);
            if (socketJoueur[nbJoueurs] < 0) {
                perror("accept");
                continue;
            }
            printf("Joueur %d connecté : %s:%d\n", nbJoueurs + 1,
                   inet_ntoa(pointDeRencontreDistant.sin_addr),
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
        printf("La partie commence.\n");

        /* =============================================================
         * Boucle interne : le serveur lit le joueur dont c'est le tour
         * et relaie son message à l'autre, puis les rôles s'inversent.
         * J1 commence.
         * ============================================================= */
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
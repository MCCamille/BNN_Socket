#include <stdio.h>
#include <stdlib.h>      /* exit */
#include <unistd.h>      /* close, fork */
#include <string.h>      /* memset, strncpy, strcmp, strncmp */
#include <ctype.h>       /* toupper */
#include <signal.h>      /* signal (SIGPIPE, SIGCHLD) */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/wait.h>    /* waitpid (non strictement nécessaire avec SIG_IGN) */
#include <netinet/in.h>  /* struct sockaddr_in */
#include <arpa/inet.h>   /* htons, htonl, inet_ntoa, ntohs */

#define PORT 5000        /* port d'écoute du serveur */
#define N 10             /* taille de la grille (pour parse_case) */
#define LG_MESSAGE 32    /* taille fixe de tous les messages échangés */


/* =====================================================================
 *  Fonctions réseau
 * ===================================================================== */

/* Envoie exactement LG_MESSAGE octets (voir client pour le commentaire). */
static int envoyer(int sock, const char *msg) {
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

/* Reçoit exactement LG_MESSAGE octets (voir client pour le commentaire). */
static int recevoir(int sock, char *buf) {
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
 *  Validation du format d'une case
 * ===================================================================== */
static int parse_case(const char *s, int *ligne, int *col) {
    if (s == NULL || strlen(s) < 2) return -1;

    char lettre = (char)toupper((unsigned char)s[0]);
    if (lettre < 'A' || lettre > 'J') return -1;

    char *fin;
    long num = strtol(s + 1, &fin, 10);
    if (fin == s + 1) return -1;
    while (*fin == '\n' || *fin == '\r' || *fin == ' ') fin++;
    if (*fin != '\0') return -1;
    if (num < 1 || num > N) return -1;

    *col   = (int)(lettre - 'A');
    *ligne = (int)num - 1;
    return 0;
}


/* =====================================================================
 *  Jouer une partie complète  (exécutée par le processus fils)
 * =====================================================================
 *  sockJ1, sockJ2 : les deux sockets de dialogue (déjà acceptées).
 *  numPartie      : numéro de partie pour les logs.
 * ===================================================================== */
static void jouer_une_partie(int sockJ1, int sockJ2, int numPartie) {
    int socketJoueur[2] = {sockJ1, sockJ2};
    char messageRecu[LG_MESSAGE];
    char reponse[LG_MESSAGE];
    int l, c;
    int courant;

    /* --- Envoi des "start" --- */
    if (envoyer(socketJoueur[0], "start 1") <= 0 ||
        envoyer(socketJoueur[1], "start 2") <= 0) {
        printf("[Partie %d] Impossible d'envoyer start, annulée.\n", numPartie);
        return;
    }
    printf("[Partie %d] Début (J1 vs J2)\n", numPartie);

    /* --- Boucle interne --- */
    courant = 0;
    while (1) {
        int autre = 1 - courant;

        /* --- 1. Le joueur courant envoie sa case (ou "Xwins") --- */
        int lus = recevoir(socketJoueur[courant], messageRecu);
        if (lus == 0) {
            printf("[Partie %d] Joueur %d déconnecté, fin.\n",
                   numPartie, courant + 1);
            break;
        }
        if (lus < 0) {
            perror("recevoir");
            break;
        }

        /* Fin de partie : le courant déclare l'autre gagnant. */
        if (strcmp(messageRecu, "1wins") == 0 ||
            strcmp(messageRecu, "2wins") == 0) {
            printf("[Partie %d] Fin : %s\n", numPartie, messageRecu);
            envoyer(socketJoueur[autre], messageRecu);
            break;
        }

        /* Case : valider puis relayer. */
        if (parse_case(messageRecu, &l, &c) < 0) {
            printf("[Partie %d] Message invalide du joueur %d : \"%s\", fin.\n",
                   numPartie, courant + 1, messageRecu);
            break;
        }
        printf("[Partie %d] J%d tire en %s\n",
               numPartie, courant + 1, messageRecu);

        snprintf(reponse, sizeof(reponse), "continue %s", messageRecu);
        if (envoyer(socketJoueur[autre], reponse) <= 0) {
            printf("[Partie %d] Impossible d'envoyer au joueur %d, fin.\n",
                   numPartie, autre + 1);
            break;
        }

        /* --- 2. L'autre joueur répond : "resultat R" ou "Xwins" --- */
        lus = recevoir(socketJoueur[autre], messageRecu);
        if (lus == 0) {
            printf("[Partie %d] Joueur %d déconnecté, fin.\n",
                   numPartie, autre + 1);
            break;
        }
        if (lus < 0) {
            perror("recevoir");
            break;
        }

        if (strcmp(messageRecu, "1wins") == 0 ||
            strcmp(messageRecu, "2wins") == 0) {
            printf("[Partie %d] Fin : %s\n", numPartie, messageRecu);
            envoyer(socketJoueur[courant], messageRecu);
            break;
        }

        if (strncmp(messageRecu, "resultat ", 9) != 0) {
            printf("[Partie %d] Message invalide du joueur %d : \"%s\", fin.\n",
                   numPartie, autre + 1, messageRecu);
            break;
        }

        if (envoyer(socketJoueur[courant], messageRecu) <= 0) {
            printf("[Partie %d] Impossible d'envoyer au joueur %d, fin.\n",
                   numPartie, courant + 1);
            break;
        }

        /* --- 3. Inversion des rôles --- */
        courant = autre;
    }

    close(socketJoueur[0]);
    close(socketJoueur[1]);
    printf("[Partie %d] Terminée.\n", numPartie);
}


/* =====================================================================
 *  Programme principal (le père)
 * ===================================================================== */
int main(void) {
    int socketEcoute;                       /* socket d'attente des connexions */
    struct sockaddr_in pointDeRencontreLocal;
    struct sockaddr_in pointDeRencontreDistant;
    socklen_t longueurAdresse;
    int numPartie = 0;

    /* SIGCHLD ignoré : le noyau récolte automatiquement les fils
     * terminés, pas de processus zombie. */
    signal(SIGCHLD, SIG_IGN);
    /* SIGPIPE ignoré : un send() vers un client déconnecté renvoie -1
     * au lieu de tuer le serveur. */
    signal(SIGPIPE, SIG_IGN);

    /* --- Création de la socket d'écoute --- */
    socketEcoute = socket(AF_INET, SOCK_STREAM, 0);
    if (socketEcoute < 0) {
        perror("socket");
        exit(-1);
    }
    printf("Socket créée avec succès ! (%d)\n", socketEcoute);

    /* Permet de relancer le serveur tout de suite après un Ctrl-C. */
    int opt = 1;
    setsockopt(socketEcoute, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    /* --- Attachement au port local --- */
    longueurAdresse = sizeof(pointDeRencontreLocal);
    memset(&pointDeRencontreLocal, 0x00, longueurAdresse);
    pointDeRencontreLocal.sin_family      = AF_INET;
    pointDeRencontreLocal.sin_addr.s_addr = htonl(INADDR_ANY);
    pointDeRencontreLocal.sin_port        = htons(PORT);

    if (bind(socketEcoute,
             (struct sockaddr *)&pointDeRencontreLocal, longueurAdresse) < 0) {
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
    printf("Serveur V4 : gestion de plusieurs parties via fork().\n");

    /* =================================================================
     *  Boucle principale
     * ================================================================= */
    while (1) {
        int sock1, sock2;

        /* --- Joueur 1 --- */
        printf("\n[Partie %d] Attente du joueur 1 (Ctrl-C pour quitter)\n",
               numPartie + 1);
        longueurAdresse = sizeof(pointDeRencontreDistant);
        sock1 = accept(socketEcoute,
                       (struct sockaddr *)&pointDeRencontreDistant,
                       &longueurAdresse);
        if (sock1 < 0) {
            perror("accept");
            continue;
        }
        printf("[Partie %d] Joueur 1 connecté : %s:%d\n",
               numPartie + 1, inet_ntoa(pointDeRencontreDistant.sin_addr),
               ntohs(pointDeRencontreDistant.sin_port));

        /* --- Joueur 2 --- */
        printf("[Partie %d] Attente du joueur 2\n", numPartie + 1);
        longueurAdresse = sizeof(pointDeRencontreDistant);
        sock2 = accept(socketEcoute,
                       (struct sockaddr *)&pointDeRencontreDistant,
                       &longueurAdresse);
        if (sock2 < 0) {
            perror("accept");
            close(sock1);
            continue;
        }
        printf("[Partie %d] Joueur 2 connecté : %s:%d\n",
               numPartie + 1, inet_ntoa(pointDeRencontreDistant.sin_addr),
               ntohs(pointDeRencontreDistant.sin_port));

        numPartie++;

        /* --- Fork : le fils gère la partie --- */
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            close(sock1);
            close(sock2);
            continue;
        }

        if (pid == 0) {
            /* ===== FILS ===== */
            close(socketEcoute);          /* le fils n'accepte pas */
            jouer_une_partie(sock1, sock2, numPartie);
            exit(0);
        }

        /* ===== PÈRE ===== */
        close(sock1);                     /* le père n'en a plus besoin */
        close(sock2);
        printf("[Partie %d] Lancée dans le fils pid=%d. "
               "En attente des prochains joueurs...\n", numPartie, pid);
    }

    /* Inaccessible normalement. */
    close(socketEcoute);
    return 0;
} 
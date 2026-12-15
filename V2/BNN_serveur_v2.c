#include <stdio.h>
#include <stdlib.h>      /* exit */
#include <unistd.h>      /* close */
#include <string.h>      /* memset, strncpy, strcmp, strncmp */
#include <ctype.h>       /* toupper */
#include <signal.h>      /* signal (SIGPIPE) */
#include <sys/types.h>
#include <sys/socket.h>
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
 *  Validation du format d'une case (le serveur arbitre vérifie ce que les
 *  clients lui envoient).  Implémentation locale volontairement simple,
 *  identique à celle de grille.c : on n'inclut pas grille.h pour ne pas
 *  trimballer tout le reste de l'API grille dans le serveur.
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
 *  Déroulement d'une partie entre deux joueurs déjà connectés.
 *  Exécutée dans un processus fils : une partie = un processus.
 * ===================================================================== */
static void jouer_partie(const int socketJoueur[2]) {
    char messageRecu[LG_MESSAGE];           /* message du joueur courant */
    char reponse[LG_MESSAGE];               /* message à relayer à l'autre */
    int  l, c;                              /* coordonnées décodées */
    int  courant = 0;                       /* J1 commence */
    int  pid = (int)getpid();               /* identifie la partie dans les logs */

    /* --- Envoi de "start" avec le numéro de joueur --- */
    if (envoyer(socketJoueur[0], "start 1") <= 0 ||
        envoyer(socketJoueur[1], "start 2") <= 0) {
        printf("[partie %d] Impossible d'envoyer start, partie annulée.\n", pid);
        return;
    }
    printf("[partie %d] La partie commence.\n", pid);

    while (1) {
        int autre = 1 - courant;

        /* --- Le joueur courant envoie sa case (ou "Xwins") --- */
        int lus = recevoir(socketJoueur[courant], messageRecu);

        //Erreur le joueur courant s'est déconnecté
        if (lus == 0) {
            printf("[partie %d] Le joueur %d s'est déconnecté.\n", pid, courant + 1);
            break;
        }
        //erreur dans la reception du message
        if (lus < 0) {
            perror("recevoir");
            break;
        }

        /* Fin de partie : le joueur courant déclare l'autre gagnant. */
        if (strcmp(messageRecu, "1wins") == 0 ||
            strcmp(messageRecu, "2wins") == 0) {
            printf("[partie %d] Fin de la partie : %s\n", pid, messageRecu);
            envoyer(socketJoueur[autre], messageRecu);
            break;
        }

        /* Sinon c'est une case : on valide son format. */
        if (parse_case(messageRecu, &l, &c) < 0) {
            printf("[partie %d] Message inattendu du joueur %d : \"%s\", fin.\n",
                   pid, courant + 1, messageRecu);
            break;
        }
        printf("[partie %d] Le joueur %d tire en %s\n", pid, courant + 1, messageRecu);

        /* On la relaie à l'autre sous la forme "continue <case>". */
        snprintf(reponse, sizeof(reponse), "continue %s", messageRecu);
        if (envoyer(socketJoueur[autre], reponse) <= 0) {
            printf("[partie %d] Impossible d'envoyer au joueur %d, fin.\n",
                   pid, autre + 1);
            break;
        }

        /* --- 2. L'autre joueur répond : "resultat R" ou "Xwins" --- */
        lus = recevoir(socketJoueur[autre], messageRecu);
        if (lus == 0) {
            printf("[partie %d] Le joueur %d s'est déconnecté.\n", pid, autre + 1);
            break;
        }
        if (lus < 0) {
            perror("recevoir");
            break;
        }

        /* Fin de partie : l'autre déclare le joueur courant gagnant. */
        if (strcmp(messageRecu, "1wins") == 0 ||
            strcmp(messageRecu, "2wins") == 0) {
            printf("[partie %d] Fin de la partie : %s\n", pid, messageRecu);
            envoyer(socketJoueur[courant], messageRecu);
            break;
        }

        /* Sinon c'est "resultat R" : on le relaie tel quel au tireur. */
        if (strncmp(messageRecu, "resultat ", 9) != 0) {
            printf("[partie %d] Message inattendu du joueur %d : \"%s\", fin.\n",
                   pid, autre + 1, messageRecu);
            break;
        }
        if (envoyer(socketJoueur[courant], messageRecu) <= 0) {
            printf("[partie %d] Impossible d'envoyer au joueur %d, fin.\n",
                   pid, courant + 1);
            break;
        }

        /* --- 3. Inversion des rôles --- */
        courant = autre;
    }
}

/* =====================================================================
 *  Programme principal
 * ===================================================================== */
int main(void) {
    int socketEcoute;                       /* socket d'attente des connexions */
    int socketJoueur[2];                    /* [0] = J1, [1] = J2 */
    struct sockaddr_in pointDeRencontreLocal;
    struct sockaddr_in pointDeRencontreDistant;
    socklen_t longueurAdresse;

    /* Affichage ligne par ligne : évite qu'un fils hérite d'un tampon non
     * vidé et l'affiche une seconde fois. */
    setvbuf(stdout, NULL, _IOLBF, 0);

    /* Sans cette ligne, un send() vers un client déjà déconnecté
     * tuerait le processus (signal SIGPIPE).  Là, send() renvoie juste -1. */
    signal(SIGPIPE, SIG_IGN);

    /* Les fils terminés sont nettoyés par le système : pas de zombies. */
    signal(SIGCHLD, SIG_IGN);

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

    /* =================================================================
     *  Boucle du père : former des paires, puis déléguer chaque partie.
     * ================================================================= */
    while (1) {

        /* --- Attente de 2 joueurs --- */
        int nbJoueurs = 0;
        while (nbJoueurs < 2) {
            printf("\nAttente du joueur %d (quitter avec Ctrl-C)\n", nbJoueurs + 1);

            longueurAdresse = sizeof(pointDeRencontreDistant);
            socketJoueur[nbJoueurs] = accept(socketEcoute, (struct sockaddr *)&pointDeRencontreDistant, &longueurAdresse);
            if (socketJoueur[nbJoueurs] < 0) {
                perror("accept");
                continue;
            }
            printf("Joueur %d connecté : %s:%d\n", nbJoueurs + 1,
                   inet_ntoa(pointDeRencontreDistant.sin_addr),
                   ntohs(pointDeRencontreDistant.sin_port));
            nbJoueurs++;
        }

        /* --- Un processus fils par partie --- */
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
        } else if (pid == 0) {
            close(socketEcoute);            /* le fils n'accepte personne */
            jouer_partie(socketJoueur);
            close(socketJoueur[0]);
            close(socketJoueur[1]);
            exit(0);
        }

        /* Le père ferme ses copies, sinon les connexions resteraient
         * ouvertes après la fin de la partie. */
        close(socketJoueur[0]);
        close(socketJoueur[1]);
    }

    /* Inaccessible : le serveur ne quitte jamais volontairement. */
    close(socketEcoute);
    return 0;
}
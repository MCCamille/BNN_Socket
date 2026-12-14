/* =====================================================================
 *  BNN - Bataille Navale Net - Serveur version 3
 *
 *  Comme en V2, le serveur est l'arbitre : les 2 premiers clients connectés
 *  sont les joueurs 1 et 2, et le serveur relaie leurs messages.
 *
 *  Nouveauté V3 : d'autres clients peuvent se connecter pendant la partie
 *  pour l'observer (spectateurs).  Pour cela, avant chaque attente d'un
 *  joueur, le serveur utilise select() qui surveille à la fois :
 *    - la socket d'écoute  -> nouveau spectateur à accepter ;
 *    - la socket du joueur attendu -> message du joueur.
 *
 *  Messages envoyés aux spectateurs :
 *    "spect"            : tu es spectateur
 *    "nb N"             : N coups ont déjà été joués (historique)
 *    "obs J case R"     : le joueur J a tiré sur case, avec le résultat R
 *    "1wins" / "2wins"  : fin de partie
 * ===================================================================== */

#include <stdio.h>
#include <stdlib.h>      /* exit */
#include <unistd.h>      /* close */
#include <string.h>      /* memset, strncpy, strcmp, strncmp */
#include <ctype.h>       /* toupper */
#include <signal.h>      /* signal (SIGPIPE) */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>  /* select, fd_set, FD_ZERO, FD_SET, FD_ISSET */
#include <netinet/in.h>  /* struct sockaddr_in */
#include <arpa/inet.h>   /* htons, htonl, inet_ntoa, ntohs */

#define PORT 5000        /* port d'écoute du serveur */
#define N 10             /* taille de la grille (pour parse_case) */
#define LG_MESSAGE 32    /* taille fixe de tous les messages échangés */

#define MAX_SPECT 10     /* nombre maximum de spectateurs (V3) */
#define MAX_COUPS (2 * N * N)  /* au plus N*N tirs par joueur : taille de
                                * l'historique d'une partie */


/* =====================================================================
 *  Fonctions réseau (identiques à la V2)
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
 *  Validation du format d'une case (identique à la V2)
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
 *  Gestion des spectateurs (V3)
 * ===================================================================== */

/* Envoie msg à tous les spectateurs.  Si un envoi échoue (spectateur
 * déconnecté), on ferme sa socket et on le retire de la liste : la case
 * libérée est remplacée par le dernier spectateur du tableau. */
static void diffuser_spectateurs(int spect[], int *nbSpect, const char *msg) {
    int i = 0;
    while (i < *nbSpect) {
        if (envoyer(spect[i], msg) <= 0) {
            printf("Spectateur déconnecté, retiré de la liste.\n");
            close(spect[i]);
            spect[i] = spect[*nbSpect - 1];
            (*nbSpect)--;
            /* on ne fait pas i++ : la case i contient un autre spectateur */
        } else {
            i++;
        }
    }
}

/* Ferme les sockets de tous les spectateurs (fin de partie). */
static void fermer_spectateurs(int spect[], int *nbSpect) {
    for (int i = 0; i < *nbSpect; i++)
        close(spect[i]);
    *nbSpect = 0;
}

/* Accepte un nouveau client pendant la partie : il devient spectateur.
 * On lui envoie "spect", puis "nb N" et les N messages "obs" déjà joués,
 * et on l'ajoute à la liste.  S'il y a déjà MAX_SPECT spectateurs, on
 * ferme tout de suite sa connexion (refus). */
static void accepter_spectateur(int socketEcoute, int spect[], int *nbSpect,
                                char historique[][LG_MESSAGE], int nbCoups) {
    struct sockaddr_in adresse;
    socklen_t longueur = sizeof(adresse);
    char message[LG_MESSAGE];

    int s = accept(socketEcoute, (struct sockaddr *)&adresse, &longueur);
    if (s < 0) {
        perror("accept");
        return;
    }

    if (*nbSpect >= MAX_SPECT) {
        printf("Spectateur refusé (maximum de %d atteint).\n", MAX_SPECT);
        close(s);
        return;
    }

    /* Rôle, puis historique : "nb N" suivi de N messages "obs ..." */
    snprintf(message, sizeof(message), "nb %d", nbCoups);
    int ok = (envoyer(s, "spect") > 0) && (envoyer(s, message) > 0);
    for (int i = 0; ok && i < nbCoups; i++)
        ok = (envoyer(s, historique[i]) > 0);

    if (!ok) {
        printf("Échec de l'envoi au nouveau spectateur, connexion fermée.\n");
        close(s);
        return;
    }

    spect[*nbSpect] = s;
    (*nbSpect)++;
    printf("Spectateur connecté : %s:%d (%d spectateur(s))\n",
           inet_ntoa(adresse.sin_addr), ntohs(adresse.sin_port), *nbSpect);
}

/* Le « Select * » de l'organigramme : attend que le joueur ait envoyé un
 * message.  Pendant ce temps, tout client qui se connecte est accepté
 * comme spectateur, puis on retourne au select().
 * Retourne 0 quand le joueur a quelque chose à lire, -1 en cas d'erreur. */
static int attendre_joueur(int socketEcoute, int socketJoueur,
                           int spect[], int *nbSpect,
                           char historique[][LG_MESSAGE], int nbCoups) {
    while (1) {
        fd_set lecture;
        FD_ZERO(&lecture);
        FD_SET(socketEcoute, &lecture);
        FD_SET(socketJoueur, &lecture);
        int maxfd = (socketEcoute > socketJoueur) ? socketEcoute : socketJoueur;

        /* Appel bloquant jusqu'à une activité sur l'une des 2 sockets. */
        if (select(maxfd + 1, &lecture, NULL, NULL, NULL) < 0) {
            perror("select");
            return -1;
        }

        /* Nouvelle connexion : c'est un spectateur. */
        if (FD_ISSET(socketEcoute, &lecture))
            accepter_spectateur(socketEcoute, spect, nbSpect,
                                historique, nbCoups);

        /* Le joueur attendu a envoyé un message : on peut faire le recv. */
        if (FD_ISSET(socketJoueur, &lecture))
            return 0;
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

    char messageRecu[LG_MESSAGE];           /* message du joueur courant */
    char reponse[LG_MESSAGE];               /* message à relayer à l'autre */
    char caseTiree[LG_MESSAGE];             /* V3 : case du tir en cours */
    int  l, c;                              /* coordonnées décodées */
    int  courant;                           /* indice du joueur qui parle (0/1) */

    /* V3 : spectateurs et historique de la partie en cours */
    int  spect[MAX_SPECT];                  /* sockets des spectateurs */
    int  nbSpect = 0;
    char historique[MAX_COUPS][LG_MESSAGE]; /* messages "obs" déjà envoyés */
    int  nbCoups = 0;

    /* Sans cette ligne, un send() vers un client déjà déconnecté
     * tuerait le serveur (signal SIGPIPE).  Là, send() renvoie juste -1. */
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

    /* =================================================================
     *  Boucle externe : une partie par tour, le serveur ne quitte jamais.
     * ================================================================= */
    while (1) {

        /* --- Attente des 2 joueurs (comme en V2) --- */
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

        /* V3 : nouvelle partie, historique vide */
        nbCoups = 0;

        /* =============================================================
         *  Boucle interne : alternance des tours.  J1 commence.
         * ============================================================= */
        courant = 0;
        while (1) {
            int autre = 1 - courant;

            /* --- 1. Select puis réception de la case du joueur courant
             *        (ou "Xwins") --- */
            if (attendre_joueur(socketEcoute, socketJoueur[courant],
                                spect, &nbSpect, historique, nbCoups) < 0)
                break;

            int lus = recevoir(socketJoueur[courant], messageRecu);
            if (lus == 0) {
                printf("Le joueur %d s'est déconnecté, fin de la partie.\n",
                       courant + 1);
                break;
            }
            if (lus < 0) {
                perror("recevoir");
                break;
            }

            /* Fin de partie : le joueur courant déclare l'autre gagnant.
             * On relaie à l'autre joueur et aux spectateurs. */
            if (strcmp(messageRecu, "1wins") == 0 ||
                strcmp(messageRecu, "2wins") == 0) {
                printf("Fin de la partie : %s\n", messageRecu);
                envoyer(socketJoueur[autre], messageRecu);
                diffuser_spectateurs(spect, &nbSpect, messageRecu);
                break;
            }

            /* Sinon c'est une case : on valide son format. */
            if (parse_case(messageRecu, &l, &c) < 0) {
                printf("Message inattendu du joueur %d : \"%s\", fin.\n",
                       courant + 1, messageRecu);
                break;
            }
            printf("Le joueur %d tire en %s\n", courant + 1, messageRecu);

            /* V3 : on garde la case pour l'envoyer ensuite aux spectateurs
             * avec son résultat. */
            strncpy(caseTiree, messageRecu, LG_MESSAGE);

            /* On la relaie à l'autre sous la forme "continue <case>". */
            snprintf(reponse, sizeof(reponse), "continue %s", messageRecu);
            if (envoyer(socketJoueur[autre], reponse) <= 0) {
                printf("Impossible d'envoyer au joueur %d, fin.\n", autre + 1);
                break;
            }

            /* --- 2. Select puis réception de la réponse de l'autre joueur :
             *        "resultat R" ou "Xwins" --- */
            if (attendre_joueur(socketEcoute, socketJoueur[autre],
                                spect, &nbSpect, historique, nbCoups) < 0)
                break;

            lus = recevoir(socketJoueur[autre], messageRecu);
            if (lus == 0) {
                printf("Le joueur %d s'est déconnecté, fin de la partie.\n",
                       autre + 1);
                break;
            }
            if (lus < 0) {
                perror("recevoir");
                break;
            }

            /* Fin de partie : l'autre déclare le joueur courant gagnant.
             * On relaie au joueur courant et aux spectateurs. */
            if (strcmp(messageRecu, "1wins") == 0 ||
                strcmp(messageRecu, "2wins") == 0) {
                printf("Fin de la partie : %s\n", messageRecu);
                envoyer(socketJoueur[courant], messageRecu);
                diffuser_spectateurs(spect, &nbSpect, messageRecu);
                break;
            }

            /* Sinon c'est "resultat R" : on le relaie tel quel au tireur. */
            if (strncmp(messageRecu, "resultat ", 9) != 0) {
                printf("Message inattendu du joueur %d : \"%s\", fin.\n",
                       autre + 1, messageRecu);
                break;
            }
            if (envoyer(socketJoueur[courant], messageRecu) <= 0) {
                printf("Impossible d'envoyer au joueur %d, fin.\n", courant + 1);
                break;
            }

            /* --- 3. V3 : "obs J case R" aux spectateurs + historique --- */
            /* Case : 3 caractères max ("J10") ; résultat R : 15 max
             * ("C B7 B9", cf. LG_RES du client).  Les précisions %.3s et
             * %.15s garantissent que le message tient dans LG_MESSAGE. */
            snprintf(reponse, sizeof(reponse), "obs %d %.3s %.15s",
                     courant + 1, caseTiree, messageRecu + 9);
            if (nbCoups < MAX_COUPS) {
                strncpy(historique[nbCoups], reponse, LG_MESSAGE);
                nbCoups++;
            }
            diffuser_spectateurs(spect, &nbSpect, reponse);

            /* --- 4. Inversion des rôles --- */
            courant = autre;
        }

        /* Fin de partie : on ferme les joueurs et les spectateurs, puis on
         * retourne à l'attente de 2 nouveaux joueurs. */
        close(socketJoueur[0]);
        close(socketJoueur[1]);
        fermer_spectateurs(spect, &nbSpect);
    }

    /* Inaccessible : le serveur ne quitte jamais volontairement. */
    close(socketEcoute);
    return 0;
}
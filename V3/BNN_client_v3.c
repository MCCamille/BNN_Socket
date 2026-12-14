/* =====================================================================
 *  BNN - Bataille Navale Net - Client version 3
 *
 *  Un seul programme client.  Le premier message reçu du serveur décide
 *  du rôle :
 *    "start 1" / "start 2" -> mode joueur (identique à la V2) ;
 *    "spect"               -> mode spectateur (V3) : on observe la partie
 *                             sans jouer.
 * ===================================================================== */

#include <stdio.h>
#include <stdlib.h>      /* exit, rand */
#include <unistd.h>      /* close, getpid */
#include <string.h>      /* memset, strncpy, strlen, strcmp, strchr */
#include <ctype.h>       /* toupper */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>  /* struct sockaddr_in */
#include <arpa/inet.h>   /* htons, inet_aton */
#include <time.h>        /* time */
#include <signal.h>      /* signal (SIGPIPE) */

#include "grille.h"

#define LG_MESSAGE 32    /* taille fixe de tous les messages échangés */


/* =====================================================================
 *  Fonctions réseau (identiques à la V2)
 * ===================================================================== */

/* Envoie exactement LG_MESSAGE octets : le message suivi de '\0'.
 * TCP peut n'envoyer qu'une partie des octets : on boucle jusqu'à tout
 * envoyer.  Retourne le nombre d'octets envoyés, ou <= 0 en cas d'erreur. */
static int envoyer(int sock, const char *msg) {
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

/* Reçoit exactement LG_MESSAGE octets dans buf (tableau de taille
 * LG_MESSAGE).  TCP peut livrer un message en plusieurs morceaux : on
 * boucle jusqu'à tout avoir.  Retourne 0 si l'autre côté a fermé la
 * connexion, -1 en cas d'erreur. */
static int recevoir(int sock, char *buf) {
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
 *  Saisie d'une case valide (format "B7") et pas déjà jouée sur ma grille
 *  de tirs.  Remplit buf avec la case normalisée.  (identique à la V2)
 * ===================================================================== */
static void saisir_case(char tirs[N][N], char *buf, int *ligne, int *col) {
    char saisie[32];
    while (1) {
        printf("Case à attaquer (ex: B7) : ");
        fflush(stdout); //Oblige l'affichage immédiat du message
        if (fgets(saisie, sizeof(saisie), stdin) == NULL) {
            printf("\nFin de la saisie, au revoir.\n");
            exit(0);
        }

        /* Ligne trop longue : on vide le reste pour ne pas le relire au
         * tour suivant. */
        if (strchr(saisie, '\n') == NULL) {
            int ch;
            while ((ch = getchar()) != '\n' && ch != EOF);
        }

        if (parse_case(saisie, ligne, col) < 0)
            printf("Case invalide.\n");
        else if (tirs[*ligne][*col] != '.')
            printf("Case déjà jouée.\n");
        else {
            case_vers_texte(*ligne, *col, buf);
            return;
        }
    }
}


/* =====================================================================
 *  Mode JOUEUR : boucle de jeu de la V2, sans changement
 * ===================================================================== */
static void jouer(int sock, int numJoueur) {
    char buffer[LG_MESSAGE];                /* message reçu du serveur */
    char maCase[LG_MESSAGE];                /* case choisie par le joueur */
    char msgRes[LG_MESSAGE];                /* "resultat R" à envoyer */
    char msgFin[LG_MESSAGE];                /* "1wins" ou "2wins" */
    char res[LG_RES];                       /* résultat produit par recevoir_tir */

    char bateaux[N][N];                     /* grille de mes bateaux */
    char tirs[N][N];                        /* grille de mes tirs */
    int  l, c;                              /* coordonnées d'une case */

    int monTour = (numJoueur == 1);         /* le joueur 1 tire en premier */
    printf("La partie commence ! Tu es le joueur %d.\n", numJoueur);

    /* --- Placement des bateaux + affichage initial --- */
    srand(time(NULL) ^ getpid());
    placer_bateaux(bateaux);
    init_grille(tirs);
    afficher_jeu(bateaux, tirs);

    /* --- Boucle de jeu --- */
    while (1) {

        /* --- a. Mon tour : je tire --- */
        if (monTour) {
            saisir_case(tirs, maCase, &l, &c);
            if (envoyer(sock, maCase) <= 0) {
                fprintf(stderr, "Impossible d'envoyer la case au serveur.\n");
                break;
            }

            /* J'attends le résultat de mon tir, relayé par le serveur. */
            if (recevoir(sock, buffer) <= 0) {
                printf("Connexion perdue avec le serveur.\n");
                break;
            }
            /* Un "Xwins" à cet endroit signifierait que l'adversaire a
             * déclaré forfait : improbable, mais on le gère quand même. */
            if (strcmp(buffer, "1wins") == 0 || strcmp(buffer, "2wins") == 0) {
                printf("Partie terminée : %s\n", buffer);
                break;
            }
            if (strncmp(buffer, "resultat ", 9) != 0) {
                fprintf(stderr, "Message inattendu : \"%s\"\n", buffer);
                break;
            }
            /* On applique le résultat à ma grille de tirs. */
            if (noter_resultat(tirs, l, c, buffer + 9) < 0) {
                fprintf(stderr, "Résultat incohérent : \"%s\"\n", buffer + 9);
                break;
            }
            afficher_jeu(bateaux, tirs);
        }
        monTour = 1;                         /* aux tours suivants je tirerai */

        /* --- b. Tour de l'adversaire : il a tiré, le serveur me relaie
         *      son coup sous la forme "continue <case>" --- */
        printf("Attente de l'adversaire...\n");
        if (recevoir(sock, buffer) <= 0) {
            printf("Connexion perdue avec le serveur.\n");
            break;
        }
        if (strcmp(buffer, "1wins") == 0 || strcmp(buffer, "2wins") == 0) {
            printf("Tu as perdu (%s).\n", buffer);
            break;
        }
        if (strncmp(buffer, "continue ", 9) != 0 ||
            parse_case(buffer + 9, &l, &c) < 0) {
            fprintf(stderr, "Message inattendu : \"%s\"\n", buffer);
            break;
        }

        /* --- c. Je subis le tir sur ma grille de bateaux --- */
        printf("L'adversaire a tiré en %s\n", buffer + 9);
        recevoir_tir(bateaux, l, c, res);
        afficher_jeu(bateaux, tirs);

        /* --- d. Ai-je perdu ? --- */
        if (tous_coules(bateaux)) {
            snprintf(msgFin, sizeof(msgFin), "%dwins", 3 - numJoueur);
            envoyer(sock, msgFin);
            printf("Tu as perdu.\n");
            break;
        }

        /* --- e. Sinon je renvoie le résultat du tir adverse au serveur,
         *      pour que l'adversaire puisse mettre à jour sa grille de
         *      tirs. --- */
        snprintf(msgRes, sizeof(msgRes), "resultat %s", res);
        if (envoyer(sock, msgRes) <= 0) {
            printf("Connexion perdue avec le serveur.\n");
            break;
        }
    }
}


/* =====================================================================
 *  Mode SPECTATEUR (V3)
 * ===================================================================== */

/* Applique un message "obs J case R" sur la grille de tirs du joueur J.
 * Exemple : "obs 1 B7 C B7 B9" -> joueur 1, case B7, résultat "C B7 B9".
 * Retourne 0 si le message est correct, -1 sinon. */
static int appliquer_obs(const char *msg, char tirsJ1[N][N], char tirsJ2[N][N]) {
    int  joueur, l, c;
    char caseTxt[4];
    int  debutRes;                          /* position du résultat R dans msg */

    /* %n donne le nombre de caractères lus : le résultat commence là. */
    if (sscanf(msg, "obs %d %3s %n", &joueur, caseTxt, &debutRes) != 2)
        return -1;
    if ((joueur != 1 && joueur != 2) || parse_case(caseTxt, &l, &c) < 0)
        return -1;

    printf("Le joueur %d tire en %s : ", joueur, caseTxt);
    if (joueur == 1)
        return noter_resultat(tirsJ1, l, c, msg + debutRes);
    else
        return noter_resultat(tirsJ2, l, c, msg + debutRes);
}

/* Le spectateur reçoit l'historique ("nb N" puis N messages "obs"), puis
 * affiche chaque nouveau tir jusqu'à la fin de la partie.  Il n'envoie
 * jamais rien au serveur. */
static void observer(int sock) {
    char buffer[LG_MESSAGE];
    char tirsJ1[N][N];                      /* tirs du joueur 1 */
    char tirsJ2[N][N];                      /* tirs du joueur 2 */
    int  nbCoups;

    printf("Tu es spectateur : tu observes la partie en cours.\n");
    init_grille(tirsJ1);
    init_grille(tirsJ2);

    /* --- 1. Historique : nombre de coups déjà joués --- */
    if (recevoir(sock, buffer) <= 0) {
        printf("Connexion perdue avec le serveur.\n");
        return;
    }
    if (sscanf(buffer, "nb %d", &nbCoups) != 1) {
        fprintf(stderr, "Message inattendu : \"%s\"\n", buffer);
        return;
    }

    /* --- 2. Historique : les nbCoups messages "obs" --- */
    for (int i = 0; i < nbCoups; i++) {
        if (recevoir(sock, buffer) <= 0) {
            printf("Connexion perdue avec le serveur.\n");
            return;
        }
        if (appliquer_obs(buffer, tirsJ1, tirsJ2) < 0) {
            fprintf(stderr, "Message inattendu : \"%s\"\n", buffer);
            return;
        }
    }
    afficher_spectateur(tirsJ1, tirsJ2);

    /* --- 3. Suite de la partie, en direct --- */
    while (1) {
        printf("Attente du prochain tir...\n");
        if (recevoir(sock, buffer) <= 0) {
            printf("Le serveur a fermé la connexion.\n");
            break;
        }

        /* Fin de partie */
        if (strcmp(buffer, "1wins") == 0 || strcmp(buffer, "2wins") == 0) {
            printf("Partie terminée : le joueur %c a gagné !\n", buffer[0]);
            break;
        }

        /* Nouveau tir */
        if (appliquer_obs(buffer, tirsJ1, tirsJ2) < 0) {
            fprintf(stderr, "Message inattendu : \"%s\"\n", buffer);
            break;
        }
        afficher_spectateur(tirsJ1, tirsJ2);
    }
}


/* =====================================================================
 *  Programme principal : connexion, puis mode joueur ou spectateur
 * ===================================================================== */
int main(int argc, char *argv[]) {
    int descripteurSocket;
    struct sockaddr_in sockaddrDistant;
    socklen_t longueurAdresse;

    char ip_dest[16];
    int  port_dest;
    char buffer[LG_MESSAGE];                /* premier message du serveur */

    /* Sans cette ligne, un send() vers un serveur déjà déconnecté
     * tuerait le client (signal SIGPIPE).  Là, send() renvoie juste -1. */
    signal(SIGPIPE, SIG_IGN);

    /* --- Ligne de commande : IP + port du serveur --- */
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
    if (connect(descripteurSocket,
                (struct sockaddr *)&sockaddrDistant, longueurAdresse) == -1) {
        perror("Erreur de connexion avec le serveur distant...");
        close(descripteurSocket);
        exit(-2);
    }
    printf("Connexion au serveur %s:%d réussie !\n", ip_dest, port_dest);
    printf("En attente du début de la partie...\n");

    /* --- Premier message : il décide du rôle --- */
    if (recevoir(descripteurSocket, buffer) <= 0) {
        fprintf(stderr, "Le serveur a fermé la connexion avant le début.\n");
        close(descripteurSocket);
        exit(-3);
    }

    if (strcmp(buffer, "start 1") == 0)
        jouer(descripteurSocket, 1);
    else if (strcmp(buffer, "start 2") == 0)
        jouer(descripteurSocket, 2);
    else if (strcmp(buffer, "spect") == 0)
        observer(descripteurSocket);
    else {
        fprintf(stderr, "Message inattendu : \"%s\"\n", buffer);
        close(descripteurSocket);
        exit(-4);
    }

    close(descripteurSocket);
    return 0;
}
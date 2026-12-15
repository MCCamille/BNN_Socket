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
 *  Fonctions réseau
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
 *  de tirs.  Remplit buf avec la case normalisée.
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
 *  Programme principal
 * ===================================================================== */
int main(int argc, char *argv[]) {
    int descripteurSocket;
    struct sockaddr_in sockaddrDistant;
    socklen_t longueurAdresse;

    char ip_dest[16];
    int  port_dest;

    char buffer[LG_MESSAGE];                /* message reçu du serveur */
    char maCase[LG_MESSAGE];                /* case choisie par le joueur */
    char msgRes[LG_MESSAGE];                /* "resultat R" à envoyer */
    char msgFin[LG_MESSAGE];                /* "1wins" ou "2wins" */
    char res[LG_RES];                       /* résultat produit par recevoir_tir */

    char bateaux[N][N];                     /* grille de mes bateaux */
    char tirs[N][N];                        /* grille de mes tirs */
    int  l, c;                              /* coordonnées d'une case */

    int numJoueur;                          /* 1 ou 2, attribué par le serveur */
    int monTour;                            /* 1 si c'est à moi de tirer */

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

    /* --- 1. Attente du message "start 1" / "start 2" --- */
    if (recevoir(descripteurSocket, buffer) <= 0) {
        fprintf(stderr, "Le serveur a fermé la connexion avant le début.\n");
        close(descripteurSocket);
        exit(-3);
    }
    if (strcmp(buffer, "start 1") == 0)       numJoueur = 1;
    else if (strcmp(buffer, "start 2") == 0)  numJoueur = 2;
    else {
        fprintf(stderr, "Message inattendu : \"%s\"\n", buffer);
        close(descripteurSocket);
        exit(-4);
    }
    monTour = (numJoueur == 1);               /* le joueur 1 tire en premier */
    printf("La partie commence ! Tu es le joueur %d.\n", numJoueur);

    /* --- 2. Placement des bateaux + affichage initial --- */
    srand(time(NULL) ^ getpid());
    placer_bateaux(bateaux);
    init_grille(tirs);
    afficher_jeu(bateaux, tirs);

    /* =================================================================
     *  3. Boucle de jeu
     * ================================================================= */
    while (1) {

        /* --- a. Mon tour : je tire --- */
        if (monTour) {
            saisir_case(tirs, maCase, &l, &c);
            if (envoyer(descripteurSocket, maCase) <= 0) {
                fprintf(stderr, "Impossible d'envoyer la case au serveur.\n");
                break;
            }

            /* J'attends le résultat de mon tir, relayé par le serveur. */
            if (recevoir(descripteurSocket, buffer) <= 0) {
                printf("Connexion perdue avec le serveur.\n");
                break;
            }
            /* "Xwins" ici : l'adversaire vient de perdre son dernier bateau
             * et me déclare gagnant (X = mon numéro). */
            if (strcmp(buffer, "1wins") == 0 || strcmp(buffer, "2wins") == 0) {
                if (buffer[0] - '0' == numJoueur)
                    printf("Tu as gagné !\n");
                else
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
        if (recevoir(descripteurSocket, buffer) <= 0) {
            printf("Connexion perdue avec le serveur.\n");
            break;
        }
        if (strcmp(buffer, "1wins") == 0 || strcmp(buffer, "2wins") == 0) {
            if (buffer[0] - '0' == numJoueur)
                printf("Tu as gagné !\n");
            else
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

        /* --- d. Ai-je perdu ?  Si oui je déclare l'autre joueur gagnant ;
         *      c'est lui qui verra "Tu as gagné !" en recevant "Xwins". --- */
        if (tous_coules(bateaux)) {
            snprintf(msgFin, sizeof(msgFin), "%dwins", 3 - numJoueur);
            envoyer(descripteurSocket, msgFin);
            printf("Tu as perdu.\n");
            break;
        }

        /* --- e. Sinon je renvoie le résultat du tir adverse au serveur,
         *      pour que l'adversaire puisse mettre à jour sa grille de
         *      tirs. --- */
        snprintf(msgRes, sizeof(msgRes), "resultat %s", res);
        if (envoyer(descripteurSocket, msgRes) <= 0) {
            printf("Connexion perdue avec le serveur.\n");
            break;
        }
    }

    close(descripteurSocket);
    return 0;
}
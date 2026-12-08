#include <stdio.h>
#include <stdlib.h>      /* exit, rand, srand */
#include <unistd.h>      /* close */
#include <string.h>      /* memset, strncpy, strlen */
#include <ctype.h>       /* toupper */
#include <time.h>        /* time (pour srand) */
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
 * Fonctions de grille
 * ===================================================================== */

/* Remplit la grille de '.' (case jamais jouée). */
void init_grille(char g[N][N]) {
    for (int l = 0; l < N; l++)
        for (int c = 0; c < N; c++)
            g[l][c] = '.';
}

/* Affiche la grille : lettres des colonnes en haut, numéros de lignes à gauche. */
void afficher_grille(char g[N][N]) {
    printf("\n    A B C D E F G H I J\n");
    for (int l = 0; l < N; l++) {
        printf("%2d  ", l + 1);
        for (int c = 0; c < N; c++)
            printf("%c ", g[l][c]);
        printf("\n");
    }
    printf("\n");
}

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

/* Inverse de parse_case : ligne=6, col=1 -> "B7". buf doit faire au moins 4 octets. */
void case_vers_texte(int ligne, int col, char *buf) {
    sprintf(buf, "%c%d", 'A' + col, ligne + 1);
}

/* Tire une case au hasard parmi celles jamais jouées. */
void tirer_case(char g[N][N], char *buf, int *ligne, int *col) {
    do {
        *ligne = rand() % N;
        *col = rand() % N;
    } while (g[*ligne][*col] != '.');
    case_vers_texte(*ligne, *col, buf);
}

/* Marque une case comme jouée. */
void marquer(char g[N][N], int ligne, int col) {
    g[ligne][col] = 'X';
}


/* =====================================================================
 * Programme principal
 * ===================================================================== */

int main(int argc, char *argv[]) {
    int socketEcoute;                          /* socket d'attente des connexions */
    int socketDialogue;                        /* socket de dialogue avec un client */
    struct sockaddr_in pointDeRencontreLocal;
    struct sockaddr_in pointDeRencontreDistant;
    socklen_t longueurAdresse;

    char messageRecu[LG_MESSAGE];              /* case reçue du client */
    char caseServeur[LG_MESSAGE];              /* case choisie par le serveur */
    char tirs[N][N];                           /* grille des tirs du serveur */
    int l, c;                                  /* coordonnées d'une case */
    int nbTirs;                                /* nombre de tirs du serveur */

    /* Sans cette ligne, un send() vers un client déjà déconnecté
     * tuerait le serveur (signal SIGPIPE). Là, send() renvoie juste -1. */
    signal(SIGPIPE, SIG_IGN);

    /* Initialise le générateur aléatoire, sinon les tirs sont les mêmes à chaque lancement */
    srand(time(NULL));

    /* --- Création de la socket d'écoute --- */
    socketEcoute = socket(AF_INET, SOCK_STREAM, 0);
    if (socketEcoute < 0) {
        perror("socket");
        exit(-1);
    }
    printf("Socket créée avec succès ! (%d)\n", socketEcoute);

    /* Permet de relancer le serveur tout de suite après un Ctrl-C
     * (évite l'erreur "bind: Address already in use") */
    int opt = 1;
    setsockopt(socketEcoute, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    /* --- Attachement de la socket au port local --- */
    longueurAdresse = sizeof(pointDeRencontreLocal);
    memset(&pointDeRencontreLocal, 0x00, longueurAdresse);
    pointDeRencontreLocal.sin_family = AF_INET;
    pointDeRencontreLocal.sin_addr.s_addr = htonl(INADDR_ANY); /* toutes les interfaces */
    pointDeRencontreLocal.sin_port = htons(PORT);

    if (bind(socketEcoute, (struct sockaddr *)&pointDeRencontreLocal, longueurAdresse) < 0) {
        perror("bind");
        exit(-2);
    }
    printf("Socket attachée avec succès au port %d !\n", PORT);

    /* --- Mise en écoute (file d'attente de 5 connexions) --- */
    if (listen(socketEcoute, 5) < 0) {
        perror("listen");
        exit(-3);
    }
    printf("Socket placée en écoute passive ...\n");

    /* =================================================================
     * Boucle externe : attente des clients. Un serveur ne quitte jamais.
     * ================================================================= */
    while (1) {
        printf("\nAttente d'une demande de connexion (quitter avec Ctrl-C)\n");

        /* accept() modifie longueurAdresse : on le réinitialise à chaque fois */
        longueurAdresse = sizeof(pointDeRencontreDistant);
        socketDialogue = accept(socketEcoute, (struct sockaddr *)&pointDeRencontreDistant,
                                &longueurAdresse);           /* appel bloquant */
        if (socketDialogue < 0) {
            perror("accept");
            continue;                         /* on n'arrête pas le serveur */
        }
        printf("Client connecté : %s:%d\n",
               inet_ntoa(pointDeRencontreDistant.sin_addr),
               ntohs(pointDeRencontreDistant.sin_port));

        /* Nouvelle partie : grille des tirs vide */
        init_grille(tirs);
        nbTirs = 0;

        /* Le serveur annonce le début de la partie */
        if (envoyer(socketDialogue, "start") <= 0) {
            perror("envoi start");
            close(socketDialogue);
            continue;
        }
        printf("Message \"start\" envoyé, la partie commence.\n");

        /* =============================================================
         * Boucle interne : la partie avec ce client
         * ============================================================= */
        while (1) {
            /* 1. Attente de la case jouée par le client */
            int lus = recevoir(socketDialogue, messageRecu);
            if (lus == 0) {
                printf("Le client s'est déconnecté.\n");
                break;                        /* retour à accept() */
            }
            if (lus < 0) {
                perror("recevoir");
                break;
            }

            /* On ne fait pas confiance au réseau : on vérifie la case reçue */
            if (parse_case(messageRecu, &l, &c) < 0) {
                printf("Case reçue invalide : \"%s\", fin de la partie.\n", messageRecu);
                break;
            }
            printf("Le client a tiré en %s\n", messageRecu);

            /* 2. En V0 il n'y a pas de fin de partie : si les 100 cases ont été
             *    jouées, on repart d'une grille vide (sinon tirer_case boucle à l'infini) */
            if (nbTirs == N * N) {
                init_grille(tirs);
                nbTirs = 0;
            }

            /* 3. Le serveur choisit une case au hasard, la marque et l'envoie */
            tirer_case(tirs, caseServeur, &l, &c);
            marquer(tirs, l, c);
            nbTirs++;
            printf("Le serveur tire en %s\n", caseServeur);

            if (envoyer(socketDialogue, caseServeur) <= 0) {
                printf("Impossible d'envoyer au client, fin de la partie.\n");
                break;
            }
        }

        /* Fin de la partie avec ce client : on libère sa socket */
        close(socketDialogue);
    }

    /* Jamais atteint, mais on ferme proprement par principe */
    close(socketEcoute);
    return 0;
}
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

/* Place les bateaux au hasard, sans chevauchement. */
void placer_bateaux(char g[N][N]) {
    int tailles[] = {5, 4, 3, 3, 2};
    init_grille(g);

    for (int b = 0; b < 5; b++) {
        int t = tailles[b];
        int place = 0;
        while (!place) {
            int horiz = rand() % 2;
            int l = rand() % (horiz ? N : N - t + 1);
            int c = rand() % (horiz ? N - t + 1 : N);

            int libre = 1;
            for (int i = 0; i < t; i++)
                if (g[l + (horiz ? 0 : i)][c + (horiz ? i : 0)] != '.')
                    libre = 0;

            if (libre) {
                for (int i = 0; i < t; i++)
                    g[l + (horiz ? 0 : i)][c + (horiz ? i : 0)] = 'B';
                place = 1;
            }
        }
    }
}

/* Tir adverse : 'X' = bateau touché, 'O' = dans l'eau. */
void recevoir_tir(char g[N][N], int l, int c) {
    if (g[l][c] == 'B') g[l][c] = 'X';
    else if (g[l][c] == '.') g[l][c] = 'O';
}

/* Retourne 1 s'il ne reste plus aucune case de bateau intacte. */
int tous_coules(char g[N][N]) {
    for (int l = 0; l < N; l++)
        for (int c = 0; c < N; c++)
            if (g[l][c] == 'B') return 0;
    return 1;
}

void afficher_jeu(char bateaux[N][N], char tirs[N][N]) {
    printf("\n--- Mes bateaux ---");
    afficher_grille(bateaux);
    printf("--- Mes tirs ---");
    afficher_grille(tirs);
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
    char reponse[LG_MESSAGE];                  /* "continue " + case */
    char tirs[N][N];                           /* grille des tirs du serveur */
    char bateaux[N][N];                        /* grille des bateaux du serveur */
    int l, c;                                  /* coordonnées d'une case */
    int nbTirs;                                /* nombre de tirs du serveur */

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
            recevoir_tir(bateaux, l, c);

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
            tirer_case(tirs, caseServeur, &l, &c);
            marquer(tirs, l, c);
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
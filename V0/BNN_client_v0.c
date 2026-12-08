#include <stdio.h>
#include <stdlib.h>      /* exit */
#include <unistd.h>      /* close */
#include <string.h>      /* memset, strncpy, strlen, strcmp, strchr */
#include <ctype.h>       /* toupper */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>  /* struct sockaddr_in */
#include <arpa/inet.h>   /* htons, inet_aton */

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

/* Demande une case à l'utilisateur jusqu'à ce qu'elle soit valide ET jamais jouée.
 * Remplit buf avec la case normalisée (ex : "b7" -> "B7"). */
void saisir_case(char g[N][N], char *buf, int *ligne, int *col) {
    char saisie[32];
    while (1) {
        printf("Case à attaquer (ex: B7) : ");
        fflush(stdout);
        if (fgets(saisie, sizeof(saisie), stdin) == NULL) {
            printf("\nFin de la saisie, au revoir.\n");
            exit(0);
        }

        /* Ligne trop longue : on vide le reste pour ne pas le relire au tour suivant */
        if (strchr(saisie, '\n') == NULL) {
            int ch;
            while ((ch = getchar()) != '\n' && ch != EOF);
        }

        if (parse_case(saisie, ligne, col) < 0)
            printf("Case invalide.\n");
        else if (g[*ligne][*col] != '.')
            printf("Case déjà jouée.\n");
        else {
            case_vers_texte(*ligne, *col, buf);
            return;
        }
    }
}

/* Marque une case comme jouée. */
void marquer(char g[N][N], int ligne, int col) {
    g[ligne][col] = 'X';
}


/* =====================================================================
 * Programme principal
 * ===================================================================== */

int main(int argc, char *argv[]) {
    int descripteurSocket;
    struct sockaddr_in sockaddrDistant;
    socklen_t longueurAdresse;

    char ip_dest[16];
    int port_dest;

    char buffer[LG_MESSAGE];                   /* message reçu du serveur */
    char maCase[LG_MESSAGE];                   /* case choisie par le joueur */
    char tirs[N][N];                           /* grille des tirs du joueur */
    int l, c;                                  /* coordonnées d'une case */
    int nbTirs = 0;                            /* nombre de tirs du joueur */

    /* L'IP et le port du serveur sont passés sur la ligne de commande.
     * Il faut 2 arguments, donc argc doit valoir au moins 3. */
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
    if (connect(descripteurSocket, (struct sockaddr *)&sockaddrDistant, longueurAdresse) == -1) {
        perror("Erreur de connexion avec le serveur distant...");
        close(descripteurSocket);
        exit(-2);
    }
    printf("Connexion au serveur %s:%d réussie !\n", ip_dest, port_dest);
    printf("En attente du début de la partie...\n");

    /* --- 1. Attente du message "start" --- */
    if (recevoir(descripteurSocket, buffer) <= 0) {
        fprintf(stderr, "Le serveur a fermé la connexion avant le début de la partie.\n");
        close(descripteurSocket);
        exit(-3);
    }
    if (strcmp(buffer, "start") != 0) {
        fprintf(stderr, "Message inattendu : \"%s\" (\"start\" attendu).\n", buffer);
        close(descripteurSocket);
        exit(-4);
    }
    printf("La partie commence !\n");

    /* --- 2. Affichage de la grille de tir vide --- */
    init_grille(tirs);
    afficher_grille(tirs);

    /* =================================================================
     * --- 3. Boucle de jeu (pas de fin de partie en V0) ---
     * ================================================================= */
    while (1) {
        /* En V0 il n'y a pas de fin de partie : si les 100 cases ont été
         * jouées, on repart d'une grille vide pour ne pas bloquer la saisie */
        if (nbTirs == N * N) {
            printf("Toutes les cases ont été jouées, nouvelle grille.\n");
            init_grille(tirs);
            nbTirs = 0;
        }

        /* a. Le joueur choisit une case */
        saisir_case(tirs, maCase, &l, &c);

        /* b. Envoi de la case au serveur */
        if (envoyer(descripteurSocket, maCase) <= 0) {
            fprintf(stderr, "Impossible d'envoyer la case au serveur.\n");
            break;
        }

        /* c. Mise à jour et affichage de la grille */
        marquer(tirs, l, c);
        nbTirs++;
        afficher_grille(tirs);
        printf("Attente du tir du serveur...\n");

        /* d. Attente de la case jouée par le serveur */
        int lus = recevoir(descripteurSocket, buffer);
        if (lus == 0) {
            printf("Le serveur s'est déconnecté.\n");
            break;
        }
        if (lus < 0) {
            perror("recevoir");
            break;
        }
        printf("Le serveur a tiré en %s\n\n", buffer);
    }

    /* On ferme la ressource avant de quitter */
    close(descripteurSocket);
    return 0;
}
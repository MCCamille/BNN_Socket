/* =====================================================================
 * CLIENT de la bataille navale avec 2 joueurs
 *
 * Messages échangés (toujours LG_MESSAGE octets) :
 *   serveur -> client : "start 1" / "start 2"   la partie commence, je suis J1 / J2
 *   client -> serveur : "B7"                    je tire en B7
 *   serveur -> client : "resultat ..."          résultat de mon tir
 *                ou     "Xwins"                 l'adversaire a perdu, X a gagné
 *   serveur -> client : "continue C4"           l'adversaire tire en C4
 *   client -> serveur : "resultat ..."          résultat de son tir
 *   client -> serveur : "Xwins"                 (seulement si j'ai perdu)
 * ===================================================================== */

#include <stdio.h>
#include <stdlib.h> /* exit, rand */
#include <unistd.h> /* close, getpid */
#include <string.h> /* memset, strncpy, strlen, strcmp, strchr */
#include <ctype.h>  /* toupper */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h> /* struct sockaddr_in */
#include <arpa/inet.h>  /* htons, inet_aton */
#include <signal.h>     /* signal (SIGPIPE) */

#include <time.h> /* time pour le hasard */
#include "grille.h"

#define LG_MESSAGE 32 /* taille fixe de tous les messages échangés */

/* =====================================================================
 * Fonctions réseau
 * ===================================================================== */

/* Envoie exactement LG_MESSAGE octets : le message suivi de '\0'.
 * TCP peut n'envoyer qu'une partie des octets : on boucle jusqu'à tout envoyer.
 * Retourne le nombre d'octets envoyés, ou <= 0 en cas d'erreur. */
int envoyer(int sock, const char *msg)
{
    char texte[LG_MESSAGE];
    memset(texte, 0, LG_MESSAGE);
    strncpy(texte, msg, LG_MESSAGE - 1);

    int total = 0;
    while (total < LG_MESSAGE)
    {
        int n = send(sock, texte + total, LG_MESSAGE - total, 0);
        if (n <= 0)
            return n; /* erreur ou socket fermée */
        total += n;
    }
    return total;
}

/* Reçoit exactement LG_MESSAGE octets dans texte (tableau de taille LG_MESSAGE).
 * TCP peut livrer un message en plusieurs morceaux : on boucle jusqu'à tout avoir.
 * Retourne 0 si l'autre côté a fermé la connexion, -1 en cas d'erreur. */
int recevoir(int sock, char *texte)
{
    int total = 0;
    while (total < LG_MESSAGE)
    {
        int n = recv(sock, texte + total, LG_MESSAGE - total, 0);
        if (n <= 0)
            return n; /* 0 = déconnexion, -1 = erreur */
        total += n;
    }
    texte[LG_MESSAGE - 1] = '\0'; /* sécurité : chaîne toujours terminée */
    return total;
}

/* Crée un socket client et se connecte au serveur (adresse IP + port). */
int se_connecter(const char *ip, int port)
{
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
    {
        perror("Erreur en création de la socket...");
        exit(-1);
    }

    struct sockaddr_in adresse;
    memset(&adresse, 0, sizeof(adresse));
    adresse.sin_family = AF_INET;
    adresse.sin_port = htons(port);
    if (inet_aton(ip, &adresse.sin_addr) == 0)
    {
        fprintf(stderr, "Adresse IP invalide : %s\n", ip);
        close(sock);
        exit(-1);
    }

    if (connect(sock, (struct sockaddr *)&adresse, sizeof(adresse)) == -1)
    {
        perror("Erreur de connexion avec le serveur distant...");
        close(sock);
        exit(-2);
    }

    printf("Connexion au serveur %s:%d réussie !\n", ip, port);
    return sock;
}

/* Attend "start 1" ou "start 2". Retourne mon numéro de joueur (1 ou 2).
 * Quitte le programme si autre chose arrive. */
int attendre_debut(int sock)
{
    char message[LG_MESSAGE];
    int num;

    printf("En attente du début de la partie...\n");

    if (recevoir(sock, message) <= 0)
    {
        fprintf(stderr, "Le serveur a fermé la connexion avant le début de la partie.\n");
        close(sock);
        exit(-3);
    }

    if (strcmp(message, "start 1") == 0)
        num = 1;
    else if (strcmp(message, "start 2") == 0)
        num = 2;
    else
    {
        fprintf(stderr, "Message inattendu : \"%s\" (\"start 1\" ou \"start 2\" attendu).\n", message);
        close(sock);
        exit(-4);
    }

    printf("La partie commence ! Tu es le joueur %d.\n", num);
    return num;
}

/* =====================================================================
 * Fonctions de jeu
 * ===================================================================== */

/* Demande une case à l'utilisateur jusqu'à ce qu'elle soit valide ET jamais jouée.
 * Remplit texte (ex : "b7" -> "B7"). */
void saisir_case(char g[N][N], char *texte, int *ligne, int *col)
{
    char saisie[32];
    while (1)
    {
        printf("Case à attaquer (ex: B7) : ");
        fflush(stdout);
        if (fgets(saisie, sizeof(saisie), stdin) == NULL)
        {
            printf("\nFin de la saisie, au revoir.\n");
            exit(0);
        }

        /* Ligne trop longue : on vide le reste pour ne pas le relire au tour suivant */
        if (strchr(saisie, '\n') == NULL)
        {
            int ch = getchar();

            while (ch != '\n' && ch != EOF)
            {
                ch = getchar();
            }
        }

        if (parse_case(saisie, ligne, col) < 0)
            printf("Case invalide.\n");
        else if (g[*ligne][*col] != '.')
            printf("Case déjà jouée.\n");
        else
        {
            case_vers_texte(*ligne, *col, texte);
            return;
        }
    }
}

/* Mon tour : je tire, puis je lis le résultat.
 * Retourne 1 si la partie continue, 0 s'il faut l'arrêter. */
int envoyer_tir_client(int sock, int num, char bateaux[N][N], char tirs[N][N])
{
    char ma_case[LG_MESSAGE];
    char message[LG_MESSAGE];
    int ligne, col;

    saisir_case(tirs, ma_case, &ligne, &col);
    if (envoyer(sock, ma_case) <= 0)
    {
        fprintf(stderr, "Impossible d'envoyer la case au serveur.\n");
        return 0;
    }
    printf("Attente du serveur...\n");

    if (recevoir(sock, message) <= 0)
    {
        printf("Connexion perdue avec le serveur.\n");
        return 0;
    }

    /* "Xwins" : l'adversaire vient de perdre son dernier bateau (X = mon numéro) */
    if (strcmp(message, "1wins") == 0 || strcmp(message, "2wins") == 0)
    {
        if (message[0] - '0' == num)
            printf("Tu as gagné !\n");
        else
            printf("Partie terminée : %s\n", message);
        return 0;
    }

    /* Réponse attendue : "resultat " suivi du résultat (d'où message + 9) */
    if (strncmp(message, "resultat ", 9) != 0 ||
        noter_resultat(tirs, ligne, col, message + 9) < 0)
    {
        fprintf(stderr, "Résultat du tir non reçu : \"%s\"\n", message);
        return 0;
    }

    afficher_jeu(bateaux, tirs);
    return 1;
}

/* Tour de l'adversaire : soit le serveur annonce la fin, soit il relaie son tir.
 * Retourne 1 si la partie continue, 0 si elle est finie. */
int recevoir_tir_serveur(int sock,int num, char bateaux[N][N], char tirs[N][N])
{
    char message[LG_MESSAGE];
    char reponse[LG_MESSAGE];
    char resultat[LG_RES];
    int ligne, col;

    printf("Attente de l'adversaire...\n");
    if (recevoir(sock, message) <= 0)
    {
        printf("Connexion perdue avec le serveur.\n");
        return 0;
    }

    if (strcmp(message, "1wins") == 0 || strcmp(message, "2wins") == 0)
    {
        if (message[0] - '0' == num)
            printf("Tu as gagné !\n");
        else
            printf("Tu as perdu (%s).\n", message);
        return 0;
    }

    /* Sinon : "continue " suivi de la case (d'où message + 9) */
    if (strncmp(message, "continue ", 9) != 0 || parse_case(message + 9, &ligne, &col) < 0)
    {
        fprintf(stderr, "Message inattendu : \"%s\"\n", message);
        return 0;
    }

    printf("L'adversaire a tiré en %s\n", message + 9);
    recevoir_tir(bateaux, ligne, col, resultat);
    afficher_jeu(bateaux, tirs);

    /* Ai-je perdu ? Je déclare l'autre joueur gagnant (3 - num) */
    if (tous_coules(bateaux))
    {
        snprintf(reponse, sizeof(reponse), "%dwins", 3 - num);
        envoyer(sock, reponse);
        printf("Tu as perdu.\n");
        return 0;
    }

    /* Sinon je renvoie le résultat du tir adverse au serveur */
    snprintf(reponse, sizeof(reponse), "resultat %s", resultat);
    if (envoyer(sock, reponse) <= 0)
    {
        fprintf(stderr, "Impossible d'envoyer le résultat au serveur.\n");
        return 0;
    }

    return 1;
}

/* =====================================================================
 * Programme principal
 * ===================================================================== */

int main(int argc, char *argv[])
{
    char bateaux[N][N]; /* mes bateaux */
    char tirs[N][N];    /* les tirs que j'ai faits */

    /* Sans cette ligne, un send() vers un serveur déjà déconnecté
     * tuerait le client (SIGPIPE). Là, send() renvoie juste -1. */
    signal(SIGPIPE, SIG_IGN);

    /* 1. Lecture de l'IP et du port sur la ligne de commande */
    if (argc <= 2)
    {
        printf("USAGE : %s ip port\n", argv[0]);
        printf("  ex  : %s 127.0.0.1 5000\n", argv[0]);
        exit(-1);
    }

    char ip[16];
    int port;
    strncpy(ip, argv[1], 15);
    ip[15] = '\0';
    sscanf(argv[2], "%d", &port);

    /* 2. Connexion et attente du début (le serveur me donne mon numéro) */
    int sock = se_connecter(ip, port);
    int num = attendre_debut(sock);

    /* 3. Préparation des grilles */
    srand(time(NULL) ^ getpid());
    placer_bateaux(bateaux);
    init_grille(tirs);
    afficher_jeu(bateaux, tirs);

    /* 4. Partie : le joueur 1 tire en premier, puis on alterne.
     *    Le joueur 2 commence directement par attendre le tir adverse. */
    int mon_tour = (num == 1);
    while (1)
    {
        if (mon_tour && !envoyer_tir_client(sock,num, bateaux, tirs))
            break;
        mon_tour = 1; /* aux tours suivants, je tirerai toujours */
        if (!recevoir_tir_serveur(sock,num, bateaux, tirs))
            break;
    }

    close(sock);
    return 0;
}
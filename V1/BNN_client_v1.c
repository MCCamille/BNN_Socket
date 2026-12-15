/* =====================================================================
 * CLIENT de la bataille navale.   Lancement : ./client ip port
 *
 * Messages échangés (toujours LG_MESSAGE octets) :
 *   serveur -> client : "start"         la partie commence
 *   client -> serveur : "B7"            je tire en B7
 *   serveur -> client : "res ..."       résultat de mon tir
 *   serveur -> client : "1wins"         j'ai gagné
 *                ou     "continue C4"   le serveur tire en C4
 *   client -> serveur : "res ..."       résultat de son tir
 *   client -> serveur : "2wins"         (seulement si j'ai perdu)
 * ===================================================================== */

#include <stdio.h>
#include <stdlib.h> /* exit */
#include <unistd.h> /* close */
#include <string.h> /* memset, strncpy, strlen, strcmp, strchr */
#include <ctype.h>  /* toupper */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h> /* struct sockaddr_in */
#include <arpa/inet.h>  /* htons, inet_aton */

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
    memset(texte, 0, LG_MESSAGE); // Remplit une zone mémoire avec une valeur précise
    strncpy(texte, msg, LG_MESSAGE - 1); // Copie au maximum LG_MESSAGE - 1 caractères de msg vers texte

    int total = 0;
    while (total < LG_MESSAGE)
    {
        int n = send(sock, texte + total, LG_MESSAGE - total, 0); // n est le nombre d'octets envoyés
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
        int n = recv(sock, texte + total, LG_MESSAGE - total, 0); // Reçoit des données depuis une socket
        if (n <= 0)
            return n; /* 0 = déconnexion, -1 = erreur */
        total += n;
    }
    texte[LG_MESSAGE - 1] = '\0'; /* sécurité : chaîne toujours terminée */
    return total;
}


// Créer un socket client et de se connecter à un serveur distant a partir de son adresse IP et port
int se_connecter(const char *ip, int port)
{
    int sock = socket(AF_INET, SOCK_STREAM, 0); //création socket
    if (sock < 0)
    {
        perror("Erreur en création de la socket...");
        exit(-1);
    }

    struct sockaddr_in adresse; //structure pour stocker les infos serveur 
    memset(&adresse, 0, sizeof(adresse));
    adresse.sin_family = AF_INET; //utilisation de l'IPv4
    adresse.sin_port = htons(port);
    if (inet_aton(ip, &adresse.sin_addr) == 0)
    {
        fprintf(stderr, "Adresse IP invalide : %s\n", ip);
        close(sock);
        exit(-1);
    }

    //le client se connecte au serveur distant
    if (connect(sock, (struct sockaddr *)&adresse, sizeof(adresse)) == -1)
    {
        perror("Erreur de connexion avec le serveur distant...");
        close(sock);
        exit(-2);
    }

    printf("Connexion au serveur %s:%d réussie !\n", ip, port);
    return sock;
}

/* Attend le message "start". Quitte le programme si autre chose arrive. */
void attendre_debut(int sock)
{
    char message[LG_MESSAGE];

    printf("En attente du début de la partie...\n");

    if (recevoir(sock, message) <= 0)
    {
        fprintf(stderr, "Le serveur a fermé la connexion avant le début de la partie.\n");
        close(sock);
        exit(-3);
    }
    if (strcmp(message, "start") != 0)
    {
        fprintf(stderr, "Message inattendu : \"%s\" (\"start\" attendu).\n", message);
        close(sock);
        exit(-4);
    }

    printf("La partie commence !\n");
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
        fflush(stdout);//Oblige l'affichage immédiat du message avant de passer a la suite
        if (fgets(saisie, sizeof(saisie), stdin) == NULL) //récupère la saisie de l'utilisateur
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
 * Retourne 1 si tout va bien, 0 s'il faut arrêter la partie. */
int envoyer_tir_client(int sock, char bateaux[N][N], char tirs[N][N])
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

    /* Réponse attendue : "res " suivi du résultat (d'où message + 4) */
    if (recevoir(sock, message) <= 0 ||
        strncmp(message, "res ", 4) != 0 ||
        noter_resultat(tirs, ligne, col, message + 4) < 0)
    {
        fprintf(stderr, "Résultat du tir non reçu.\n");
        return 0;
    }
    return 1;
}



/* Tour du serveur : soit il annonce ma victoire, soit il tire.
 * Retourne 1 si la partie continue, 0 si elle est finie. */
int recevoir_tir_serveur(int sock, char bateaux[N][N], char tirs[N][N])
{
    char message[LG_MESSAGE];
    char reponse[LG_MESSAGE];
    char resultat[LG_RES];
    int ligne, col;

    if (recevoir(sock, message) <= 0)
    {
        printf("Connexion perdue avec le serveur.\n");
        return 0;
    }

    if (strcmp(message, "1wins") == 0)
    {
        printf("Tu as gagné !\n");
        return 0;
    }

    /* Sinon : "continue " suivi de la case (d'où message + 9)  */
    if (strncmp(message, "continue ", 9) != 0 || parse_case(message + 9, &ligne, &col) < 0) // Vérifie si le message commence par "continue " et parse la case
    {
        fprintf(stderr, "Message inattendu : \"%s\"\n", message);
        return 0;
    }

    printf("Le serveur a tiré en %s\n", message + 9);
    recevoir_tir(bateaux, ligne, col, resultat);

    if (resultat[0] == 'O')
        printf("À l'eau.\n");
    else if (resultat[0] == 'X')
        printf("Un de tes bateaux est touché !\n");
    else
        printf("*** UN DE TES BATEAUX EST COULÉ ! ***\n");
    afficher_jeu(bateaux, tirs);

    /* J'envoie le résultat au serveur */
    snprintf(reponse, sizeof(reponse), "res %s", resultat); // Prépare le message à envoyer au serveur  
    if (envoyer(sock, reponse) <= 0)
    {
        fprintf(stderr, "Impossible d'envoyer le résultat au serveur.\n");
        return 0;
    }

    /* Verifie si le joueur a perdu */
    if (tous_coules(bateaux))
    {
        envoyer(sock, "2wins");
        printf("Le serveur a gagné.\n");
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

    /* 1. Lecture de l'IP et du port sur la ligne de commande */
    if (argc <= 2)
    {
        printf("USAGE : %s ip port\n", argv[0]);
        printf("  ex  : %s 127.0.0.1 5000\n", argv[0]);
        exit(-1);
    }

    char ip[16];
    int port;
    strncpy(ip, argv[1], 15); // Copie dans ip avec une limite de 15 caractères
    ip[15] = '\0'; // Assure que la chaîne est terminée par un caractère nul
    sscanf(argv[2], "%d", &port); // Lit le port à partir de la chaîne argv[2]

    /* 2. Connexion et attente du début */
    int sock = se_connecter(ip, port); // Crée un socket client et se connecte au serveur distant
    attendre_debut(sock); // Attend le message "start" du serveur pour commencer la partie

    /* 3. Préparation des grilles */
    srand(time(NULL) ^ getpid()); // Initialise le générateur de nombres aléatoires avec une combinaison du temps actuel et de l'ID du processus
    placer_bateaux(bateaux); // Place les bateaux aléatoirement sur la grille des bateaux
    init_grille(tirs); // Initialise la grille des tirs avec des cases vides
    afficher_jeu(bateaux, tirs); // Affiche les deux grilles : celle des bateaux et celle des tirs

    /* 4. Partie : mon tir, puis celui du serveur, jusqu'à la fin */
    while (1)
    {
        if (!envoyer_tir_client(sock, bateaux, tirs))
            break;
        if (!recevoir_tir_serveur(sock, bateaux, tirs))
            break;
    }

    close(sock);
    return 0;
}
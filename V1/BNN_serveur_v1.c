/* =====================================================================
 * SERVEUR de la bataille navale.   Lancement : ./serveur
 * Il joue contre le client en tirant au hasard.
 * (La liste des messages échangés est en haut du fichier client.)
 * ===================================================================== */

#include <stdio.h>
#include <stdlib.h>     /* exit, rand, srand */
#include <unistd.h>     /* close, getpid */
#include <string.h>     /* memset, strncpy, strcmp */
#include <time.h>       /* time */
#include <signal.h>     /* signal */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h> /* struct sockaddr_in */
#include <arpa/inet.h>  /* htons, htonl, inet_ntoa */
#include "grille.h"

#define PORT 5000     /* port d'écoute du serveur */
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

/* Reçoit exactement LG_MESSAGE octets dans buf (tableau de taille LG_MESSAGE).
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

/* Crée la socket d'écoute sur PORT. Quitte le programme en cas d'erreur. */
int creer_socket_ecoute(void)
{
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0)
    {
        perror("socket");
        exit(-1);
    }
    printf("Socket créée avec succès ! (%d)\n", sock);

    /* Permet de relancer le serveur tout de suite après un Ctrl-C */
    int option = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &option, sizeof(option));

    struct sockaddr_in adresse;
    memset(&adresse, 0, sizeof(adresse));
    adresse.sin_family = AF_INET;
    adresse.sin_addr.s_addr = htonl(INADDR_ANY); /* toutes les interfaces */
    adresse.sin_port = htons(PORT);

    if (bind(sock, (struct sockaddr *)&adresse, sizeof(adresse)) < 0)
    {
        perror("bind");
        exit(-2);
    }
    printf("Socket attachée avec succès au port %d !\n", PORT);

    if (listen(sock, 5) < 0)
    {
        perror("listen");
        exit(-3);
    }
    printf("Socket placée en écoute passive ...\n");

    return sock;
}

/* Attend un client. Retourne la socket de dialogue, ou -1 en cas d'erreur. */
int attendre_client(int sock_ecoute)
{
    struct sockaddr_in adresse_client;
    socklen_t longueur = sizeof(adresse_client);

    printf("\nAttente d'une demande de connexion (quitter avec Ctrl-C)\n");

    int sock = accept(sock_ecoute, (struct sockaddr *)&adresse_client, &longueur);
    if (sock < 0)
    {
        perror("accept");
        return -1;
    }

    printf("Client connecté : %s:%d\n",
           inet_ntoa(adresse_client.sin_addr),
           ntohs(adresse_client.sin_port));
    return sock;
}

/* =====================================================================
 * Fonctions de jeu
 * ===================================================================== */

/* Choisit au hasard une case jamais jouée. */
void tirer_case(char tirs[N][N], char *texte, int *ligne, int *col)
{
    do
    {
        *ligne = rand() % N;
        *col = rand() % N;
    } while (tirs[*ligne][*col] != VIDE);

    case_vers_texte(*ligne, *col, texte);
}

/* Le client tire : on répond "res ...", et "1wins" s'il a tout coulé.
 * Retourne 1 si la partie continue, 0 si elle est finie. */
int traiter_tir_client(int sock, const char *message,
                       char bateaux[N][N], char tirs[N][N])
{
    char reponse[LG_MESSAGE];
    char resultat[LG_RES];
    int ligne, col;

    if (parse_case(message, &ligne, &col) < 0)
    {
        printf("Message inattendu : \"%s\", fin de la partie.\n", message);
        return 0;
    }

    printf("Le client a tiré en %s\n", message);
    recevoir_tir(bateaux, ligne, col, resultat);
    if (resultat[0] == 'C')
        printf("*** UN BATEAU DU SERVEUR EST COULÉ ! ***\n");

    snprintf(reponse, sizeof(reponse), "res %s", resultat);
    if (envoyer(sock, reponse) <= 0)
    {
        printf("Impossible d'envoyer au client, fin de la partie.\n");
        return 0;
    }

    if (tous_coules(bateaux))
    {
        afficher_jeu(bateaux, tirs);
        envoyer(sock, "1wins");
        printf("Le client a gagné.\n");
        return 0;
    }

    return 1;
}

/* Le serveur tire et envoie "continue " + la case.
 * ligne et col gardent la case visée, pour noter le résultat ensuite.
 * Retourne 1 si la partie continue, 0 si elle est finie. */
int jouer_tir_serveur(int sock, char bateaux[N][N], char tirs[N][N],
                      int *ligne, int *col)
{
    char ma_case[LG_MESSAGE];
    char message[LG_MESSAGE];

    tirer_case(tirs, ma_case, ligne, col);
    printf("Le serveur tire en %s\n", ma_case);
    afficher_jeu(bateaux, tirs);

    snprintf(message, sizeof(message), "continue %.3s", ma_case);
    if (envoyer(sock, message) <= 0)
    {
        printf("Impossible d'envoyer au client, fin de la partie.\n");
        return 0;
    }

    return 1;
}

/* Joue une partie complète avec un client connecté. */
void jouer_partie(int sock)
{
    char bateaux[N][N];          /* bateaux du serveur */
    char tirs[N][N];             /* tirs faits par le serveur */
    char message[LG_MESSAGE];    /* message reçu du client */
    int ligne = 0, col = 0;      /* dernière case visée par le serveur */
    int nb_tirs = 0;             /* nombre de tirs du serveur */

    placer_bateaux(bateaux);
    init_grille(tirs);

    if (envoyer(sock, "start") <= 0)
    {
        perror("envoi start");
        return;
    }
    printf("La partie commence.\n");
    afficher_jeu(bateaux, tirs);

    /* On lit un message, puis on agit selon son contenu */
    while (1)
    {
        int lus = recevoir(sock, message);
        if (lus == 0)
        {
            printf("Le client s'est déconnecté.\n");
            return;
        }
        if (lus < 0)
        {
            perror("recevoir");
            return;
        }

        if (strncmp(message, "res ", 4) == 0)
        {
            /* Résultat du dernier tir du serveur */
            if (nb_tirs == 0 ||
                noter_resultat(tirs, ligne, col, message + 4) < 0)
            {
                printf("Résultat invalide, fin de la partie.\n");
                return;
            }
            afficher_jeu(bateaux, tirs);
        }
        else if (strcmp(message, "2wins") == 0)
        {
            printf("Le serveur a gagné !\n");
            return;
        }
        else
        {
            /* C'est une case : le client tire, puis le serveur tire */
            if (!traiter_tir_client(sock, message, bateaux, tirs))
                return;

            /* Sécurité : évite une boucle infinie dans tirer_case */
            if (nb_tirs == N * N)
            {
                printf("Plus aucune case à jouer, fin de la partie.\n");
                return;
            }

            if (!jouer_tir_serveur(sock, bateaux, tirs, &ligne, &col))
                return;
            nb_tirs++;
        }
    }
}

/* =====================================================================
 * Programme principal
 * ===================================================================== */

int main(void)
{
    /* Évite que le serveur soit tué s'il écrit vers un client déconnecté */
    signal(SIGPIPE, SIG_IGN);

    srand(time(NULL) ^ getpid());

    int sock_ecoute = creer_socket_ecoute();

    /* Un client après l'autre */
    while (1)
    {
        int sock_client = attendre_client(sock_ecoute);
        if (sock_client < 0)
            continue;

        jouer_partie(sock_client);
        close(sock_client);
    }
}
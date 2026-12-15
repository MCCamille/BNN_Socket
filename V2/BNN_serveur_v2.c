/* =====================================================================
 * SERVEUR de la bataille navale (v2, jeu avec 2 joueurs).
 * Il arbitre : il relaie les tirs et les résultats entre deux clients.
 * Une partie = un processus fils.
 * (La liste des messages échangés est en haut du fichier client.)
 * ===================================================================== */

#include <stdio.h>
#include <stdlib.h> /* exit, strtol */
#include <unistd.h> /* close, getpid, fork */
#include <string.h> /* memset, strncpy, strlen, strcmp, strncmp */
#include <ctype.h>  /* toupper */
#include <signal.h> /* signal */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h> /* struct sockaddr_in */
#include <arpa/inet.h>  /* htons, htonl, inet_ntoa, ntohs */

#define PORT 5000     /* port d'écoute du serveur */
#define N 10          /* taille de la grille (pour parse_case) */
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

/* Attend le joueur numéro num (1 ou 2).
 * Retourne la socket de dialogue, ou -1 en cas d'erreur. */
int attendre_joueur(int sock_ecoute, int num)
{
    struct sockaddr_in adresse_client;
    socklen_t longueur = sizeof(adresse_client);

    printf("\nAttente du joueur %d (quitter avec Ctrl-C)\n", num);

    int sock = accept(sock_ecoute, (struct sockaddr *)&adresse_client, &longueur);
    if (sock < 0)
    {
        perror("accept");
        return -1;
    }

    printf("Joueur %d connecté : %s:%d\n", num,
           inet_ntoa(adresse_client.sin_addr),
           ntohs(adresse_client.sin_port));
    return sock;
}

/* =====================================================================
 * Fonctions de jeu
 * ===================================================================== */

/* Validation du format d'une case (le serveur arbitre vérifie ce que les clients lui envoient).*/
int parse_case(const char *s, int *ligne, int *col)
{
    if (s == NULL || strlen(s) < 2)
        return -1;

    char lettre = (char)toupper((unsigned char)s[0]);
    if (lettre < 'A' || lettre > 'J')
        return -1;

    char *fin;
    long num = strtol(s + 1, &fin, 10);
    if (fin == s + 1)
        return -1;
    while (*fin == '\n' || *fin == '\r' || *fin == ' ')
        fin++;
    if (*fin != '\0')
        return -1;
    if (num < 1 || num > N)
        return -1;

    *col = (int)(lettre - 'A');
    *ligne = (int)num - 1;
    return 0;
}

/* Lit un message du joueur num (1 ou 2) et affiche l'erreur.
 * Retourne 1 si le message est reçu, 0 sinon (déconnexion ou erreur). */
int recevoir_tir_client(int sock, int num, char *message, int pid)
{
    int lus = recevoir(sock, message);
    if (lus == 0)
    {
        printf("[partie %d] Le joueur %d s'est déconnecté.\n", pid, num);
        return 0;
    }
    if (lus < 0)
    {
        perror("recevoir");
        return 0;
    }
    return 1;
}

/* Retourne 1 si le message est "1wins" ou "2wins". */
int est_fin_de_partie(const char *message)
{
    return strcmp(message, "1wins") == 0 || strcmp(message, "2wins") == 0;
}


/* Un tour complet : le joueur courant tire, l'autre répond.
 *   1. courant -> serveur : "B7"          (ou "Xwins")
 *   2. serveur -> autre   : "continue B7"
 *   3. autre -> serveur   : "resultat R"  (ou "Xwins")
 *   4. serveur -> courant : "resultat R"  (ou "Xwins")
 * socketJoueur[0] = J1, socketJoueur[1] = J2.
 * Retourne 1 si la partie continue, 0 si elle est finie. */
int jouer_un_tour(const int socketJoueur[2], int courant, int pid)
{
    char message[LG_MESSAGE];  /* message reçu */
    char reponse[LG_MESSAGE];  /* message à relayer */
    int ligne, col;
    int autre = 1 - courant;

    /*Le joueur courant envoie sa case (ou "Xwins") */
    if (!recevoir_tir_client(socketJoueur[courant], courant + 1, message, pid))
        return 0;

    /* Fin de partie : le joueur courant déclare l'autre gagnant */
    if (est_fin_de_partie(message))
    {
        printf("[partie %d] Fin de la partie : %s\n", pid, message);
        envoyer(socketJoueur[autre], message);
        return 0;
    }

    /* Sinon c'est une case : on valide son format */
    if (parse_case(message, &ligne, &col) < 0)
    {
        printf("[partie %d] Message inattendu du joueur %d : \"%s\", fin.\n",
               pid, courant + 1, message);
        return 0;
    }
    printf("[partie %d] Le joueur %d tire en %s\n", pid, courant + 1, message);

    /* On relaie la case sous la forme "continue <case>" */
    snprintf(reponse, sizeof(reponse), "continue %s", message);
    if (envoyer(socketJoueur[autre], reponse) <= 0)
    {
        printf("[partie %d] Impossible d'envoyer au joueur %d, fin.\n", pid, autre + 1);
        return 0;
    }

    /*L'autre joueur répond : "resultat R" ou "Xwins" */
    if (!recevoir_tir_client(socketJoueur[autre], autre + 1, message, pid))
        return 0;

    /* Fin de partie : l'autre déclare le joueur courant gagnant */
    if (est_fin_de_partie(message))
    {
        printf("[partie %d] Fin de la partie : %s\n", pid, message);
        envoyer(socketJoueur[courant], message);
        return 0;
    }

    /* Sinon c'est "resultat R" : on le relaie tel quel au tireur */
    if (strncmp(message, "resultat ", 9) != 0)
    {
        printf("[partie %d] Message inattendu du joueur %d : \"%s\", fin.\n",
               pid, autre + 1, message);
        return 0;
    }
    if (envoyer(socketJoueur[courant], message) <= 0)
    {
        printf("[partie %d] Impossible d'envoyer au joueur %d, fin.\n", pid, courant + 1);
        return 0;
    }

    return 1;
}

/* Déroulement d'une partie entre deux joueurs déjà connectés. */
void jouer_partie(const int socketJoueur[2])
{
    int pid = (int)getpid(); /* identifie la partie dans les logs */
    int courant = 0;         /* J1 commence */

    if (envoyer(socketJoueur[0], "start 1") <= 0 ||
        envoyer(socketJoueur[1], "start 2") <= 0)
    {
        printf("[partie %d] Impossible d'envoyer start, partie annulée.\n", pid);
        return;
    }
    printf("[partie %d] La partie commence.\n", pid);

    while (jouer_un_tour(socketJoueur, courant, pid))
        courant = 1 - courant; /* inversion des rôles */
}

/* Lance la partie dans un processus fils, puis ferme les sockets côté père. */
void demarrer_partie(int sock_ecoute, const int socketJoueur[2])
{
    pid_t pid = fork();
    if (pid < 0)
    {
        perror("fork");
    }
    else if (pid == 0)
    {
        close(sock_ecoute); /* le fils n'accepte personne */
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

/* =====================================================================
 * Programme principal
 * ===================================================================== */

int main(void)
{
    int socketJoueur[2]; /* [0] = J1, [1] = J2 */

    /* Affichage ligne par ligne : évite qu'un fils hérite d'un tampon non
     * vidé et l'affiche une seconde fois. */
    setvbuf(stdout, NULL, _IOLBF, 0);

    /* Évite que le serveur soit tué s'il écrit vers un client déconnecté */
    signal(SIGPIPE, SIG_IGN);

    /* Les fils terminés sont nettoyés par le système : pas de zombies */
    signal(SIGCHLD, SIG_IGN);

    int sock_ecoute = creer_socket_ecoute();

    /* On forme des paires de joueurs, une partie (un fils) par paire */
    while (1)
    {
        int nb_joueurs = 0;
        while (nb_joueurs < 2)
        {
            int sock = attendre_joueur(sock_ecoute, nb_joueurs + 1);
            if (sock < 0)
                continue;
            socketJoueur[nb_joueurs] = sock;
            nb_joueurs++;
        }

        demarrer_partie(sock_ecoute, socketJoueur);
    }
}
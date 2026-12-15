/* =====================================================================
 * SERVEUR de la bataille navale 2 joueurs + spectateurs.
 * Il arbitre : il relaie les tirs et les résultats entre deux clients.
 * Les 2 premiers clients connectés sont les joueurs 1 et 2.
 *
 * v3 : d'autres clients peuvent se connecter pendant la partie
 * pour l'observer. Avant chaque attente d'un joueur, le serveur utilise
 * select() qui surveille à la fois :
 *   - la socket d'écoute          -> nouveau spectateur à accepter ;
 *   - la socket du joueur attendu -> message du joueur.
 *
 * Messages envoyés aux spectateurs :
 *   "spect"            : tu es spectateur
 *   "nb N"             : N coups ont déjà été joués (historique)
 *   "obs J case R"     : le joueur J a tiré sur case, avec le résultat R
 *   "1wins" / "2wins"  : fin de partie
 * (La liste des autres messages est en haut du fichier client.)
 * ===================================================================== */

#include <stdio.h>
#include <stdlib.h> /* exit, strtol */
#include <unistd.h> /* close */
#include <string.h> /* memset, strncpy, strlen, strcmp, strncmp */
#include <ctype.h>  /* toupper */
#include <signal.h> /* signal */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h> /* select, fd_set, FD_ZERO, FD_SET, FD_ISSET */
#include <netinet/in.h> /* struct sockaddr_in */
#include <arpa/inet.h>  /* htons, htonl, inet_ntoa, ntohs */

#define PORT 5000     /* port d'écoute du serveur */
#define N 10          /* taille de la grille (pour parse_case) */
#define LG_MESSAGE 32 /* taille fixe de tous les messages échangés */

#define MAX_SPECT 10          /* nombre maximum de spectateurs */
#define MAX_COUPS (2 * N * N) /* au plus N*N tirs par joueur : taille de
                               * l'historique d'une partie */

/* Tout l'état d'une partie : joueurs, spectateurs, historique des coups. */
typedef struct
{
    int socketEcoute;                       /* socket d'écoute (nouveaux spectateurs) */
    int socketJoueur[2];                    /* [0] = J1, [1] = J2 */
    int spect[MAX_SPECT];                   /* sockets des spectateurs */
    int nbSpect;                            /* nombre de spectateurs connectés */
    char historique[MAX_COUPS][LG_MESSAGE]; /* messages "obs" déjà envoyés */
    int nbCoups;                            /* nombre de coups joués */
} Partie;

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
 * Gestion des spectateurs
 * ===================================================================== */

/* Envoie msg à tous les spectateurs. Si un envoi échoue (spectateur
 * déconnecté), on ferme sa socket et on le retire de la liste : la case
 * libérée est remplacée par le dernier spectateur du tableau. */
void diffuser_spectateurs(Partie *p, const char *msg)
{
    int i = 0;
    while (i < p->nbSpect)
    {
        if (envoyer(p->spect[i], msg) <= 0)
        {
            printf("Spectateur déconnecté, retiré de la liste.\n");
            close(p->spect[i]);
            p->spect[i] = p->spect[p->nbSpect - 1];
            p->nbSpect--;
            /* pas de i++ : la case i contient un autre spectateur */
        }
        else
        {
            i++;
        }
    }
}

/* Accepte un nouveau client pendant la partie : il devient spectateur.
 * On lui envoie "spect", puis "nb N" et les N messages "obs" déjà joués,
 * et on l'ajoute à la liste. S'il y a déjà MAX_SPECT spectateurs, on
 * ferme tout de suite sa connexion (refus). */
void accepter_spectateur(Partie *p)
{
    struct sockaddr_in adresse;
    socklen_t longueur = sizeof(adresse);
    char message[LG_MESSAGE];

    int s = accept(p->socketEcoute, (struct sockaddr *)&adresse, &longueur);
    if (s < 0)
    {
        perror("accept");
        return;
    }

    if (p->nbSpect >= MAX_SPECT)
    {
        printf("Spectateur refusé (maximum de %d atteint).\n", MAX_SPECT);
        close(s);
        return;
    }

    /* Rôle, puis historique : "nb N" suivi de N messages "obs ..." */
    snprintf(message, sizeof(message), "nb %d", p->nbCoups);
    int ok = (envoyer(s, "spect") > 0) && (envoyer(s, message) > 0);
    for (int i = 0; ok && i < p->nbCoups; i++)
        ok = (envoyer(s, p->historique[i]) > 0);

    if (!ok)
    {
        printf("Échec de l'envoi au nouveau spectateur, connexion fermée.\n");
        close(s);
        return;
    }

    p->spect[p->nbSpect] = s;
    p->nbSpect++;
    printf("Spectateur connecté : %s:%d (%d spectateur(s))\n",
           inet_ntoa(adresse.sin_addr), ntohs(adresse.sin_port), p->nbSpect);
}

/* Attend que le joueur ait envoyé un message. Pendant ce temps, tout client
 * qui se connecte est accepté comme spectateur, puis on retourne au select().
 * Retourne 0 quand le joueur a quelque chose à lire, -1 en cas d'erreur. */
int attendre_message_joueur(Partie *p, int socketJoueur)
{
    while (1)
    {
        fd_set lecture;
        FD_ZERO(&lecture);
        FD_SET(p->socketEcoute, &lecture);
        FD_SET(socketJoueur, &lecture);
        int maxfd = (p->socketEcoute > socketJoueur) ? p->socketEcoute : socketJoueur;

        /* Appel bloquant jusqu'à une activité sur l'une des 2 sockets */
        if (select(maxfd + 1, &lecture, NULL, NULL, NULL) < 0)
        {
            perror("select");
            return -1;
        }

        /* Nouvelle connexion : c'est un spectateur */
        if (FD_ISSET(p->socketEcoute, &lecture))
            accepter_spectateur(p);

        /* Le joueur attendu a envoyé un message : on peut faire le recv */
        if (FD_ISSET(socketJoueur, &lecture))
            return 0;
    }
}

/* Enregistre le coup dans l'historique et le diffuse aux spectateurs.
 * Message : "obs J case R". La case fait 3 caractères max ("J10") et le
 * résultat 15 max ("C B7 B9")*/
void enregistrer_coup(Partie *p, int num, const char *case_txt, const char *resultat)
{
    char obs[LG_MESSAGE];

    snprintf(obs, sizeof(obs), "obs %d %s %s", num, case_txt, resultat);
    if (p->nbCoups < MAX_COUPS)
    {
        strncpy(p->historique[p->nbCoups], obs, LG_MESSAGE);
        p->nbCoups++;
    }
    diffuser_spectateurs(p, obs);
}

/* =====================================================================
 * Fonctions de jeu
 * ===================================================================== */

/* Validation du format d'une case (le serveur arbitre vérifie ce que les clients lui envoient). */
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

/* Attend (select) puis lit un message du joueur courant (indice 0 ou 1).
 * Retourne 1 si le message est reçu, 0 sinon (déconnexion ou erreur). */
int recevoir_tir_client(Partie *p, int courant, char *message)
{
    if (attendre_message_joueur(p, p->socketJoueur[courant]) < 0)
        return 0;

    int lus = recevoir(p->socketJoueur[courant], message);
    if (lus == 0)
    {
        printf("Le joueur %d s'est déconnecté, fin de la partie.\n", courant + 1);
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
 *   5. serveur -> spectateurs : "obs J B7 R" (ou "Xwins")
 * Retourne 1 si la partie continue, 0 si elle est finie. */
int jouer_un_tour(Partie *p, int courant)
{
    char message[LG_MESSAGE];   /* message reçu */
    char reponse[LG_MESSAGE];   /* message à relayer */
    char case_tiree[LG_MESSAGE]; /* case du tir en cours, pour les spectateurs */
    int ligne, col;
    int autre = 1 - courant;

    /* Le joueur courant envoie sa case (ou "Xwins") */
    if (!recevoir_tir_client(p, courant, message))
        return 0;

    /* Fin de partie : le joueur courant déclare l'autre gagnant.
     * On relaie à l'autre joueur et aux spectateurs. */
    if (est_fin_de_partie(message))
    {
        printf("Fin de la partie : %s\n", message);
        envoyer(p->socketJoueur[autre], message);
        diffuser_spectateurs(p, message);
        return 0;
    }

    /* Sinon c'est une case : on valide son format */
    if (parse_case(message, &ligne, &col) < 0)
    {
        printf("Message inattendu du joueur %d : \"%s\", fin.\n", courant + 1, message);
        return 0;
    }
    printf("Le joueur %d tire en %s\n", courant + 1, message);

    /* On garde la case pour l'envoyer ensuite aux spectateurs avec son résultat */
    strncpy(case_tiree, message, LG_MESSAGE);

    /* On relaie la case sous la forme "continue <case>" */
    snprintf(reponse, sizeof(reponse), "continue %s", message);
    if (envoyer(p->socketJoueur[autre], reponse) <= 0)
    {
        printf("Impossible d'envoyer au joueur %d, fin.\n", autre + 1);
        return 0;
    }

    /* L'autre joueur répond : "resultat R" ou "Xwins" */
    if (!recevoir_tir_client(p, autre, message))
        return 0;

    /* Fin de partie : l'autre déclare le joueur courant gagnant.
     * On relaie au joueur courant et aux spectateurs. */
    if (est_fin_de_partie(message))
    {
        printf("Fin de la partie : %s\n", message);
        envoyer(p->socketJoueur[courant], message);
        diffuser_spectateurs(p, message);
        return 0;
    }

    /* Sinon c'est "resultat R" : on le relaie tel quel au tireur */
    if (strncmp(message, "resultat ", 9) != 0)
    {
        printf("Message inattendu du joueur %d : \"%s\", fin.\n", autre + 1, message);
        return 0;
    }
    if (envoyer(p->socketJoueur[courant], message) <= 0)
    {
        printf("Impossible d'envoyer au joueur %d, fin.\n", courant + 1);
        return 0;
    }

    /* Historique + diffusion aux spectateurs (message + 9 = le résultat R) */
    enregistrer_coup(p, courant + 1, case_tiree, message + 9);

    return 1;
}

/* Déroulement d'une partie entre deux joueurs déjà connectés. */
void jouer_partie(Partie *p)
{
    int courant = 0; /* J1 commence */

    if (envoyer(p->socketJoueur[0], "start 1") <= 0 ||
        envoyer(p->socketJoueur[1], "start 2") <= 0)
    {
        printf("Impossible d'envoyer start, partie annulée.\n");
        return;
    }
    printf("La partie commence.\n");

    p->nbCoups = 0; /* nouvelle partie : historique vide */

    while (jouer_un_tour(p, courant))
        courant = 1 - courant; /* inversion des rôles */
}

/* Fin de partie : on ferme les joueurs et les spectateurs. */
void terminer_partie(Partie *p)
{
    close(p->socketJoueur[0]);
    close(p->socketJoueur[1]);

    for (int i = 0; i < p->nbSpect; i++)
        close(p->spect[i]);
    p->nbSpect = 0;
}

/* =====================================================================
 * Programme principal
 * ===================================================================== */

int main(void)
{
    Partie partie;

    /* Évite que le serveur soit tué s'il écrit vers un client déconnecté */
    signal(SIGPIPE, SIG_IGN);

    partie.socketEcoute = creer_socket_ecoute();
    partie.nbSpect = 0;
    partie.nbCoups = 0;

    /* Une partie à la fois : 2 joueurs, puis la partie, puis on recommence */
    while (1)
    {
        int nb_joueurs = 0;
        while (nb_joueurs < 2)
        {
            int sock = attendre_joueur(partie.socketEcoute, nb_joueurs + 1);
            if (sock < 0)
                continue;
            partie.socketJoueur[nb_joueurs] = sock;
            nb_joueurs++;
        }

        jouer_partie(&partie);
        terminer_partie(&partie);
    }
}
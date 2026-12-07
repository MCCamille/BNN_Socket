#include <stdio.h>
#include <stdlib.h> /* pour exit */
#include <string.h> /* pour memset */

// Décommenter la ligne ci-dessous afin de définir Windows et créer un exécutable Windows
// Attention lors de la compilation sous Windows à lier l'exécutable à la librairie Winsocks2
// Compilation : gcc .\serveur_base_tcp_multiOS.c -o .\serveur_base_Win -lws2_32
#define Windows 

#ifdef Windows /* si vous êtes sous Windows */

#include <winsock2.h>

#elif defined(linux) /* si vous êtes sous Linux */

#include <sys/types.h>
#include <unistd.h> /* pour read, write, close, sleep */
#include <sys/socket.h>
#include <netinet/in.h> /* pour struct sockaddr_in */
#include <arpa/inet.h>	/* pour htons et inet_aton */

#else /* sinon vous êtes sur une plateforme non supportée */

// #error not defined for this platform

#endif

#define PORT 5000
#define LG_MESSAGE 256

static void init(void)
{
#ifdef Windows
	WSADATA wsa;
	int err = WSAStartup(MAKEWORD(2, 2), &wsa);
	if (err < 0)
	{
		puts("WSAStartup failed !");
		exit(EXIT_FAILURE);
	}
	printf("Librairie Winsock2 initialisée.\n");
#endif
}

static void end(void)
{
#ifdef Windows
	WSACleanup();
	printf("Librairie Winsock2 libérée.\n");
#endif
}

static void closeMP(int socket)
{
#ifdef Windows
	closesocket(socket);
#else
	close(socket);
#endif
}

int main(int argc, char *argv[])
{
	int socketEcoute;

	struct sockaddr_in pointDeRencontreLocal;
	int longueurAdresse;

	int socketDialogue;
	struct sockaddr_in pointDeRencontreDistant;
	
	char messageRecu[LG_MESSAGE]; /* le message de la couche Application ! */
	int ecrits, lus;			  /* nb d’octets ecrits et lus */
	int retour;

	init();

	// Crée un socket de communication
	socketEcoute = socket(AF_INET, SOCK_STREAM, 0);
	// Teste la valeur renvoyée par l’appel système socket()
	if (socketEcoute < 0)
	{
		perror("socket"); // Affiche le message d’erreur
		exit(-1);		  // On sort en indiquant un code erreur
	}
	printf("Socket créé avec succès ! (%d)\n", socketEcoute); // On prépare l’adresse d’attachement locale
	// setsockopt()

	// Remplissage de sockaddrDistant (structure sockaddr_in identifiant le point d'écoute local)
	longueurAdresse = sizeof(pointDeRencontreLocal);
	// memset sert à faire une copie d'un octet n fois à partir d'une adresse mémoire donnée
	// ici l'octet 0 est recopié longueurAdresse fois à partir de l'adresse &pointDeRencontreLocal
	memset(&pointDeRencontreLocal, 0x00, longueurAdresse);
	pointDeRencontreLocal.sin_family = PF_INET;
	pointDeRencontreLocal.sin_addr.s_addr = htonl(INADDR_ANY); // attaché à toutes les interfaces locales disponibles
	pointDeRencontreLocal.sin_port = htons(PORT);			   // = 5000 ou plus

	// On demande l’attachement local de la socket
	if ((bind(socketEcoute, (struct sockaddr *)&pointDeRencontreLocal, longueurAdresse)) < 0)
	{
		perror("bind");
		exit(-2);
	}
	printf("Socket attachée avec succès !\n");

	// On fixe la taille de la file d’attente à 5 (pour les demandes de connexion non encore traitées)
	if (listen(socketEcoute, 5) < 0)
	{
		perror("listen");
		exit(-3);
	}
	printf("Socket placée en écoute passive ...\n");

	// boucle d’attente de connexion : en théorie, un serveur attend indéfiniment !
	while (1)
	{
		memset(messageRecu, 0x00, LG_MESSAGE * sizeof(char));
		printf("Attente d’une demande de connexion (quitter avec Ctrl-C)\n\n");

		// c’est un appel bloquant
		socketDialogue = accept(socketEcoute, (struct sockaddr *)&pointDeRencontreDistant, &longueurAdresse);
		if (socketDialogue < 0)
		{
			perror("accept");
			closeMP(socketDialogue);
			closeMP(socketEcoute);
			exit(-4);
		}

		// On réception les données du client (cf. protocole)
		lus = recv(socketDialogue, messageRecu, LG_MESSAGE * sizeof(char),0); // ici appel bloquant
		switch (lus)
		{
		case -1: /* une erreur ! */
			perror("read");
			closeMP(socketDialogue);
			exit(-5);
		case 0: /* la socket est fermée */
			fprintf(stderr, "La socket a été fermée par le client !\n\n");
			closeMP(socketDialogue);
			return 0;
		default: /* réception de n octets */
			printf("Message reçu : %s (%d octets)\n\n", messageRecu, lus);
		}
	}
	// On ferme la ressource avant de quitter
	closeMP(socketEcoute);

	end();

	return 0;
}

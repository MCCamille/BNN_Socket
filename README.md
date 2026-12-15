Axel GUILBERT
Aya EL AROUI
Lea MARTEL
Camille MOURONVAL

# BNN_Socket
SAE de jeu de bataille navale avec socket


Commande pour compiler le code à la main: 
gcc -Wall -Wextra BNN_serveur_v1.c grille.c -o serveur
gcc -Wall -Wextra BNN_client_v1.c grille.c -o client

Commande pour executer le code : 
./serveurV1
./clientV1

Avec Makefile : 

make
./serveur 
./client 127.0.0.0 5000

Connecter plusieurs ordinateurs en local : 

Sous Windows (avec WSL) : baisser le pare-feu de l'ordinateur qui fait serveur (ou ouvrir le port), puis les autres clients se connectent à l'adresse IP de l'ordinateur serveur.

Organigrammes réalisés avec draw.io


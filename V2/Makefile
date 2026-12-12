# Makefile pour la SAÉ BNN, version 2 (corrigée)
# Usage :
#   make            -> compile le client et le serveur
#   make client     -> compile uniquement le client
#   make serveur    -> compile uniquement le serveur
#   make clean      -> efface les binaires et les .o
#   make run        -> lance le serveur sur le port 5000

CC      = gcc
CFLAGS  = -Wall -Wextra -std=gnu11 -O2
# Faux positifs connus de -Wformat-truncation / -Wformat-overflow sur
# case_vers_texte() : ligne et col sont toujours dans [0, N-1] (garanti par
# parse_case), donc la chaîne fait au plus 3 octets ("J10\0").
SUPPRESS = -Wno-format-truncation -Wno-format-overflow

# Le client a besoin de grille.c ; le serveur non (il n'utilise pas la
# grille, juste parse_case recodée localement).
CLIENT_SRC = BNN_client_v2.c grille.c
SERVEUR_SRC = BNN_serveur_v2.c

all: client serveur

client: BNN_client_v2
serveur: BNN_serveur_v2

BNN_client_v2: $(CLIENT_SRC) grille.h
	$(CC) $(CFLAGS) $(SUPPRESS) -o $@ $(CLIENT_SRC)

BNN_serveur_v2: $(SERVEUR_SRC)
	$(CC) $(CFLAGS) -o $@ $(SERVEUR_SRC)

run: serveur
	./BNN_serveur_v2

clean:
	rm -f BNN_client_v2 BNN_serveur_v2 *.o

.PHONY: all client serveur run clean

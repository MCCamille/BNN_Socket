# Makefile pour BNN_Socket V1
# Usage :
#   make            -> compile le client et le serveur
#   make client     -> compile uniquement le client  (./client)
#   make serveur    -> compile uniquement le serveur (./serveur)
#   make clean      -> efface les binaires et les .o
#   make run        -> lance le serveur

CC      = gcc
CFLAGS  = -Wall -Wextra -std=gnu11 -O2
# Faux positifs connus de -Wformat-truncation / -Wformat-overflow sur
# case_vers_texte() : ligne et col sont toujours dans [0, N-1] (garanti par
# parse_case), donc la chaîne fait au plus 3 octets ("J10\0").
SUPPRESS = -Wno-format-truncation -Wno-format-overflow


CLIENT_SRC  = BNN_client_v1.c grille.c
SERVEUR_SRC = BNN_serveur_v1.c grille.c

all: client serveur

client: $(CLIENT_SRC) grille.h
	$(CC) $(CFLAGS) $(SUPPRESS) -o $@ $(CLIENT_SRC)

serveur: $(SERVEUR_SRC) grille.h
	$(CC) $(CFLAGS) $(SUPPRESS) -o $@ $(SERVEUR_SRC)

run: serveur
	./serveur

clean:
	rm -f client serveur *.o

.PHONY: all run clean


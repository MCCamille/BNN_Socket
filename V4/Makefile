# Usage :
#   make            -> compile le client et le serveur
#   make client     -> compile uniquement le client
#   make serveur    -> compile uniquement le serveur
#   make clean      -> efface les binaires et les .o
#   make run        -> lance le serveur sur le port 5000

CC      = gcc
CFLAGS  = -Wall -Wextra -std=gnu11 -O2
SUPPRESS = -Wno-format-truncation -Wno-format-overflow

CLIENT_SRC  = BNN_client_v4.c grille.c
SERVEUR_SRC = BNN_serveur_v4.c

all: client serveur

client: BNN_client_v4
serveur: BNN_serveur_v4

BNN_client_v4: $(CLIENT_SRC) grille.h
	$(CC) $(CFLAGS) $(SUPPRESS) -o $@ $(CLIENT_SRC)

BNN_serveur_v4: $(SERVEUR_SRC)
	$(CC) $(CFLAGS) -o $@ $(SERVEUR_SRC)

run: serveur
	./BNN_serveur_v4

clean:
	rm -f BNN_client_v4 BNN_serveur_v4 *.o

.PHONY: all client serveur run clean
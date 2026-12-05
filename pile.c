#include "pile.h"
#include "demande.h"
#include<stdlib.h>
#include<stdio.h>
NoeudPile *sommetPile = NULL;

void empiler_ou_maj_pile(Demande *d, const char *action) {
    for (NoeudPile *p = sommetPile; p; p = p->suivant) {
        if (p->d == d) {
            snprintf(p->action, sizeof p->action, "%s", action);
            return;
        }
    }
    NoeudPile *n = calloc(1, sizeof(NoeudPile));
    n->d = d;
    snprintf(n->action, sizeof n->action, "%s", action);
    n->suivant = sommetPile;
    sommetPile = n;
}

void retirer_de_la_pile(Demande *d) {
    NoeudPile *prev = NULL, *curr = sommetPile;
    while (curr) {
        if (curr->d == d) {
            if (prev) prev->suivant = curr->suivant;
            else sommetPile = curr->suivant;
            free(curr);
            return;
        }
        prev = curr;
        curr = curr->suivant;
    }
}
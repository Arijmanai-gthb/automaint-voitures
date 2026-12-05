#include "demande.h"

typedef struct NoeudPile {
    Demande *d;
    char action[140];
    struct NoeudPile *suivant;
} NoeudPile;
extern NoeudPile *sommetPile;

void empiler_ou_maj_pile(Demande *d, const char *action);

void retirer_de_la_pile(Demande *d);
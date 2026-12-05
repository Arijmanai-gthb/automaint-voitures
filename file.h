#include "demande.h"

typedef struct NoeudFile {
    Demande *d;
    struct NoeudFile *suivant;
} NoeudFile;

extern NoeudFile *teteFile;

void enfilerPriorite(Demande *d);

Demande *defiler(void) ;
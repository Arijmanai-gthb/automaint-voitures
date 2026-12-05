#include "journal.h"
#include <stdlib.h>

typedef struct NoeudJournal {
    char texte[420];
    struct NoeudJournal *suivant;
} NoeudJournal;
NoeudJournal *journal = NULL;
int nb_voitures_sorties = 0;

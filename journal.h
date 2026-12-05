typedef struct NoeudJournal {
    char texte[420];
    struct NoeudJournal *suivant;
} NoeudJournal;
extern NoeudJournal *journal;
extern int nb_voitures_sorties;

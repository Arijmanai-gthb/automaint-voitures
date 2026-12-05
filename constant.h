enum { ETAT_PRET_VERT = 0, ETAT_REVISION = 1, ETAT_PANNE = 2 };
extern const char *NOM_ETAT[];
extern const char *ICONE_ETAT[];
extern const char *CSS_CARTE[];
extern const char *NOM_PRIO[];
extern const char *CSS_TICKET[];

/* ---------- Modèles de voitures courants ---------- */
extern const char *MODELES_COURANTS[];
#define NB_MODELES 10

extern const char *MECANICIENS_DISPO[];
#define NB_MECANICIENS 5

typedef struct {
    const char *libelle;
    int etat_cible;       // ETAT_REVISION (Orange) ou ETAT_PANNE (Rouge)
    int priorite_defaut;  // 1 = Critique, 2 = Haute, 3 = Normale
    int duree_sec;        // Durée du minuteur en secondes
    double prix_estime;
} ProblemeCatalogue;

extern const ProblemeCatalogue CATALOGUE_PROBLEMES[];

#define NB_PROBLEMES 10
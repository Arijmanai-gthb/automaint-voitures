typedef struct NoeudABR {
    int id, index;
    struct NoeudABR *gauche, *droite;
} NoeudABR;
extern NoeudABR *racineABR;

NoeudABR *insererABR(NoeudABR *r, int id, int index);

NoeudABR *rechercherABR(NoeudABR *r, int id, int *etapes);

NoeudABR *minABR(NoeudABR *r);

NoeudABR *supprimerABR(NoeudABR *r, int id) ;

void reconstruireABR(void);

void libererABR(NoeudABR *r) ;

int idx_machine(int id) ;

void retirer_machine_du_parc(int id);
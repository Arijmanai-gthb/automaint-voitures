typedef struct Demande {
    int id_demande, id_machine, priorite, prob_index;
    char modele_snapshot[50];
    char description[120];
    int duree_totale_sec;
    int temps_restant_sec;
    double prix_estime;
    int en_cours;       // 1 = en traitement avec minuteur actif (annulable)
    int prete_retrait;  // 1 = minuteur terminé -> voiture VERTE en attente de paiement/retrait
    int payee_retiree;  // 1 = frais acceptés & voiture sortie du parc (non annulable)
    char mecanicien[60];
    struct Demande *suivant;
} Demande;

extern Demande *listeDemandes;
extern int compteur_demandes;

Demande *demande_courante_machine(int id_mach);
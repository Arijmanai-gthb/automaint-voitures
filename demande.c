#include<stdlib.h>
#include"demande.h"

Demande *listeDemandes = NULL;
int compteur_demandes = 1;

Demande *demande_courante_machine(int id_mach) {
    Demande *derniere = NULL;
    for (Demande *d = listeDemandes; d; d = d->suivant) {
        if (d->id_machine == id_mach) {
            if (!d->payee_retiree) return d;
            if (!derniere) derniere = d;
        }
    }
    return derniere;
}

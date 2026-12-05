#include"NoeudABR.h"
#include<stdlib.h>
#include<stdio.h>
#include"machine.h"

NoeudABR *racineABR = NULL;

NoeudABR *insererABR(NoeudABR *r, int id, int index) {
    if (!r) {
        NoeudABR *n = calloc(1, sizeof(NoeudABR));
        n->id = id; n->index = index;
        return n;
    }
    if (id < r->id) r->gauche = insererABR(r->gauche, id, index);
    else if (id > r->id) r->droite = insererABR(r->droite, id, index);
    return r;
}

NoeudABR *rechercherABR(NoeudABR *r, int id, int *etapes) {
    int n = 0;
    while (r) {
        n++;
        if (id == r->id) break;
        r = (id < r->id) ? r->gauche : r->droite;
    }
    if (etapes) *etapes = n;
    return r;
}

NoeudABR *minABR(NoeudABR *r) {
    while (r && r->gauche) r = r->gauche;
    return r;
}

NoeudABR *supprimerABR(NoeudABR *r, int id) {
    if (!r) return NULL;
    if (id < r->id) r->gauche = supprimerABR(r->gauche, id);
    else if (id > r->id) r->droite = supprimerABR(r->droite, id);
    else {
        if (!r->gauche) {
            NoeudABR *d = r->droite;
            free(r);
            return d;
        }
        if (!r->droite) {
            NoeudABR *g = r->gauche;
            free(r);
            return g;
        }
        NoeudABR *succ = minABR(r->droite);
        r->id = succ->id;
        r->index = succ->index;
        r->droite = supprimerABR(r->droite, succ->id);
    }
    return r;
}

void reconstruireABR(void) {
    while (racineABR) racineABR = supprimerABR(racineABR, racineABR->id);
    for (int i = 0; i < nb_machines; i++) {
        racineABR = insererABR(racineABR, parc[i].id, i);
    }
}

void libererABR(NoeudABR *r) {
    if (!r) return;
    libererABR(r->gauche); libererABR(r->droite); free(r);
}

int idx_machine(int id) {
    NoeudABR *n = rechercherABR(racineABR, id, NULL);
    return n ? n->index : -1;
}

void retirer_machine_du_parc(int id) {
    int idx = idx_machine(id);
    if (idx < 0 || idx >= nb_machines) return;
    for (int i = idx; i < nb_machines - 1; i++) {
        parc[i] = parc[i + 1];
    }
    nb_machines--;
    reconstruireABR();
}
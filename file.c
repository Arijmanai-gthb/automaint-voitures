#include "file.h"
#include "demande.h"
#include<stdlib.h>
#include<stdio.h>

NoeudFile *teteFile = NULL;

void enfilerPriorite(Demande *d) {
    NoeudFile *nouv = calloc(1, sizeof(NoeudFile));
    nouv->d = d;
    if (!teteFile || d->priorite < teteFile->d->priorite) {
        nouv->suivant = teteFile;
        teteFile = nouv;
        return;
    }
    NoeudFile *c = teteFile;
    while (c->suivant && c->suivant->d->priorite <= d->priorite) c = c->suivant;
    nouv->suivant = c->suivant;
    c->suivant = nouv;
}

Demande *defiler(void) {
    if (!teteFile) return NULL;
    NoeudFile *t = teteFile;
    Demande *d = t->d;
    teteFile = t->suivant;
    free(t);
    return d;
}
#include "constant.h"
#include <stdlib.h>

const char *NOM_ETAT[]   = { "Prête (Vert - À payer)", "En révision", "En panne" };
const char *ICONE_ETAT[]  = { "🟢", "🟠", "🔴" };
const char *CSS_CARTE[]   = { "carte-verte", "carte-orange", "carte-rouge" };
const char *NOM_PRIO[]    = { "", "P1 🔴 Critique", "P2 🟠 Haute", "P3 🟡 Normale" };
const char *CSS_TICKET[]  = { "", "ticket-p1", "ticket-p2", "ticket-p3" };

const char *MODELES_COURANTS[] = {
    "Peugeot 208",
    "Renault Clio",
    "Volkswagen Golf",
    "Toyota Corolla",
    "Hyundai i20",
    "Kia Rio",
    "Citroën C3",
    "Dacia Logan",
    "Opel Corsa",
    "Camion Isuzu"
};

const char *MECANICIENS_DISPO[] = {
    "Karim Mansouri",
    "Sami Ben Ali",
    "Youssef Trabelsi",
    "Nadia Gharbi",
    "Mehdi Bouazizi"
};

const ProblemeCatalogue CATALOGUE_PROBLEMES[] = {
    /* ORANGE : Révision / Entretien */
    { "Vidange huile moteur & filtre",          ETAT_REVISION, 2, 15,  95.0 },
    { "Plaquettes de frein usées",              ETAT_REVISION, 2, 20, 160.0 },
    { "Pneu crevé / Remplacement pneu",         ETAT_REVISION, 2, 12, 110.0 },
    { "Batterie faible / Recharge",             ETAT_REVISION, 2, 10,  80.0 },
    { "Filtre à air & climatisation",           ETAT_REVISION, 3, 12,  75.0 },

    /* ROUGE : Panne / Intervention urgente */
    { "Panne moteur / Surchauffe",              ETAT_PANNE,    1, 30, 420.0 },
    { "Système de freinage défaillant",         ETAT_PANNE,    1, 25, 340.0 },
    { "Alternateur ou démarreur en panne",       ETAT_PANNE,    1, 22, 280.0 },
    { "Fuite liquide de refroidissement",       ETAT_PANNE,    1, 20, 210.0 },
    { "Problème boîte de vitesses / embrayage", ETAT_PANNE,    1, 35, 550.0 }
};

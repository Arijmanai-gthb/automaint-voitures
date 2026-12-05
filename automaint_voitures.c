#include <gtk/gtk.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdarg.h>
#include "NoeudABR.h"
#include "machine.h"
#include "demande.h"
#include "file.h"
#include "pile.h"
#include "journal.h"
#include "constant.h"

/* ---------- Widgets globaux ---------- */
static GtkWidget *fenetre, *label_action, *label_conseil;
static GtkWidget *entry_mach_id, *combo_mach_modele, *combo_mach_probleme, *flowbox_garage;
static GtkWidget *entry_dem_mach_id, *combo_dem_probleme, *box_demandes;
static GtkWidget *box_file, *combo_meca_dispo, *entry_action, *box_pile;
static GtkWidget *box_attente_actif;
static GtkWidget *label_stats, *barre_dispo, *label_humeur, *box_journal;

static int machine_flash_id = 0;
static guint timer_flash = 0, timer_banner = 0, timer_tick = 0;

static void actualiser_affichages(void);

/* =========================================================================
   OUTILS : notifications, surbrillance, journal
   ========================================================================= */
static const char *CONSEILS[] = {
    "Seuls les problèmes Orange (révision) ou Rouge (panne) sont proposés à l'entrée.",
    "La couleur Verte apparaît uniquement quand la voiture est prête et attend le paiement.",
    "Une fois payée et récupérée, la voiture quitte le parc et ne peut plus être annulée.",
    "Vous pouvez annuler une réparation uniquement tant qu'elle est en cours de traitement.",
    "Chaque mécanicien ne peut gérer qu'une seule voiture à la fois."
};
#define NB_CONSEILS ((int)(sizeof CONSEILS / sizeof CONSEILS[0]))

static gboolean fin_flash_machine(gpointer d) {
    (void)d;
    machine_flash_id = 0;
    timer_flash = 0;
    actualiser_affichages();
    return G_SOURCE_REMOVE;
}

static void signaler_machine(int id) {
    machine_flash_id = id;
    if (timer_flash) g_source_remove(timer_flash);
    timer_flash = g_timeout_add(3500, fin_flash_machine, NULL);
}

static gboolean fin_flash_banner(gpointer d) {
    (void)d;
    gtk_widget_set_name(label_action, "action-banner");
    timer_banner = 0;
    return G_SOURCE_REMOVE;
}

static void noter(const char *fmt, ...) {
    char msg[320];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

    NoeudJournal *n = calloc(1, sizeof(NoeudJournal));
    time_t t = time(NULL);
    char hh[16];
    strftime(hh, sizeof hh, "%H:%M:%S", localtime(&t));
    snprintf(n->texte, sizeof n->texte, "[%s] %s", hh, msg);
    n->suivant = journal;
    journal = n;

    char *b = g_strdup_printf("✨ Dernière modification : %s", msg);
    gtk_label_set_text(GTK_LABEL(label_action), b);
    g_free(b);
    gtk_widget_set_name(label_action, "action-flash");
    if (timer_banner) g_source_remove(timer_banner);
    timer_banner = g_timeout_add(1500, fin_flash_banner, NULL);

    char *c = g_strdup_printf("💡 Conseil du mécano : %s", CONSEILS[rand() % NB_CONSEILS]);
    gtk_label_set_text(GTK_LABEL(label_conseil), c);
    g_free(c);
}

static void afficher_dialogue(GtkMessageType type, const char *msg) {
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(fenetre), GTK_DIALOG_DESTROY_WITH_PARENT,
                                          type, GTK_BUTTONS_OK, "%s", msg);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}

/* Vérifie si un mécanicien a déjà une voiture en traitement ou prête non payée */
static int mecanicien_occupe(const char *nom_meca, char *info_occupe, size_t len) {
    for (Demande *d = listeDemandes; d; d = d->suivant) {
        if (!d->payee_retiree && (d->en_cours || d->prete_retrait) &&
            g_ascii_strcasecmp(d->mecanicien, nom_meca) == 0) {
            if (info_occupe && len > 0) {
                snprintf(info_occupe, len, "#%d %s (%s)",
                         d->id_machine, d->modele_snapshot,
                         d->prete_retrait ? "Prête — attente paiement" : "En traitement");
            }
            return 1;
        }
    }
    return 0;
}

/* =========================================================================
   LOGIQUE MÉTIER
   ========================================================================= */
static void recalculer_etat_machine(int idx) {

    if (idx < 0 || idx >= nb_machines) return;
    int id_m = parc[idx].id;
    int etat = ETAT_PRET_VERT; /* fallback si aucune demande active */
    int has_active = 0;

    for (Demande *d = listeDemandes; d; d = d->suivant) {
        if (d->id_machine != id_m || d->payee_retiree) continue;
        has_active = 1;
        if (d->prete_retrait) {
            /* Vert uniquement quand prête pour retrait / paiement et pas encore de nouvelle panne */
            if (etat != ETAT_PANNE && etat != ETAT_REVISION) {
                etat = ETAT_PRET_VERT;
            }
        } else if (d->priorite == 1) {
            etat = ETAT_PANNE;
            break;
        } else {
            if (etat != ETAT_PANNE) etat = ETAT_REVISION;
        }
    }

    if (has_active) {
        parc[idx].etat = etat;
    }
}

static Demande *creer_demande_probleme(int id_mach, int prob_idx) {
    int idx = idx_machine(id_mach);
    if (idx < 0 || prob_idx < 0 || prob_idx >= NB_PROBLEMES) return NULL;

    const ProblemeCatalogue *prob = &CATALOGUE_PROBLEMES[prob_idx];
    int prio = prob->priorite_defaut;

    Demande *d = calloc(1, sizeof(Demande));
    d->id_demande = compteur_demandes++;
    d->id_machine = id_mach;
    d->priorite = prio;
    d->prob_index = prob_idx;
    snprintf(d->modele_snapshot, sizeof d->modele_snapshot, "%s", parc[idx].modele);
    snprintf(d->description, sizeof d->description, "%s", prob->libelle);
    d->duree_totale_sec = prob->duree_sec;
    d->temps_restant_sec = prob->duree_sec;
    d->prix_estime = prob->prix_estime;
    d->suivant = listeDemandes;
    listeDemandes = d;

    enfilerPriorite(d);
    parc[idx].nb_pannes++;

    int avant = parc[idx].etat;
    recalculer_etat_machine(idx);
    signaler_machine(id_mach);

    noter("📩 Demande #%d (%s) pour #%d (%s) : %s | Est. %ds, %.2f DT | %s %s → %s %s",
          d->id_demande, NOM_PRIO[prio], id_mach, parc[idx].modele, prob->libelle,
          prob->duree_sec, prob->prix_estime,
          ICONE_ETAT[avant], NOM_ETAT[avant], ICONE_ETAT[parc[idx].etat], NOM_ETAT[parc[idx].etat]);
    return d;
}

static int ajouter_machine(int id, const char *modele, int prob_idx) {
    if (nb_machines >= MAX_MACHINES) return -1;
    if (idx_machine(id) >= 0) return -2;
    if (prob_idx < 0 || prob_idx >= NB_PROBLEMES) prob_idx = 0;

    const ProblemeCatalogue *prob = &CATALOGUE_PROBLEMES[prob_idx];
    Machine *m = &parc[nb_machines];
    m->id = id;
    snprintf(m->modele, sizeof m->modele, "%s", modele);
    m->etat = prob->etat_cible; /* Uniquement Orange ou Rouge */
    m->nb_pannes = 0;

    racineABR = insererABR(racineABR, id, nb_machines);
    nb_machines++;

    creer_demande_probleme(id, prob_idx);
    return 0;
}

/* =========================================================================
   MODULE COMPLÉMENTAIRE B : IMAGE SVG DE LA VOITURE SELON L'ÉTAT
   ========================================================================= */
static GdkPixbuf *creer_image_voiture(int etat, int largeur) {
    const char *carrosserie = "#66BB6A", *toit = "#A5D6A7";
    const char *extra =
        "<path d='M104 12 L110 18 L122 4' fill='none' stroke='#2E7D32' stroke-width='4' stroke-linecap='round'/>";
    if (etat == ETAT_PANNE) {
        carrosserie = "#EF5350"; toit = "#FFCDD2";
        extra = "<circle cx='20' cy='18' r='5' fill='#90A4AE' opacity='0.7'/>"
                "<circle cx='11' cy='9' r='7' fill='#B0BEC5' opacity='0.6'/>"
                "<path d='M108 4 L120 4 L114 18 Z' fill='#FFEB3B' stroke='#37474F' stroke-width='2'/>";
    } else if (etat == ETAT_REVISION) {
        carrosserie = "#FFA726"; toit = "#FFE0B2";
        extra = "<circle cx='112' cy='13' r='8' fill='#FFE082' stroke='#37474F' stroke-width='2' stroke-dasharray='3 2'/>";
    }

    char svg[3072];
    snprintf(svg, sizeof svg,
        "<svg width='130' height='65' viewBox='0 0 130 65' xmlns='http://www.w3.org/2000/svg'>"
        "<ellipse cx='65' cy='57' rx='52' ry='5' fill='#CFD8DC'/>"
        "<path d='M32 28 L46 12 L84 12 L98 28 Z' fill='%s' stroke='#37474F' stroke-width='2.5' stroke-linejoin='round'/>"
        "<path d='M48 15 L62 15 L62 26 L38 26 Z' fill='#E1F5FE'/>"
        "<path d='M67 15 L82 15 L92 26 L67 26 Z' fill='#E1F5FE'/>"
        "<rect x='14' y='26' width='102' height='20' rx='8' fill='%s' stroke='#37474F' stroke-width='2.5'/>"
        "<circle cx='112' cy='34' r='3.5' fill='#FFF59D'/>"
        "<circle cx='18' cy='34' r='3' fill='#FF8A80'/>"
        "<circle cx='38' cy='47' r='10' fill='#263238'/><circle cx='38' cy='47' r='4.5' fill='#ECEFF1'/>"
        "<circle cx='92' cy='47' r='10' fill='#263238'/><circle cx='92' cy='47' r='4.5' fill='#ECEFF1'/>"
        "%s</svg>", toit, carrosserie, extra);

    GInputStream *s = g_memory_input_stream_new_from_data(svg, strlen(svg), NULL);
    GdkPixbuf *pix = gdk_pixbuf_new_from_stream_at_scale(s, largeur, largeur / 2, TRUE, NULL, NULL);
    g_object_unref(s);
    return pix;
}

static GtkWidget *image_voiture(int etat, int largeur) {
    GdkPixbuf *p = creer_image_voiture(etat, largeur);
    GtkWidget *img = gtk_image_new_from_pixbuf(p);
    if (p) g_object_unref(p);
    return img;
}

/* =========================================================================
   OUTILS D'INTERFACE
   ========================================================================= */
static void vider(GtkWidget *c) {
    GList *l = gtk_container_get_children(GTK_CONTAINER(c));
    for (GList *i = l; i; i = i->next) gtk_widget_destroy(GTK_WIDGET(i->data));
    g_list_free(l);
}

static GtkWidget *label_gras(const char *t) {
    GtkWidget *l = gtk_label_new(NULL);
    char *esc = g_markup_escape_text(t, -1);
    char *m = g_strdup_printf("<b>%s</b>", esc);
    gtk_label_set_markup(GTK_LABEL(l), m);
    g_free(esc);
    g_free(m);
    gtk_label_set_xalign(GTK_LABEL(l), 0.0);
    return l;
}

static GtkWidget *label_markup(const char *markup) {
    GtkWidget *l = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(l), markup);
    gtk_label_set_xalign(GTK_LABEL(l), 0.0);
    return l;
}

static GtkWidget *titre_section(const char *titre, const char *structure) {
    GtkWidget *b = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_name(b, "section-titre");
    char *esc_t = g_markup_escape_text(titre, -1);
    char *esc_s = g_markup_escape_text(structure, -1);
    char *m1 = g_strdup_printf("<span size='large'><b>%s</b></span>", esc_t);
    char *m2 = g_strdup_printf("<i>%s</i>", esc_s);
    gtk_box_pack_start(GTK_BOX(b), label_markup(m1), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(b), label_markup(m2), FALSE, FALSE, 0);
    g_free(esc_t); g_free(esc_s); g_free(m1); g_free(m2);
    return b;
}

static GtkWidget *zone_defilante(GtkWidget **contenu) {
    GtkWidget *sw = gtk_scrolled_window_new(NULL, NULL);
    GtkWidget *b = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(b), 6);
    gtk_container_add(GTK_CONTAINER(sw), b);
    *contenu = b;
    return sw;
}

static GtkWidget *bouton(const char *txt, const char *css, GCallback cb, gpointer user_data) {
    GtkWidget *b = gtk_button_new_with_label(txt);
    if (css) gtk_widget_set_name(b, css);
    g_signal_connect(b, "clicked", cb, user_data);
    return b;
}

static void message_vide(GtkWidget *conteneur, const char *txt) {
    GtkWidget *l = gtk_label_new(txt);
    gtk_widget_set_name(l, "vide");
    gtk_box_pack_start(GTK_BOX(conteneur), l, FALSE, FALSE, 20);
}

static void repere(GtkWidget *conteneur, const char *txt) {
    GtkWidget *l = gtk_label_new(txt);
    gtk_widget_set_name(l, "repere");
    gtk_box_pack_start(GTK_BOX(conteneur), l, FALSE, FALSE, 2);
}

static void remplir_combo_modeles(GtkComboBoxText *combo) {
    for (int i = 0; i < NB_MODELES; i++) {
        gtk_combo_box_text_append_text(combo, MODELES_COURANTS[i]);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);
}

static void remplir_combo_problemes(GtkComboBoxText *combo) {
    for (int i = 0; i < NB_PROBLEMES; i++) {
        const char *pastille = CATALOGUE_PROBLEMES[i].etat_cible == ETAT_PANNE ? "🔴 Rouge" : "🟠 Orange";
        char *item = g_strdup_printf("[%s] %s (%ds • %.0f DT)",
                                     pastille,
                                     CATALOGUE_PROBLEMES[i].libelle,
                                     CATALOGUE_PROBLEMES[i].duree_sec,
                                     CATALOGUE_PROBLEMES[i].prix_estime);
        gtk_combo_box_text_append_text(combo, item);
        g_free(item);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);
}

static void remplir_combo_mecaniciens(GtkComboBoxText *combo) {
    for (int i = 0; i < NB_MECANICIENS; i++) {
        char occupe_info[120];
        if (mecanicien_occupe(MECANICIENS_DISPO[i], occupe_info, sizeof occupe_info)) {
            char *txt = g_strdup_printf("⛔ %s (Occupé : %s)", MECANICIENS_DISPO[i], occupe_info);
            gtk_combo_box_text_append_text(combo, txt);
            g_free(txt);
        } else {
            char *txt = g_strdup_printf("✅ %s (Disponible)", MECANICIENS_DISPO[i]);
            gtk_combo_box_text_append_text(combo, txt);
            g_free(txt);
        }
    }
    if (gtk_combo_box_get_active(GTK_COMBO_BOX(combo)) < 0) {
        gtk_combo_box_set_active(GTK_COMBO_BOX(combo), 0);
    }
}

/* =========================================================================
   PAIEMENT & SORTIE DE LA VOITURE DU PARC
   ========================================================================= */
static void accepter_frais_et_sortir_voiture(Demande *dem) {
    if (!dem || dem->payee_retiree) return;

    dem->en_cours = 0;
    dem->prete_retrait = 0;
    dem->payee_retiree = 1;

    char recap[140];
    snprintf(recap, sizeof recap,
             "%s — Payé %.2f DT & retirée du parc (verrouillée)",
             dem->description, dem->prix_estime);
    empiler_ou_maj_pile(dem, recap);

    int id_m = dem->id_machine;
    char mod_copie[50];
    snprintf(mod_copie, sizeof mod_copie, "%s", dem->modele_snapshot);

    retirer_machine_du_parc(id_m);
    nb_voitures_sorties++;
    machine_flash_id = 0;

    noter("💳 Frais acceptés (%.2f DT) : la voiture #%d (%s) est récupérée et a quitté le parc.",
          dem->prix_estime, id_m, mod_copie);

    actualiser_affichages();

    char *merci = g_strdup_printf(
        "🌸 Merci infiniment pour votre confiance envers AutoMaint !\n\n"
        "• Voiture : #%d (%s)\n"
        "• Mécanicien : %s\n"
        "• Frais payés : %.2f DT\n\n"
        "Votre véhicule a été récupéré et a quitté le parc. Bonne route et à très bientôt !",
        id_m, mod_copie, dem->mecanicien, dem->prix_estime);
    afficher_dialogue(GTK_MESSAGE_INFO, merci);
    g_free(merci);
}

static void on_accepter_frais_clicked(GtkWidget *btn, gpointer user_data) {
    (void)btn;
    Demande *dem = (Demande *)user_data;
    accepter_frais_et_sortir_voiture(dem);
}

/* =========================================================================
   MINUTEUR EN TEMPS RÉEL (chaque seconde)
   ========================================================================= */
static gboolean tick_minuteurs(gpointer data) {
    (void)data;
    int a_change = 0;

    for (Demande *d = listeDemandes; d; d = d->suivant) {
        if (d->en_cours && !d->payee_retiree && !d->prete_retrait) {
            a_change = 1;
            if (d->temps_restant_sec > 0) {
                d->temps_restant_sec--;
            }
            if (d->temps_restant_sec <= 0) {
                d->temps_restant_sec = 0;
                d->en_cours = 0;
                d->prete_retrait = 1;

                int idx = idx_machine(d->id_machine);
                if (idx >= 0) {
                    parc[idx].etat = ETAT_PRET_VERT;
                    signaler_machine(d->id_machine);
                }

                char recap[140];
                snprintf(recap, sizeof recap,
                         "%s — Prête (Vert), en attente du paiement de %.2f DT",
                         d->description, d->prix_estime);
                empiler_ou_maj_pile(d, recap);

                noter("🟢 La voiture #%d (%s) est prête (Vert) ! Frais estimés : %.2f DT — en attente de paiement.",
                      d->id_machine, d->modele_snapshot, d->prix_estime);

                char *notif = g_strdup_printf(
                    "🟢 Votre voiture est prête !\n\n"
                    "• Voiture : #%d (%s)\n"
                    "• Intervention : %s\n"
                    "• Mécanicien : %s\n"
                    "• Frais estimés : %.2f DT\n\n"
                    "Cliquez sur « Accepter les frais & récupérer » dans l'onglet « 3. Salle d'attente » pour payer et récupérer votre voiture.",
                    d->id_machine, d->modele_snapshot, d->description, d->mecanicien, d->prix_estime);
                afficher_dialogue(GTK_MESSAGE_INFO, notif);
                g_free(notif);
            }
        }
    }

    if (a_change) {
        actualiser_affichages();
    }
    return G_SOURCE_CONTINUE;
}

/* =========================================================================
   RAFRAÎCHISSEMENT DES AFFICHAGES
   ========================================================================= */
static void rafraichir_garage(void) {
    vider(flowbox_garage);
    if (nb_machines == 0) {
        message_vide(flowbox_garage,
            "🅿️ Aucune voiture actuellement dans le parc.\n"
            "Ajoutez une voiture avec un problème Orange ou Rouge ci-dessus.");
        gtk_widget_show_all(flowbox_garage);
        return;
    }

    for (int i = 0; i < nb_machines; i++) {
        Machine *m = &parc[i];
        GtkWidget *carte = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        gtk_widget_set_size_request(carte, 195, 175);
        gtk_widget_set_name(carte, CSS_CARTE[m->etat]);
        int flash = (m->id == machine_flash_id);
        if (flash) gtk_style_context_add_class(gtk_widget_get_style_context(carte), "flash");

        char *mod = g_markup_escape_text(m->modele, -1);
        char *txt = g_strdup_printf("<b>Machine #%d</b>\n<b>%s</b>\n<i>%s %s</i>\n🔧 Interventions : %d%s",
                                    m->id, mod, ICONE_ETAT[m->etat], NOM_ETAT[m->etat], m->nb_pannes,
                                    flash ? "\n<span foreground='#8E24AA'><b>✨ MODIFIÉE / TROUVÉE</b></span>" : "");
        GtkWidget *l = gtk_label_new(NULL);
        gtk_label_set_markup(GTK_LABEL(l), txt);
        gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
        g_free(mod); g_free(txt);

        gtk_box_pack_start(GTK_BOX(carte), image_voiture(m->etat, 130), FALSE, FALSE, 2);
        gtk_box_pack_start(GTK_BOX(carte), l, FALSE, FALSE, 2);
        gtk_container_add(GTK_CONTAINER(flowbox_garage), carte);
    }
    gtk_widget_show_all(flowbox_garage);
}

static void rafraichir_demandes(void) {
    vider(box_demandes);
    if (!listeDemandes) message_vide(box_demandes, "📭 Aucune demande pour l'instant.");
    repere(box_demandes, "▼ TÊTE DE LISTE — la plus récente (insertion en O(1))");
    for (Demande *d = listeDemandes; d; d = d->suivant) {
        char *mod = g_markup_escape_text(d->modele_snapshot, -1);
        char *desc = g_markup_escape_text(d->description, -1);
        char *meca = g_markup_escape_text(d->mecanicien, -1);
        char *statut = d->payee_retiree ? g_strdup_printf("🏁 Payée & sortie du parc (%s)", meca)
                     : d->prete_retrait ? g_strdup_printf("🟢 Prête (Vert) — %.2f DT à payer", d->prix_estime)
                     : d->en_cours ? g_strdup_printf("⏳ En traitement (%ds) — %s", d->temps_restant_sec, meca)
                     : g_strdup_printf("🕒 En file (~%ds • %.2f DT)", d->duree_totale_sec, d->prix_estime);

        char *txt = g_strdup_printf("<b>Demande #%d</b>  •  Voiture <b>#%d</b> (%s)  •  %s\n%s    <i>%s</i>",
                                    d->id_demande, d->id_machine, mod, NOM_PRIO[d->priorite], statut, desc);
        GtkWidget *ligne = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
        gtk_widget_set_name(ligne, d->payee_retiree ? "ligne-terminee" : "ligne-attente");
        gtk_box_pack_start(GTK_BOX(ligne), label_markup(txt), TRUE, TRUE, 0);
        gtk_box_pack_start(GTK_BOX(box_demandes), ligne, FALSE, FALSE, 2);
        g_free(mod); g_free(desc); g_free(meca); g_free(statut); g_free(txt);
    }
    gtk_widget_show_all(box_demandes);
}

static void rafraichir_file(void) {
    vider(box_file);
    if (!teteFile) {
        message_vide(box_file, "🎉 Aucune intervention en attente dans la file.");
    } else {
        repere(box_file, "🚪 TÊTE DE FILE — prochaine intervention prioritaire");
        int rang = 1;
        for (NoeudFile *f = teteFile; f; f = f->suivant, rang++) {
            Demande *d = f->d;
            int idx = idx_machine(d->id_machine);
            int etat = idx >= 0 ? parc[idx].etat : ETAT_REVISION;
            char *mod = g_markup_escape_text(d->modele_snapshot, -1);
            char *desc = g_markup_escape_text(d->description, -1);
            char *rg = g_strdup_printf("<span size='xx-large'><b>%d</b></span>", rang);
            char *txt = g_strdup_printf(
                "<b>Intervention #%d</b> — Voiture #%d (%s)\n%s  •  ⏱ %ds  •  💰 %.2f DT\n<i>%s</i>%s",
                d->id_demande, d->id_machine, mod, NOM_PRIO[d->priorite],
                d->duree_totale_sec, d->prix_estime, desc,
                rang == 1 ? "\n<b>🥇 PROCHAINE À ASSIGNER !</b>" : "");
            GtkWidget *t = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
            gtk_widget_set_name(t, CSS_TICKET[d->priorite]);
            gtk_box_pack_start(GTK_BOX(t), label_markup(rg), FALSE, FALSE, 6);
            gtk_box_pack_start(GTK_BOX(t), image_voiture(etat, 90), FALSE, FALSE, 0);
            gtk_box_pack_start(GTK_BOX(t), label_markup(txt), TRUE, TRUE, 0);
            gtk_box_pack_start(GTK_BOX(box_file), t, FALSE, FALSE, 3);
            g_free(mod); g_free(desc); g_free(rg); g_free(txt);
        }
    }
    gtk_widget_show_all(box_file);
}

static void rafraichir_salle_attente(void) {
    vider(box_attente_actif);
    int count = 0;

    for (Demande *d = listeDemandes; d; d = d->suivant) {
        if (d->payee_retiree || (!d->en_cours && !d->prete_retrait)) continue;
        count++;

        int etat_visuel = d->prete_retrait ? ETAT_PRET_VERT
                        : (idx_machine(d->id_machine) >= 0 ? parc[idx_machine(d->id_machine)].etat : ETAT_REVISION);
        char *mod = g_markup_escape_text(d->modele_snapshot, -1);
        char *desc = g_markup_escape_text(d->description, -1);
        char *meca = g_markup_escape_text(d->mecanicien, -1);

        GtkWidget *carte = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
        gtk_widget_set_name(carte, d->prete_retrait ? "carte-prete" : "carte-attente");

        gtk_box_pack_start(GTK_BOX(carte), image_voiture(etat_visuel, 110), FALSE, FALSE, 4);

        char *info = g_strdup_printf(
            "<b>Voiture #%d — %s</b> (Intervention #%d)\n"
            "🔧 Problème : <i>%s</i>\n"
            "👨‍🔧 Mécanicien : <b>%s</b>\n"
            "💰 Frais estimés : <b>%.2f DT</b>",
            d->id_machine, mod, d->id_demande, desc, meca, d->prix_estime);
        gtk_box_pack_start(GTK_BOX(carte), label_markup(info), TRUE, TRUE, 4);

        GtkWidget *cote = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        gtk_widget_set_size_request(cote, 250, -1);

        if (d->prete_retrait) {
            char *pret_txt = g_strdup_printf(
                "<span size='large' foreground='#1B5E20'><b>🟢 VOITURE PRÊTE !</b></span>\n"
                "Frais à régler : <b>%.2f DT</b>", d->prix_estime);
            gtk_box_pack_start(GTK_BOX(cote), label_markup(pret_txt), FALSE, FALSE, 2);
            gtk_box_pack_start(GTK_BOX(cote),
                bouton("✅ Accepter les frais & récupérer", "btn-fun",
                       G_CALLBACK(on_accepter_frais_clicked), d),
                FALSE, FALSE, 2);
            g_free(pret_txt);
        } else {
            int mins = d->temps_restant_sec / 60;
            int secs = d->temps_restant_sec % 60;
            char *timer_txt = g_strdup_printf(
                "<span size='x-large' foreground='#0D47A1'><b>⏱ %02d:%02d</b></span>\n"
                "<i>En traitement — temps restant</i>", mins, secs);
            gtk_box_pack_start(GTK_BOX(cote), label_markup(timer_txt), FALSE, FALSE, 2);
            g_free(timer_txt);
        }

        gtk_box_pack_start(GTK_BOX(carte), cote, FALSE, FALSE, 6);
        gtk_box_pack_start(GTK_BOX(box_attente_actif), carte, FALSE, FALSE, 4);

        g_free(mod); g_free(desc); g_free(meca); g_free(info);
    }

    if (count == 0) {
        message_vide(box_attente_actif,
            "🛋️ Aucune voiture en traitement ou en attente de retrait pour le moment.");
    }
    gtk_widget_show_all(box_attente_actif);
}

static void rafraichir_pile(void) {
    vider(box_pile);
    if (!sommetPile) {
        message_vide(box_pile, "📭 Pile vide — aucune opération enregistrée.");
    } else {
        repere(box_pile, "⬆ SOMMET DE LA PILE (LIFO)");
        for (NoeudPile *p = sommetPile; p; p = p->suivant) {
            Demande *d = p->d;
            char *mod = g_markup_escape_text(d->modele_snapshot, -1);
            char *act = g_markup_escape_text(p->action, -1);
            char *meca = g_markup_escape_text(d->mecanicien, -1);

            const char *badge = d->payee_retiree ? "🔒 SORTIE DU PARC (Non annulable)"
                              : d->prete_retrait ? "🟢 PRÊTE (En attente de paiement)"
                              : d->en_cours      ? "🛠 EN TRAITEMENT (Annulable)"
                              : "🕒 RETOURNÉE EN FILE";

            char *txt = g_strdup_printf(
                "<b>Intervention #%d</b> — Voiture #%d (%s)  •  %s\n"
                "📋 %s\n"
                "👨‍🔧 Mécanicien : <b>%s</b>",
                d->id_demande, d->id_machine, mod, badge, act, meca);

            GtkWidget *e = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
            gtk_widget_set_name(e, d->payee_retiree ? "ligne-terminee" : d->en_cours ? "pile-top" : "pile-item");
            gtk_box_pack_start(GTK_BOX(e), label_markup(txt), TRUE, TRUE, 0);
            gtk_box_pack_start(GTK_BOX(box_pile), e, FALSE, FALSE, 1);

            g_free(mod); g_free(act); g_free(meca); g_free(txt);
        }
    }
    gtk_widget_show_all(box_pile);
}

static void rafraichir_stats(void) {
    int n[3] = {0, 0, 0}, att[4] = {0, 0, 0, 0}, pire = -1;
    for (int i = 0; i < nb_machines; i++) {
        if (parc[i].etat >= 0 && parc[i].etat <= 2) n[parc[i].etat]++;
        if (parc[i].nb_pannes > 0 && (pire < 0 || parc[i].nb_pannes > parc[pire].nb_pannes)) pire = i;
    }
    for (NoeudFile *f = teteFile; f; f = f->suivant) att[f->d->priorite]++;

    int en_attente_retrait = n[ETAT_PRET_VERT];
    double ratio_pretes = nb_machines ? (double)en_attente_retrait / nb_machines : 1.0;

    char *capricieuse;
    if (pire >= 0) {
        char *m = g_markup_escape_text(parc[pire].modele, -1);
        capricieuse = g_strdup_printf("#%d %s (%d intervention(s))", parc[pire].id, m, parc[pire].nb_pannes);
        g_free(m);
    } else capricieuse = g_strdup("aucune");

    const char *grade = nb_voitures_sorties < 1 ? "🔰 Apprenti"
                      : nb_voitures_sorties < 3 ? "🔧 Mécano"
                      : nb_voitures_sorties < 6 ? "🏅 Expert" : "🏆 Maître de l'atelier";

    char *txt = g_strdup_printf(
        "<b>📊 PARC ACTUEL</b>\n"
        "• Voitures présentes dans le parc : <b>%d</b>\n"
        "• 🟢 Prêtes (Vert, à payer) : <b>%d</b>   🟠 En révision : <b>%d</b>   🔴 En panne : <b>%d</b>\n"
        "• Voitures payées & sorties du parc : <b>%d</b>\n\n"
        "<b>⏳ FILE D'ATTENTE</b> : <b>%d</b> intervention(s)  (P1 : %d  •  P2 : %d  •  P3 : %d)\n"
        "<b>🙃 Voiture la plus sollicitée</b> : %s\n"
        "<b>🎖 Grade de l'atelier</b> : %s",
        nb_machines, n[ETAT_PRET_VERT], n[ETAT_REVISION], n[ETAT_PANNE],
        nb_voitures_sorties,
        att[1] + att[2] + att[3], att[1], att[2], att[3], capricieuse, grade);
    gtk_label_set_markup(GTK_LABEL(label_stats), txt);
    g_free(txt); g_free(capricieuse);

    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(barre_dispo), ratio_pretes);
    char *pc = g_strdup_printf("Prêtes au retrait : %d / %d", en_attente_retrait, nb_machines);
    gtk_progress_bar_set_text(GTK_PROGRESS_BAR(barre_dispo), pc);
    g_free(pc);

    const char *humeur = nb_machines == 0 ? "✨ Parc vide : toutes les voitures ont été récupérées !"
                       : !teteFile ? "🧘 File prioritaire vide !"
                       : "🔧 Atelier actif : interventions Orange et Rouge en cours.";
    gtk_label_set_text(GTK_LABEL(label_humeur), humeur);
}

static void rafraichir_journal(void) {
    vider(box_journal);
    if (!journal) message_vide(box_journal, "Le journal est vide.");
    int k = 0;
    for (NoeudJournal *j = journal; j && k < 40; j = j->suivant, k++) {
        GtkWidget *l = gtk_label_new(j->texte);
        gtk_label_set_xalign(GTK_LABEL(l), 0.0);
        gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
        gtk_widget_set_name(l, k == 0 ? "journal-recent" : "journal-ligne");
        gtk_box_pack_start(GTK_BOX(box_journal), l, FALSE, FALSE, 1);
    }
    gtk_widget_show_all(box_journal);
}

static void actualiser_affichages(void) {
    /* Mémorise l'index du mécanicien sélectionné puis met à jour les statuts */
    int sel_meca = gtk_combo_box_get_active(GTK_COMBO_BOX(combo_meca_dispo));
    gtk_combo_box_text_remove_all(GTK_COMBO_BOX_TEXT(combo_meca_dispo));
    remplir_combo_mecaniciens(GTK_COMBO_BOX_TEXT(combo_meca_dispo));
    if (sel_meca >= 0 && sel_meca < NB_MECANICIENS) {
        gtk_combo_box_set_active(GTK_COMBO_BOX(combo_meca_dispo), sel_meca);
    }

    rafraichir_garage();
    rafraichir_demandes();
    rafraichir_file();
    rafraichir_salle_attente();
    rafraichir_pile();
    rafraichir_stats();
    rafraichir_journal();
}

/* =========================================================================
   GESTIONNAIRES D'ÉVÉNEMENTS
   ========================================================================= */
static void on_dem_mach_id_changed(GtkEditable *editable, gpointer user_data) {
    (void)editable;
    (void)user_data;
    const char *txt = gtk_entry_get_text(GTK_ENTRY(entry_dem_mach_id));
    int id = atoi(txt);
    if (id <= 0 || idx_machine(id) < 0) return;

    Demande *d = demande_courante_machine(id);
    if (d && d->prob_index >= 0 && d->prob_index < NB_PROBLEMES) {
        gtk_combo_box_set_active(GTK_COMBO_BOX(combo_dem_probleme), d->prob_index);
    }
}

static void on_ajouter_machine(GtkWidget *w, gpointer d) {
    (void)w; (void)d;
    int id = atoi(gtk_entry_get_text(GTK_ENTRY(entry_mach_id)));
    int mod_idx = gtk_combo_box_get_active(GTK_COMBO_BOX(combo_mach_modele));
    int prob_idx = gtk_combo_box_get_active(GTK_COMBO_BOX(combo_mach_probleme));

    if (id <= 0) {
        afficher_dialogue(GTK_MESSAGE_WARNING, "Saisissez un identifiant valide (> 0).");
        return;
    }
    if (mod_idx < 0 || mod_idx >= NB_MODELES) mod_idx = 0;

    int r = ajouter_machine(id, MODELES_COURANTS[mod_idx], prob_idx);
    if (r == -1) { afficher_dialogue(GTK_MESSAGE_WARNING, "Le garage est plein (100 machines max) !"); return; }
    if (r == -2) { afficher_dialogue(GTK_MESSAGE_WARNING, "Cet identifiant existe déjà dans le parc."); return; }

    gtk_entry_set_text(GTK_ENTRY(entry_mach_id), "");
    actualiser_affichages();
}

static void on_rechercher_abr(GtkWidget *w, gpointer d) {
    (void)w; (void)d;
    int id = atoi(gtk_entry_get_text(GTK_ENTRY(entry_mach_id)));
    int etapes = 0;
    NoeudABR *r = rechercherABR(racineABR, id, &etapes);
    if (!r || r->index < 0 || r->index >= nb_machines) {
        afficher_dialogue(GTK_MESSAGE_INFO,
            "❌ Aucune voiture trouvée avec cet identifiant dans le parc actuel.");
        return;
    }

    Machine *m = &parc[r->index];
    Demande *dem = demande_courante_machine(m->id);
    signaler_machine(m->id);

    const char *statut_dem = !dem ? "Aucun dossier"
                           : dem->payee_retiree ? "Payée & sortie"
                           : dem->prete_retrait ? "Prête (Vert — en attente de paiement)"
                           : dem->en_cours ? "En traitement (minuteur actif)"
                           : "En attente dans la file";

    char *infos = g_strdup_printf(
        "🚗 Fiche complète de la voiture #%d\n\n"
        "• Modèle : %s\n"
        "• Couleur / État : %s %s\n"
        "• Nombre d'interventions : %d\n"
        "• Problème : %s\n"
        "• Statut : %s\n"
        "• Mécanicien : %s\n"
        "• Temps estimé : %d s\n"
        "• Prix estimé : %.2f DT\n\n"
        "⚡ Recherche ABR : %d comparaison(s) (vs jusqu'à %d dans le tableau)",
        m->id, m->modele, ICONE_ETAT[m->etat], NOM_ETAT[m->etat], m->nb_pannes,
        dem ? dem->description : "Aucun",
        statut_dem,
        (dem && strlen(dem->mecanicien) > 0) ? dem->mecanicien : "Non assigné",
        dem ? (dem->en_cours ? dem->temps_restant_sec : dem->duree_totale_sec) : 0,
        dem ? dem->prix_estime : 0.0,
        etapes, nb_machines);

    noter("🔍 Fiche affichée pour #%d (%s) via ABR en %d comparaison(s)",
          m->id, m->modele, etapes);
    actualiser_affichages();
    afficher_dialogue(GTK_MESSAGE_INFO, infos);
    g_free(infos);
}

static void on_creer_demande(GtkWidget *w, gpointer d) {
    (void)w; (void)d;
    int id = atoi(gtk_entry_get_text(GTK_ENTRY(entry_dem_mach_id)));
    int prob_idx = gtk_combo_box_get_active(GTK_COMBO_BOX(combo_dem_probleme));

    if (id <= 0) {
        afficher_dialogue(GTK_MESSAGE_WARNING, "Indiquez un ID de machine valide (> 0).");
        return;
    }
    if (!creer_demande_probleme(id, prob_idx)) {
        afficher_dialogue(GTK_MESSAGE_WARNING, "Cette voiture n'est pas présente dans le parc actuel.");
        return;
    }
    actualiser_affichages();
}

static void on_panne_surprise(GtkWidget *w, gpointer d) {
    (void)w; (void)d;
    if (nb_machines == 0) {
        afficher_dialogue(GTK_MESSAGE_INFO, "Ajoutez d'abord une voiture dans le parc !");
        return;
    }
    int idx = rand() % nb_machines;
    int prob_idx = rand() % NB_PROBLEMES; /* Tous les problèmes sont Orange ou Rouge */
    creer_demande_probleme(parc[idx].id, prob_idx);
    actualiser_affichages();
}

static void on_assigner_mecanicien(GtkWidget *w, gpointer d) {
    (void)w; (void)d;
    if (!teteFile) {
        afficher_dialogue(GTK_MESSAGE_INFO, "Aucune intervention en attente dans la file.");
        return;
    }

    int meca_idx = gtk_combo_box_get_active(GTK_COMBO_BOX(combo_meca_dispo));
    if (meca_idx < 0 || meca_idx >= NB_MECANICIENS) meca_idx = 0;
    const char *meca_nom = MECANICIENS_DISPO[meca_idx];

    char occupe_info[120];
    if (mecanicien_occupe(meca_nom, occupe_info, sizeof occupe_info)) {
        char *err = g_strdup_printf(
            "⛔ %s est déjà occupé sur la voiture %s !\n\n"
            "Un mécanicien ne peut pas prendre en charge une autre voiture tant que sa voiture actuelle n'est pas terminée et récupérée.",
            meca_nom, occupe_info);
        afficher_dialogue(GTK_MESSAGE_WARNING, err);
        g_free(err);
        return;
    }

    Demande *dem = defiler();
    const char *note_act = gtk_entry_get_text(GTK_ENTRY(entry_action));

    char action_pile[140];
    if (strlen(note_act) > 0) {
        snprintf(action_pile, sizeof action_pile, "En traitement : %s — Note : %s",
                 dem->description, note_act);
    } else {
        snprintf(action_pile, sizeof action_pile, "En traitement : %s", dem->description);
    }

    snprintf(dem->mecanicien, sizeof dem->mecanicien, "%s", meca_nom);
    dem->en_cours = 1;
    dem->prete_retrait = 0;
    dem->payee_retiree = 0;
    dem->temps_restant_sec = dem->duree_totale_sec;

    empiler_ou_maj_pile(dem, action_pile);

    noter("👨‍🔧 %s prend en charge la voiture #%d (%s) — Temps estimé : %ds | Prix estimé : %.2f DT",
          dem->mecanicien, dem->id_machine, dem->modele_snapshot,
          dem->duree_totale_sec, dem->prix_estime);

    gtk_entry_set_text(GTK_ENTRY(entry_action), "");
    actualiser_affichages();

    char *msg = g_strdup_printf(
        "🔧 Mécanicien assigné !\n\n"
        "• Mécanicien : %s\n"
        "• Voiture : #%d (%s)\n"
        "• Temps estimé : %d secondes (minuteur en cours dans « 3. Salle d'attente »)\n"
        "• Prix estimé : %.2f DT",
        dem->mecanicien, dem->id_machine, dem->modele_snapshot,
        dem->duree_totale_sec, dem->prix_estime);
    afficher_dialogue(GTK_MESSAGE_INFO, msg);
    g_free(msg);
}

/* Annule uniquement une réparation EN TRAITEMENT (jamais une voiture payée / sortie) */
static void on_annuler_traitement_en_cours(GtkWidget *w, gpointer d) {
    (void)w; (void)d;

    Demande *cible = NULL;
    for (NoeudPile *p = sommetPile; p; p = p->suivant) {
        if (p->d && p->d->en_cours && !p->d->payee_retiree) {
            cible = p->d;
            break;
        }
    }

    if (!cible) {
        afficher_dialogue(GTK_MESSAGE_INFO,
            "ℹ️ Aucune réparation en cours de traitement à annuler.\n\n"
            "Rappel : une voiture déjà payée et sortie du parc (ou passée en Vert pour retrait) ne peut pas être annulée.");
        return;
    }

    char ancien_meca[60];
    snprintf(ancien_meca, sizeof ancien_meca, "%s", cible->mecanicien);

    cible->en_cours = 0;
    cible->prete_retrait = 0;
    cible->temps_restant_sec = cible->duree_totale_sec;
    cible->mecanicien[0] = '\0';

    retirer_de_la_pile(cible);
    enfilerPriorite(cible);

    int idx = idx_machine(cible->id_machine);
    if (idx >= 0) {
        recalculer_etat_machine(idx);
        signaler_machine(cible->id_machine);
    }

    noter("↩️ Traitement annulé pour la voiture #%d (%s) : retour en file prioritaire, %s est de nouveau disponible.",
          cible->id_machine, cible->modele_snapshot, ancien_meca);

    actualiser_affichages();

    char *msg = g_strdup_printf(
        "↩️ Traitement annulé !\n\n"
        "• Voiture : #%d (%s)\n"
        "• %s est de nouveau disponible pour une autre voiture.\n"
        "• L'intervention #%d est remise dans la file prioritaire.",
        cible->id_machine, cible->modele_snapshot, ancien_meca, cible->id_demande);
    afficher_dialogue(GTK_MESSAGE_INFO, msg);
    g_free(msg);
}

static void liberer_tout(void) {
    libererABR(racineABR);
    while (teteFile) defiler();
    while (sommetPile) {
        NoeudPile *t = sommetPile;
        sommetPile = t->suivant;
        free(t);
    }
    while (listeDemandes) {
        Demande *t = listeDemandes;
        listeDemandes = t->suivant;
        free(t);
    }
    while (journal) {
        NoeudJournal *t = journal;
        journal = t->suivant;
        free(t);
    }
}

static void on_destroy(GtkWidget *w, gpointer d) {
    (void)w; (void)d;
    if (timer_flash) g_source_remove(timer_flash);
    if (timer_banner) g_source_remove(timer_banner);
    if (timer_tick) g_source_remove(timer_tick);
    gtk_main_quit();
}

static void on_quitter(GtkWidget *w, gpointer d) {
    (void)w; (void)d;
    afficher_dialogue(GTK_MESSAGE_INFO,
        "🌸 Merci infiniment pour votre confiance envers AutoMaint v5 !\n"
        "Bonne route et excellente gestion de votre parc.");
    gtk_widget_destroy(fenetre);
}

/* =========================================================================
   THÈME PASTEL
   ========================================================================= */
static void appliquer_theme(void) {
    GtkCssProvider *p = gtk_css_provider_new();
    const char *css =
        "window { background-color: #F0F4F8; color: #37474F; }"
        "notebook tab { background-color: #E1BEE7; padding: 8px 14px; color: #263238; }"
        "notebook tab:checked { background-color: #B2DFDB; color: #102027; }"
        "entry, combobox button { background-color: #FFFFFF; border: 2px solid #CFD8DC; border-radius: 6px; padding: 6px; color: #263238; }"
        "button { background-image: none; background-color: #B2DFDB; color: #263238; font-weight: bold; border-radius: 8px; border: 1px solid #80CBC4; padding: 8px 14px; }"
        "button:hover { background-color: #FFCCBC; border-color: #FFAB91; }"
        "#btn-fun { background-color: #FFE082; border-color: #FFCA28; }"
        "#btn-danger { background-color: #F8BBD0; border-color: #F48FB1; }"
        "#banner-titre { background-color: #E8EAF6; border-radius: 10px; padding: 12px; color: #3949AB; }"
        "#section-titre { background-color: #EDE7F6; border-radius: 8px; padding: 8px 12px; color: #4527A0; }"
        "#action-banner { background-color: #E0F2F1; border-radius: 8px; padding: 8px 12px; color: #004D40; font-weight: bold; }"
        "#action-flash { background-color: #FFF59D; border-radius: 8px; padding: 8px 12px; color: #37474F; font-weight: bold; }"
        "#conseil-banner { background-color: #FFF8E1; border-radius: 8px; padding: 6px 12px; color: #5D4037; }"
        "#footer-merci { background-color: #FCE4EC; border-radius: 8px; padding: 10px; color: #880E4F; }"
        "#carte-verte { background-color: #E8F5E9; border: 2px solid #A5D6A7; border-radius: 12px; padding: 10px; }"
        "#carte-orange { background-color: #FFF3E0; border: 2px solid #FFCC80; border-radius: 12px; padding: 10px; }"
        "#carte-rouge { background-color: #FFEBEE; border: 2px solid #EF9A9A; border-radius: 12px; padding: 10px; }"
        "#carte-attente { background-color: #E3F2FD; border: 2px solid #90CAF9; border-radius: 12px; padding: 10px; }"
        "#carte-prete { background-color: #E8F5E9; border: 2px solid #66BB6A; border-radius: 12px; padding: 10px; }"
        ".flash { border-width: 4px; border-color: #8E24AA; }"
        "#ticket-p1 { background-color: #FFEBEE; border-left: 6px solid #E53935; border-radius: 8px; padding: 10px; }"
        "#ticket-p2 { background-color: #FFF3E0; border-left: 6px solid #FB8C00; border-radius: 8px; padding: 10px; }"
        "#ticket-p3 { background-color: #FFFDE7; border-left: 6px solid #FDD835; border-radius: 8px; padding: 10px; }"
        "#ligne-attente { background-color: #FFFFFF; border: 1px solid #CFD8DC; border-radius: 8px; padding: 8px; }"
        "#ligne-terminee { background-color: #F1F8E9; border: 1px solid #C5E1A5; border-radius: 8px; padding: 8px; }"
        "#pile-top { background-color: #E1F5FE; border: 2px solid #4FC3F7; border-radius: 8px; padding: 10px; }"
        "#pile-item { background-color: #FFFFFF; border: 1px solid #CFD8DC; border-radius: 8px; padding: 8px; }"
        "#repere { color: #546E7A; font-style: italic; font-weight: bold; }"
        "#vide { color: #78909C; font-style: italic; }"
        "#journal-recent { color: #1B5E20; font-weight: bold; }"
        "#journal-ligne { color: #37474F; }";

    gtk_css_provider_load_from_data(p, css, -1, NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(p),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
    );
    g_object_unref(p);
}

/* =========================================================================
   PROGRAMME PRINCIPAL
   ========================================================================= */
int main(int argc, char *argv[]) {
    srand((unsigned int)time(NULL));
    gtk_init(&argc, &argv);
    appliquer_theme();

    fenetre = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(fenetre), "AutoMaint v5 — Gestion Visuelle de Maintenance");
    gtk_window_set_default_size(GTK_WINDOW(fenetre), 1040, 750);
    g_signal_connect(fenetre, "destroy", G_CALLBACK(on_destroy), NULL);

    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(root), 12);
    gtk_container_add(GTK_CONTAINER(fenetre), root);

    GtkWidget *banniere = label_markup(
        "<span size='x-large'><b>🚗 AutoMaint v5 — Atelier de Maintenance</b></span>\n"
        "<i>🟠 Orange : En révision  •  🔴 Rouge : En panne  •  🟢 Vert : Prête (à payer puis sortie du parc)</i>");
    gtk_widget_set_name(banniere, "banner-titre");
    gtk_box_pack_start(GTK_BOX(root), banniere, FALSE, FALSE, 0);

    label_action = gtk_label_new("✨ Dernière modification : prêt !");
    gtk_widget_set_name(label_action, "action-banner");
    gtk_label_set_xalign(GTK_LABEL(label_action), 0.0);
    gtk_box_pack_start(GTK_BOX(root), label_action, FALSE, FALSE, 0);

    label_conseil = gtk_label_new("💡 Conseil du mécano : choisissez un modèle et un problème Orange ou Rouge.");
    gtk_widget_set_name(label_conseil, "conseil-banner");
    gtk_label_set_xalign(GTK_LABEL(label_conseil), 0.0);
    gtk_box_pack_start(GTK_BOX(root), label_conseil, FALSE, FALSE, 0);

    GtkWidget *notebook = gtk_notebook_new();
    gtk_box_pack_start(GTK_BOX(root), notebook, TRUE, TRUE, 4);

    /* --- PAGE 1 : PARC & ABR --- */
    GtkWidget *tab1 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(tab1), 10);
    gtk_box_pack_start(GTK_BOX(tab1),
        titre_section("Page 1 — Parc Machines & Recherche Rapide",
                      "Choisissez un modèle courant et un problème Orange ou Rouge (la voiture quitte le parc après paiement)"),
        FALSE, FALSE, 0);

    GtkWidget *grid1 = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid1), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid1), 10);

    entry_mach_id = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry_mach_id), "ID (ex: 104)");

    combo_mach_modele = gtk_combo_box_text_new();
    remplir_combo_modeles(GTK_COMBO_BOX_TEXT(combo_mach_modele));

    combo_mach_probleme = gtk_combo_box_text_new();
    remplir_combo_problemes(GTK_COMBO_BOX_TEXT(combo_mach_probleme));

    gtk_grid_attach(GTK_GRID(grid1), label_gras("ID :"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid1), entry_mach_id, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid1), label_gras("Modèle :"), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid1), combo_mach_modele, 3, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid1), label_gras("Problème :"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid1), combo_mach_probleme, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid1), bouton("🚗 Ajouter", NULL, G_CALLBACK(on_ajouter_machine), NULL), 2, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid1), bouton("🔍 Rechercher (ABR)", "btn-fun", G_CALLBACK(on_rechercher_abr), NULL), 3, 1, 1, 1);
    gtk_box_pack_start(GTK_BOX(tab1), grid1, FALSE, FALSE, 0);

    GtkWidget *scroll1 = gtk_scrolled_window_new(NULL, NULL);
    flowbox_garage = gtk_flow_box_new();
    gtk_widget_set_valign(flowbox_garage, GTK_ALIGN_START);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flowbox_garage), 4);
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flowbox_garage), GTK_SELECTION_NONE);
    gtk_container_add(GTK_CONTAINER(scroll1), flowbox_garage);
    gtk_box_pack_start(GTK_BOX(tab1), scroll1, TRUE, TRUE, 0);

    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), tab1, label_gras("1. Parc & ABR"));

    /* --- PAGE 2 : DEMANDES & ASSIGNATION MÉCANICIEN --- */
    GtkWidget *tab2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(tab2), 10);
    gtk_box_pack_start(GTK_BOX(tab2),
        titre_section("Page 2 — Demandes, File Prioritaire & Assignation Mécanicien",
                      "Saisissez un ID pour afficher son problème, puis choisissez un mécanicien disponible"),
        FALSE, FALSE, 0);

    GtkWidget *grid2 = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid2), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid2), 10);

    entry_dem_mach_id = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry_dem_mach_id), "ID voiture (ex: 102)");
    g_signal_connect(entry_dem_mach_id, "changed", G_CALLBACK(on_dem_mach_id_changed), NULL);

    combo_dem_probleme = gtk_combo_box_text_new();
    remplir_combo_problemes(GTK_COMBO_BOX_TEXT(combo_dem_probleme));

    combo_meca_dispo = gtk_combo_box_text_new();
    remplir_combo_mecaniciens(GTK_COMBO_BOX_TEXT(combo_meca_dispo));

    entry_action = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry_action), "Note / précision optionnelle");

    gtk_grid_attach(GTK_GRID(grid2), label_gras("ID Voiture :"), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid2), entry_dem_mach_id, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid2), label_gras("Problème :"), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid2), combo_dem_probleme, 3, 0, 1, 1);

    gtk_grid_attach(GTK_GRID(grid2), bouton("📩 Déclarer problème", NULL, G_CALLBACK(on_creer_demande), NULL), 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid2), bouton("🎲 Panne surprise !", "btn-fun", G_CALLBACK(on_panne_surprise), NULL), 2, 1, 2, 1);

    gtk_grid_attach(GTK_GRID(grid2), label_gras("Mécanicien :"), 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid2), combo_meca_dispo, 1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid2), label_gras("Précision :"), 2, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid2), entry_action, 3, 2, 1, 1);

    gtk_grid_attach(GTK_GRID(grid2), bouton("🔧 Assigner mécanicien (démarrer minuteur)", NULL, G_CALLBACK(on_assigner_mecanicien), NULL), 1, 3, 3, 1);
    gtk_box_pack_start(GTK_BOX(tab2), grid2, FALSE, FALSE, 0);

    GtkWidget *paned2 = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    GtkWidget *p_gauche = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_pack_start(GTK_BOX(p_gauche), label_gras("⏳ File prioritaire (P1 → P2 → P3) :"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_gauche), zone_defilante(&box_file), TRUE, TRUE, 0);

    GtkWidget *p_droite = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_box_pack_start(GTK_BOX(p_droite), label_gras("📋 Liste des demandes :"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(p_droite), zone_defilante(&box_demandes), TRUE, TRUE, 0);

    gtk_paned_pack1(GTK_PANED(paned2), p_gauche, TRUE, FALSE);
    gtk_paned_pack2(GTK_PANED(paned2), p_droite, TRUE, FALSE);
    gtk_paned_set_position(GTK_PANED(paned2), 490);
    gtk_box_pack_start(GTK_BOX(tab2), paned2, TRUE, TRUE, 0);

    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), tab2, label_gras("2. Atelier & Demandes"));

    /* --- PAGE 3 : SALLE D'ATTENTE & MINUTEURS --- */
    GtkWidget *tab3 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(tab3), 10);
    gtk_box_pack_start(GTK_BOX(tab3),
        titre_section("Page 3 — Salle d'Attente : Réparations en Cours & Retrait",
                      "Minuteur sur le côté pendant le traitement ; passage au Vert et paiement pour récupérer la voiture"),
        FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(tab3), zone_defilante(&box_attente_actif), TRUE, TRUE, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), tab3, label_gras("3. Salle d'attente"));

    /* --- PAGE 4 : HISTORIQUE (PILE LIFO) --- */
    GtkWidget *tab4 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(tab4), 10);
    gtk_box_pack_start(GTK_BOX(tab4),
        titre_section("Page 4 — Historique & Suivi (Pile LIFO)",
                      "Annulation possible uniquement pour un traitement en cours ; les voitures payées/sorties sont verrouillées"),
        FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(tab4),
        bouton("↩️ Annuler traitement en cours (Dépiler)", "btn-danger", G_CALLBACK(on_annuler_traitement_en_cours), NULL),
        FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(tab4), zone_defilante(&box_pile), TRUE, TRUE, 0);
    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), tab4, label_gras("4. Historique (Pile)"));

    /* --- PAGE 5 : STATISTIQUES & JOURNAL --- */
    GtkWidget *tab5 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(tab5), 10);
    gtk_box_pack_start(GTK_BOX(tab5),
        titre_section("Page 5 — Tableau de Bord & Journal Horodaté",
                      "Statistiques du parc et journal chaîné des événements"),
        FALSE, FALSE, 0);

    label_stats = label_markup("");
    gtk_box_pack_start(GTK_BOX(tab5), label_stats, FALSE, FALSE, 0);

    barre_dispo = gtk_progress_bar_new();
    gtk_progress_bar_set_show_text(GTK_PROGRESS_BAR(barre_dispo), TRUE);
    gtk_box_pack_start(GTK_BOX(tab5), barre_dispo, FALSE, FALSE, 0);

    label_humeur = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(label_humeur), 0.0);
    gtk_box_pack_start(GTK_BOX(tab5), label_humeur, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(tab5), label_gras("📜 Journal des modifications :"), FALSE, FALSE, 2);
    gtk_box_pack_start(GTK_BOX(tab5), zone_defilante(&box_journal), TRUE, TRUE, 0);

    gtk_notebook_append_page(GTK_NOTEBOOK(notebook), tab5, label_gras("5. Stats & Journal"));

    /* --- PIED DE PAGE --- */
    GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *merci = label_markup(
        "<b>🌸 Merci de votre confiance envers AutoMaint v5 !</b> — Gestion claire et visuelle de votre parc.");
    gtk_widget_set_name(merci, "footer-merci");
    gtk_box_pack_start(GTK_BOX(footer), merci, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(footer), bouton("🚪 Quitter", "btn-danger", G_CALLBACK(on_quitter), NULL), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(root), footer, FALSE, FALSE, 0);

    /* Machines initiales en Orange et Rouge (jamais en Vert au départ) */
    ajouter_machine(101, "Peugeot 208", 0);   /* Orange : Vidange huile moteur & filtre */
    ajouter_machine(102, "Renault Clio", 1);  /* Orange : Plaquettes de frein usées */
    ajouter_machine(103, "Camion Isuzu", 5);  /* Rouge : Panne moteur / Surchauffe */
    machine_flash_id = 0;

    actualiser_affichages();
    timer_tick = g_timeout_add(1000, tick_minuteurs, NULL);

    gtk_widget_show_all(fenetre);
    gtk_main();

    liberer_tout();
    return 0;
}
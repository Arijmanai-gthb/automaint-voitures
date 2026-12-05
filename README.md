> Bienvenue dans **AutoMaint** !
> # AutoMaint — Gestion d'un atelier de maintenance de voitures

Application de bureau écrite en **langage C**, avec une fenêtre graphique faite avec **GTK 3**.

Elle simule un atelier : on enregistre des voitures, on déclare leurs pannes, on donne chaque réparation à un mécanicien, puis la voiture est payée et quitte l'atelier.

Le but du projet est aussi d'apprendre les **structures de données** : chaque besoin utilise la structure la plus adaptée.

---

## 1. Ce que fait l'application

- Ajouter une voiture avec son numéro (ID), son modèle et son problème.
- Chercher une voiture par son ID.
- Déclarer un problème, avec une priorité (P1 urgent, P2 important).
- Assigner un mécanicien : un minuteur démarre.
- Payer quand la réparation est finie, puis la voiture sort du parc.
- Annuler une réparation en cours.
- Voir les statistiques et le journal des événements.

**Les couleurs des voitures :**

| Couleur | Signification |
|---|---|
| Orange | En révision |
| Rouge | En panne |
| Vert | Réparée, prête à être payée |

---

## 2. Les 5 onglets expliqués

### Onglet 1 — Parc & ABR
**À quoi il sert :** gérer les voitures du parc.

- **Ce qu'on voit :** un formulaire (ID, modèle, problème) et les cartes colorées des voitures. Chaque carte affiche l'ID, le modèle, l'état et le nombre d'interventions.
- **Ce qu'on fait :**
  - **Ajouter** : enregistre la voiture dans le parc.
  - **Rechercher (ABR)** : retrouve une voiture par son ID et indique combien d'étapes l'arbre a parcourues.
- **Structures utilisées :** tableau et arbre binaire de recherche.

### Onglet 2 — Atelier & Demandes
**À quoi il sert :** déclarer les pannes et lancer les réparations.

- **Ce qu'on voit :** un formulaire, la **file prioritaire** et la liste des demandes.
- **Ce qu'on fait :**
  - **Déclarer problème** : crée une demande pour une voiture. Elle entre dans la file.
  - **Panne surprise** : crée une panne au hasard sur une voiture du parc.
  - **Assigner mécanicien** : retire la première demande de la file, donne la réparation au mécanicien choisi et démarre le minuteur.
- **Structures utilisées :** liste chaînée (demandes) et file prioritaire.

### Onglet 3 — Salle d'attente
**À quoi il sert :** suivre les réparations et faire payer les clients.

- **Ce qu'on voit :** les réparations en cours avec leur minuteur et leur mécanicien.
- **Ce qu'on fait :** quand le minuteur arrive à zéro, la voiture devient verte. On clique alors sur **Accepter les frais & récupérer** : la voiture est payée et sort du parc.
- **Structures utilisées :** liste chaînée (demandes), tableau et arbre (pour retirer la voiture).

### Onglet 4 — Historique (Pile)
**À quoi il sert :** annuler une réparation.

- **Ce qu'on voit :** la pile des traitements, avec le plus récent au sommet.
- **Ce qu'on fait :** **Annuler traitement en cours** retire le traitement actif le plus récent. Le mécanicien est libéré et la demande retourne dans la file.
- **Limite :** une voiture déjà verte ou payée ne peut plus être annulée.
- **Structure utilisée :** pile.

### Onglet 5 — Stats & Journal
**À quoi il sert :** avoir une vue d'ensemble.

- **Ce qu'on voit :**
  - le nombre de voitures par couleur ;
  - les demandes en attente par priorité ;
  - la machine qui a eu le plus de pannes ;
  - une barre « Prêtes au retrait » ;
  - le **journal** : la liste des événements avec l'heure, le plus récent en premier.
- **Ce qu'on fait :** on consulte seulement, rien à cliquer.
- **Structures utilisées :** tableau, file et liste chaînée (journal).

---

## 3. Les structures de données

| Structure | Rôle dans le projet | Fichier |
|---|---|---|
| **Tableau** | Garde les voitures du parc (100 au maximum) | `machine.c` |
| **Arbre binaire de recherche (ABR)** | Trouve une voiture rapidement avec son ID | `NoeudABR.c` |
| **Liste chaînée** | Garde les demandes de réparation et le journal | `demande.c`, `journal.c` |
| **File prioritaire** | Décide quelle réparation traiter en premier | `file.c` |
| **Pile** | Permet d'annuler la dernière réparation lancée | `pile.c` |

**Où chacune est utilisée :**

- **Tableau** : une voiture ajoutée prend la première case libre. Quand une voiture est payée, elle est retirée et les cases sont décalées.
- **ABR** : chaque nœud garde l'ID de la voiture et sa case dans le tableau. C'est ce qui sert au bouton « Rechercher ».
- **Liste chaînée** : une liste pour les demandes, une liste pour le journal. Le journal met le dernier événement en premier.
- **File prioritaire** : une demande urgente (P1) passe avant une demande importante (P2). À priorité égale, la première arrivée passe la première.
- **Pile** : quand un traitement démarre, il est empilé. Le bouton « Annuler » retire le plus récent encore en cours.

---

## 4. Les opérations principales

| Opération | Exemples dans le programme |
|---|---|
| **Ajout** | Ajouter une voiture, créer une demande, ajouter une ligne au journal |
| **Suppression** | Retirer une voiture payée, sortir une demande de la file, annuler un traitement |
| **Modification** | Changer la couleur d'une voiture, assigner un mécanicien, faire avancer le minuteur |
| **Recherche** | Trouver une voiture par ID, vérifier si un mécanicien est libre |

**Règles à connaître :**
- Un mécanicien occupé ne peut pas recevoir une autre voiture.
- Une voiture déjà verte ou payée ne peut pas être annulée.
- Le parc contient 100 voitures au maximum.

---

## 5. Fonctionnalités supplémentaires

Ces fonctionnalités ne sont ni des ajouts, ni des suppressions, ni des modifications, ni des recherches de données. Elles rendent l'application automatique, claire et agréable à utiliser. Toutes sont dans `automaint_voitures.c`.

| Fonctionnalité | Ce qu'elle fait | Fonction(s) dans le programme |
|---|---|---|
| **Minuteur automatique** | Chaque seconde, fait baisser le temps restant des réparations en cours. À zéro, la voiture passe au vert. | `tick_minuteurs` (lancée dans `main` avec `g_timeout_add(1000, ...)`) |
| **Messages de dialogue** | Affiche une fenêtre quand une voiture est prête, quand un traitement est annulé, et un remerciement après le paiement. | `afficher_dialogue` |
| **Voitures dessinées** | Dessine l'image de la voiture selon son état (rouge, orange ou vert) avec du SVG. | `creer_image_voiture`, `image_voiture` |
| **Surbrillance de la voiture modifiée** | Met la voiture en évidence pendant 3,5 secondes. | `signaler_machine`, `fin_flash_machine` |
| **Bannière « Dernière modification »** | Affiche la dernière action et change de couleur pendant 1,5 seconde. | `noter`, `fin_flash_banner` |
| **Conseil du mécano** | Affiche un conseil aléatoire à chaque action. | `noter` (tableau `CONSEILS`, choix avec `rand()`) |
| **Message d'humeur** | Affiche « Parc vide », « File prioritaire vide » ou « Atelier actif » dans l'onglet 5. | `rafraichir_stats` |
| **Statistiques et barre de progression** | Compte les voitures par couleur, la machine la plus capricieuse et les voitures prêtes au retrait. | `rafraichir_stats` |
| **Remplissage automatique du problème** | Quand on tape l'ID d'une voiture qui a déjà une demande, son problème est choisi automatiquement dans la liste. | `on_dem_mach_id_changed` |
| **Listes déroulantes** | Remplissent les choix de modèles, de problèmes et de mécaniciens, pour éviter les erreurs de saisie. | `remplir_combo_modeles`, `remplir_combo_problemes`, `remplir_combo_mecaniciens` |
| **Mécaniciens disponibles ou occupés** | La liste indique « Disponible » ou « Occupé » avec la voiture en cours. | `remplir_combo_mecaniciens`, `mecanicien_occupe` |
| **Rafraîchissement automatique de l'affichage** | Met à jour tous les onglets après chaque action. | `actualiser_affichages` (appelle `rafraichir_garage`, `rafraichir_demandes`, `rafraichir_file`, `rafraichir_salle_attente`, `rafraichir_pile`, `rafraichir_stats`, `rafraichir_journal`) |
| **Thème pastel** | Applique les couleurs de toute la fenêtre avec du CSS GTK. | `appliquer_theme` |
| **Libération de la mémoire** | Libère l'arbre, la file, la pile, les demandes et le journal à la fermeture. | `liberer_tout` (appelée à la fin de `main`) |

---

## 6. Organisation des fichiers

```
automaint_voitures.c   Fenêtre, boutons et logique principale
machine.c / .h         Le tableau des voitures
NoeudABR.c / .h        L'arbre de recherche
demande.c / .h         La liste des demandes
file.c / .h            La file prioritaire
pile.c / .h            La pile d'annulation
journal.c / .h         Le journal
constant.c / .h        Modèles, mécaniciens, problèmes, couleurs
README.md              Ce fichier
```

Les fichiers `.h` décrivent ce qui existe. Les fichiers `.c` contiennent le code.

---

## 7. Comment lancer le programme

### Sous Windows

1. Installer [MSYS2](https://www.msys2.org/).
2. Ouvrir **MSYS2 MinGW64** (l'icône bleue).
3. Installer GTK et le compilateur (une seule fois) :
   ```
   pacman -S mingw-w64-x86_64-gtk3 mingw-w64-x86_64-pkg-config mingw-w64-x86_64-gcc
   ```
4. Aller dans le dossier du projet :
   ```
   cd "/c/chemin/vers/le/projet"
   ```
5. Compiler et lancer :
   ```
   gcc -g automaint_voitures.c NoeudABR.c machine.c demande.c pile.c file.c journal.c constant.c -o automaint_voitures.exe $(pkg-config --cflags --libs gtk+-3.0) -Wall && ./automaint_voitures.exe
   ```

### Sous Linux (Debian / Ubuntu)

```
sudo apt install build-essential pkg-config libgtk-3-dev
gcc -g automaint_voitures.c NoeudABR.c machine.c demande.c pile.c file.c journal.c constant.c -o automaint_voitures $(pkg-config --cflags --libs gtk+-3.0) -Wall
./automaint_voitures
```

---

## 8. Technologies

- Langage **C**
- **GTK 3** pour la fenêtre
   Bonne lecture et bonne découverte !

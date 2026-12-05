#define MAX_MACHINES 100
typedef struct {
    int id;
    char modele[50];
    int etat;
    int nb_pannes;
} Machine;

extern Machine parc[];
extern int nb_machines;
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <windows.h>   // QueryPerformanceCounter (wall clock)


/* -----------------------------------------------------------------------
 * Constantes
 * ----------------------------------------------------------------------- */

#define TAILLE_TT      1048576   // 2^20 entrées — bon compromis mémoire/perf
#define VIDE           '.'
#define INFINI         1000000
#define PROFONDEUR_MAX 100
#define MAX_COUPS      256

#define CASE(ligne, col)  ((ligne) * 8 + (col))
#define LIGNE(index)      ((index) / 8)
#define COLONNE(index)    ((index) % 8)

int PST_PION[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
     5,  5, 10, 25, 25, 10,  5,  5,
     0,  0,  5, 20, 20,  5,  0,  0,
     3, -3, -8,  0,  0, -8, -3,  3,
     5, 10, 10,-20,-20, 10, 10,  5,
     0,  0,  0,  0,  0,  0,  0,  0
};


int PST_CAVALIER[64] = {
    -35,-35,-35,-30,-30,-35,-35,-35,
    -10,-10,-10,-10,-10,-10,-10,-10,
     10, 10, 10, 15, 15, 10, 10, 10,
     15, 15, 15, 20, 20, 15, 15, 15,
     15, 15, 15, 20, 20, 15, 15, 15,
     10, 10, 10, 15, 15, 10, 10, 10,
    -10,-10,-10,-10,-10,-10,-10,-10,
    -35,-35,-35,-30,-30,-35,-35,-35
};


int PST_FOU[64] = {
    -15,-10,-10,-10,-10,-10,-10,-15,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5, 10, 10,  5,  0,-10,
    -10,  5,  5, 10, 10,  5,  5,-10,
    -10,  0, 10, 10, 10, 10,  0,-10,
    -10,  5,  5,  5,  5,  5,  5,-10,
    -10,  5,  0,  0,  0,  0,  5,-10,
    -15,-10,-10,-10,-10,-10,-10,-15
};


int PST_TOUR[64] = {
     0,  0,  0,  2,  2,  0,  0,  0,
     5,  8,  8, 10, 10,  8,  8,  5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
     0,  0,  0,  5,  5,  0,  0,  0
};


int PST_DAME[64] = {
    -20,-10,-10, -5, -5,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5,  5,  5,  5,  0,-10,
     -5,  0,  5,  5,  5,  5,  0, -5,
     -5,  0,  5,  5,  5,  5,  0, -5,
    -10,  0,  5,  5,  5,  5,  0,-10,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -20,-10,-10, -5, -5,-10,-10,-20
};


int PST_ROI_MILIEU[64] = {
    -40,-40,-50,-60,-60,-50,-40,-40,
    -40,-40,-50,-60,-60,-50,-40,-40,
    -40,-40,-50,-60,-60,-50,-40,-40,
    -40,-40,-50,-60,-60,-50,-40,-40,
    -30,-30,-40,-50,-50,-40,-30,-30,
    -20,-20,-30,-40,-40,-30,-20,-20,
    -15, 15, 25,  0,  0, 25, 15,-15,
    -20, 25, 30,  0,  0, 30, 25,-20
};

int PST_ROI_FINALE[64] = {
    -40,-25,-15,-10,-10,-15,-25,-40,
    -25, -5, 10, 15, 15, 10, -5,-25,
    -15, 10, 25, 30, 30, 25, 10,-15,
    -10, 15, 30, 40, 40, 30, 15,-10,
    -10, 15, 30, 40, 40, 30, 15,-10,
    -15, 10, 25, 30, 30, 25, 10,-15,
    -25, -5, 10, 15, 15, 10, -5,-25,
    -40,-25,-15,-10,-10,-15,-25,-40
};

/* -----------------------------------------------------------------------
 * Structures
 * ----------------------------------------------------------------------- */

// Type de borne stockée dans la TT
typedef enum { EXACT, BORNE_INF, BORNE_SUP } TypeBorne;

// Tout ce qu'il faut pour annuler un coup (make/unmake)
typedef struct {
    char piece_capturee;
    int  roque_blanc_petit;
    int  roque_blanc_grand;
    int  roque_noir_petit;
    int  roque_noir_grand;
    int  pos_roi_blanc;
    int  pos_roi_noir;
    int  score_materiel;
    int  case_depart_tour_roque;
    int  case_arrivee_tour_roque;
    char piece_tour_roque;
    int case_en_passant_avant;    // Case d'en passant avant le coup (-1 si non disponible)
    int case_pion_cap_ep;       // Case du pion capturé en passant (si applicable)
    uint64_t hash;   // snapshot pour restauration O(1)
} Historique;

typedef struct {
    uint64_t  cle_zobrist;
    int       profondeur;
    int       score;
    TypeBorne type_borne;
    int       coup_depuis;
    int       coup_vers;
} EntreeTT;

typedef struct {
    char     plateau[64];
    int      trait;
    int      roque_blanc_petit;
    int      roque_blanc_grand;
    int      roque_noir_petit;
    int      roque_noir_grand;
    int      pos_roi_blanc;
    int      pos_roi_noir;
    int      score_materiel;
    int      case_en_passant;
    uint64_t hash;
} Etat;

typedef struct {
    int  depuis;
    int  vers;
    char promotion;  // 'Q', 'R', 'B', 'N' ou '\0'
} Coup;

typedef struct {
    Coup coups[MAX_COUPS];
    int  nombre;
} ListeCoups;

typedef struct {
    Coup coups_tueurs[PROFONDEUR_MAX][2];
    int  historique[64][64];
} InfoRecherche;


/* -----------------------------------------------------------------------
 * Variables globales
 * ----------------------------------------------------------------------- */

EntreeTT table_transposition[TAILLE_TT];

uint64_t zobrist_pieces[12][64];
uint64_t zobrist_roque[4];
uint64_t zobrist_trait_blanc;
uint64_t zobrist_en_passant[8];

int LMR_TABLE[PROFONDEUR_MAX][MAX_COUPS];

void init_lmr() {
    for (int d = 1; d < PROFONDEUR_MAX; d++)
        for (int m = 1; m < MAX_COUPS; m++) {
            double r = log((double)d) * log((double)m) / 2.0;
            LMR_TABLE[d][m] = (int)r;
        }
    // depth=0 or move=0 → no reduction
    for (int i = 0; i < PROFONDEUR_MAX; i++) LMR_TABLE[i][0] = 0;
    for (int i = 0; i < MAX_COUPS;      i++) LMR_TABLE[0][i] = 0;
}

/* -----------------------------------------------------------------------
 * Utilitaires basiques
 * ----------------------------------------------------------------------- */

uint64_t rand64() {
    return ((uint64_t)rand() << 45) ^ ((uint64_t)rand() << 30)
         ^ ((uint64_t)rand() << 15) ^ rand();
}

char minuscule(char c) {
    if (c >= 'A' && c <= 'Z') return c + ('a' - 'A');
    return c;
}

char majuscule(char c) {
    if (c >= 'a' && c <= 'z') return c - ('a' - 'A');
    return c;
}

bool est_majuscule(char c) {
    return (c >= 'A' && c <= 'Z');
}

// 0 = blanc, 1 = noir, -1 = vide
int couleur_piece(char piece) {
    if (piece >= 'A' && piece <= 'Z') return 0;
    if (piece >= 'a' && piece <= 'z') return 1;
    return -1;
}

int valeur_piece(char piece) {
    switch(piece) {
        case 'P': return  100;  case 'N': return  350;  case 'B': return  400;
        case 'R': return  500;  case 'Q': return  1100;  case 'K': return  20000;
        case 'p': return -100;  case 'n': return -350;  case 'b': return -400;
        case 'r': return -500;  case 'q': return -1100;  case 'k': return -20000;
        default:  return 0;
    }
}

int indice_piece(char piece) {
    switch(piece) {
        case 'P': return 0; case 'N': return 1; case 'B': return 2;
        case 'R': return 3; case 'Q': return 4; case 'K': return 5;
        case 'p': return 6; case 'n': return 7; case 'b': return 8;
        case 'r': return 9; case 'q': return 10; case 'k': return 11;
        default:  return -1;
    }
}

char* coup_en_chaine(Coup coup, char* tampon) {
    tampon[0] = 'a' + COLONNE(coup.depuis);
    tampon[1] = '8' - LIGNE(coup.depuis);
    tampon[2] = 'a' + COLONNE(coup.vers);
    tampon[3] = '8' - LIGNE(coup.vers);
    if (coup.promotion) {
        tampon[4] = coup.promotion;
        tampon[5] = '\0';
    } else {
        tampon[4] = '\0';
    }
    return tampon;
}

Coup chaine_en_coup(char notation[5]) {
    Coup coup;
    coup.depuis = CASE('8' - notation[1], notation[0] - 'a');
    coup.vers   = CASE('8' - notation[3], notation[2] - 'a');
    coup.promotion = (notation[4] != '\0') ? notation[4] : '\0';
    return coup;
}


/* -----------------------------------------------------------------------
 * Hashing Zobrist
 *
 * Idée : on associe une clé 64 bits aléatoire à chaque (pièce, case).
 * Le hash de la position = XOR de toutes les clés actives.
 * Mise à jour incrémentale en O(1) à chaque coup (XOR auto-inverse).
 * ----------------------------------------------------------------------- */

void init_zobrist() {
    memset(table_transposition, 0, sizeof(table_transposition));
    srand(12345);  // seed fixe → parties reproductibles

    for (int type = 0; type < 12; type++)
        for (int case_idx = 0; case_idx < 64; case_idx++)
            zobrist_pieces[type][case_idx] = rand64();

    for (int i = 0; i < 4; i++)
        zobrist_roque[i] = rand64();

    zobrist_trait_blanc = rand64();
    for (int col = 0; col < 8; col++)
        zobrist_en_passant[col] = rand64();
}

// Calcul complet depuis zéro (utilisé seulement à l'init)
uint64_t calculer_hash(Etat* etat) {
    uint64_t hash = 0;

    for (int case_idx = 0; case_idx < 64; case_idx++) {
        int idx = indice_piece(etat->plateau[case_idx]);
        if (idx >= 0) hash ^= zobrist_pieces[idx][case_idx];
    }

    // Droits de roque et trait font partie de la position
    if (etat->roque_blanc_petit) hash ^= zobrist_roque[0];
    if (etat->roque_blanc_grand) hash ^= zobrist_roque[1];
    if (etat->roque_noir_petit)  hash ^= zobrist_roque[2];
    if (etat->roque_noir_grand)  hash ^= zobrist_roque[3];

    if (etat->trait == 0)        hash ^= zobrist_trait_blanc;
    if (etat->case_en_passant != -1) hash ^= zobrist_en_passant[COLONNE(etat->case_en_passant)];
    
    return hash;
}

/* -----------------------------------------------------------------------
 * Table de transposition
 * ----------------------------------------------------------------------- */

bool tt_chercher(uint64_t cle, int profondeur, int alpha, int beta, int* score_trouve, Coup* meilleur_coup){
    EntreeTT entree = table_transposition[cle % TAILLE_TT];

    if (entree.cle_zobrist == cle && entree.coup_depuis >= 0) {
        meilleur_coup->depuis = entree.coup_depuis;
        meilleur_coup->vers   = entree.coup_vers;
    }

    if (entree.cle_zobrist == cle && entree.profondeur >= profondeur) {
        if (entree.type_borne == EXACT)                              { *score_trouve = entree.score; return true; }
        if (entree.type_borne == BORNE_INF && entree.score >= beta)  { *score_trouve = entree.score; return true; }
        if (entree.type_borne == BORNE_SUP && entree.score <= alpha) { *score_trouve = entree.score; return true; }
    }
    return false;
}

void tt_stocker(uint64_t cle, int profondeur, int score, TypeBorne type_borne, Coup meilleur_coup){
    if (meilleur_coup.depuis < 0) {
        // Pas de coup à stocker, on peut éviter d'écraser une entrée avec un coup valide
        return;
    }
    int index      = cle % TAILLE_TT;
    EntreeTT* e    = &table_transposition[index];

    // Remplacement si vide, même position, ou analyse plus profonde
    if (e->cle_zobrist == 0 || e->cle_zobrist == cle || profondeur >= e->profondeur) {
        e->cle_zobrist = cle;
        e->profondeur  = profondeur;
        e->score       = score;
        e->type_borne  = type_borne;
        e->coup_depuis = meilleur_coup.depuis;
        e->coup_vers   = meilleur_coup.vers;
    }
}


/* -----------------------------------------------------------------------
 * Initialisation / chargement FEN
 * ----------------------------------------------------------------------- */

void initialiser_partie(Etat* etat) {
    char position_depart[64] = {
        'r','n','b','q','k','b','n','r',
        'p','p','p','p','p','p','p','p',
        '.','.','.','.','.','.','.','.',
        '.','.','.','.','.','.','.','.',
        '.','.','.','.','.','.','.','.',
        '.','.','.','.','.','.','.','.',
        'P','P','P','P','P','P','P','P',
        'R','N','B','Q','K','B','N','R'
    };

    for (int i = 0; i < 64; i++) etat->plateau[i] = position_depart[i];

    etat->trait             = 0;
    etat->roque_blanc_petit = etat->roque_blanc_grand = 1;
    etat->roque_noir_petit  = etat->roque_noir_grand  = 1;
    etat->pos_roi_blanc     = 60;  // e1
    etat->pos_roi_noir      = 4;   // e8
    etat->case_en_passant = -1; // Pas de case d'en passant au départ

    etat->score_materiel = 0;
    for (int i = 0; i < 64; i++)
        etat->score_materiel += valeur_piece(etat->plateau[i]);
    etat->hash = calculer_hash(etat);
}

void charger_fen(Etat* etat, char* fen) {
    for (int i = 0; i < 64; i++) etat->plateau[i] = '.';
    etat->roque_blanc_petit = etat->roque_blanc_grand = 0;
    etat->roque_noir_petit  = etat->roque_noir_grand  = 0;

    // 1. Pièces
    int case_idx = 0, pos = 0;
    while (fen[pos] && fen[pos] != ' ' && case_idx < 64) {
        if (fen[pos] >= '1' && fen[pos] <= '8')
            case_idx += fen[pos] - '0';
        else if (fen[pos] != '/')
            etat->plateau[case_idx++] = fen[pos];
        pos++;
    }

    // 2. Trait
    while (fen[pos] == ' ') pos++;
    etat->trait = (fen[pos] == 'w') ? 0 : 1;

    // 3. Droits de roque
    while (fen[pos] && fen[pos] != ' ') pos++;
    while (fen[pos] == ' ') pos++;
    while (fen[pos] && fen[pos] != ' ') {
        if (fen[pos] == 'K') etat->roque_blanc_petit = 1;
        if (fen[pos] == 'Q') etat->roque_blanc_grand = 1;
        if (fen[pos] == 'k') etat->roque_noir_petit  = 1;
        if (fen[pos] == 'q') etat->roque_noir_grand  = 1;
        pos++;
    }
    // --- Partie 4 : en passant (ex: "e3" ou "-") ---
    while (fen[pos] == ' ') pos++;
    etat->case_en_passant = -1;
    if (fen[pos] && fen[pos] != '-' && fen[pos] >= 'a' && fen[pos] <= 'h') {
        int col_ep   = fen[pos]     - 'a';
        int ligne_ep = '8' - fen[pos + 1];
        etat->case_en_passant = CASE(ligne_ep, col_ep);
    }

    // Recalcul des caches
    etat->pos_roi_blanc = etat->pos_roi_noir = -1;
    etat->score_materiel = 0;
    for (int case_i = 0; case_i < 64; case_i++) {
        if (etat->plateau[case_i] == 'K') etat->pos_roi_blanc = case_i;
        if (etat->plateau[case_i] == 'k') etat->pos_roi_noir  = case_i;
        etat->score_materiel += valeur_piece(etat->plateau[case_i]);
    }

    etat->hash = calculer_hash(etat);
}

void afficher_plateau(Etat* etat) {
    printf("  a b c d e f g h\n");
    for (int ligne = 0; ligne < 8; ligne++) {
        printf("%d ", 8 - ligne);
        for (int col = 0; col < 8; col++)
            printf("%c ", etat->plateau[ligne * 8 + col]);
        printf("%d\n", 8 - ligne);
    }
    printf("  a b c d e f g h\n");
}


/* -----------------------------------------------------------------------
 * Make / Unmake
 *
 * jouer_coup modifie l'état en place et retourne un Historique.
 * annuler_coup restaure l'état exactement (pas de copie du plateau entier).
 * Le hash Zobrist est mis à jour de façon incrémentale (XOR à chaque modif).
 * ----------------------------------------------------------------------- */

Historique jouer_coup(Etat* etat, Coup coup) {
    Historique hist;
    char piece_jouee = etat->plateau[coup.depuis];

    // Snapshot de tout ce qui ne peut pas être recalculé
    hist.piece_capturee          = etat->plateau[coup.vers];
    hist.roque_blanc_petit       = etat->roque_blanc_petit;
    hist.roque_blanc_grand       = etat->roque_blanc_grand;
    hist.roque_noir_petit        = etat->roque_noir_petit;
    hist.roque_noir_grand        = etat->roque_noir_grand;
    hist.pos_roi_blanc           = etat->pos_roi_blanc;
    hist.pos_roi_noir            = etat->pos_roi_noir;
    hist.score_materiel          = etat->score_materiel;
    hist.case_depart_tour_roque  = -1;
    hist.case_arrivee_tour_roque = -1;
    hist.piece_tour_roque        = VIDE;
    hist.hash                    = etat->hash;
    hist.case_en_passant_avant   = etat->case_en_passant; // Sauvegarde de la case d'en passant avant le coup
    hist.case_pion_cap_ep        = -1; // Initialisation de la case du pion capturé en passant (si applicable)


    uint64_t nouveau_hash = etat->hash;

    // Mise à jour incrémentale du hash (chaque XOR est auto-inverse)
    nouveau_hash ^= zobrist_trait_blanc;

    // Droits de roque AVANT modification
    if (etat->roque_blanc_petit) nouveau_hash ^= zobrist_roque[0];
    if (etat->roque_blanc_grand) nouveau_hash ^= zobrist_roque[1];
    if (etat->roque_noir_petit)  nouveau_hash ^= zobrist_roque[2];
    if (etat->roque_noir_grand)  nouveau_hash ^= zobrist_roque[3];
    if (etat->case_en_passant != -1) nouveau_hash ^= zobrist_en_passant[COLONNE(etat->case_en_passant)];
    // Enlever la pièce de sa case de départ
    nouveau_hash ^= zobrist_pieces[indice_piece(piece_jouee)][coup.depuis];

    // Capture
    if (hist.piece_capturee != VIDE) {
        int idx_capture = indice_piece(hist.piece_capturee);
        if (idx_capture >= 0) nouveau_hash ^= zobrist_pieces[idx_capture][coup.vers];
        etat->score_materiel -= valeur_piece(hist.piece_capturee);
    }


    if ((piece_jouee == 'P' || piece_jouee == 'p')
        && hist.piece_capturee == VIDE
        && coup.vers == etat->case_en_passant
        && COLONNE(coup.vers) != COLONNE(coup.depuis))
        {
        int pion_sq  = coup.vers + ((piece_jouee == 'P') ? 8 : -8);
        char pion_pris = etat->plateau[pion_sq];
        hist.case_pion_cap_ep = pion_sq;
        nouveau_hash ^= zobrist_pieces[indice_piece(pion_pris)][pion_sq];
        etat->score_materiel -= valeur_piece(pion_pris);
        etat->plateau[pion_sq] = VIDE;
    }

    // Poser la pièce à l'arrivée
    nouveau_hash ^= zobrist_pieces[indice_piece(piece_jouee)][coup.vers];

    char piece_finale = piece_jouee;
    if (coup.promotion) {
        piece_finale = (couleur_piece(piece_jouee) == 0)
                       ? majuscule(coup.promotion)
                       : minuscule(coup.promotion);
        nouveau_hash ^= zobrist_pieces[indice_piece(piece_jouee)][coup.vers];
        nouveau_hash ^= zobrist_pieces[indice_piece(piece_finale)][coup.vers];
        etat->score_materiel += valeur_piece(piece_finale) - valeur_piece(piece_jouee);
    }

    // Mise à jour des droits de roque si une pièce critique bouge
    if (piece_jouee == 'K') etat->roque_blanc_petit = etat->roque_blanc_grand = 0;
    if (piece_jouee == 'k') etat->roque_noir_petit  = etat->roque_noir_grand  = 0;
    if (piece_jouee == 'R') {
        if (coup.depuis == 63) etat->roque_blanc_petit = 0;
        if (coup.depuis == 56) etat->roque_blanc_grand = 0;
    }
    if (piece_jouee == 'r') {
        if (coup.depuis == 7)  etat->roque_noir_petit  = 0;
        if (coup.depuis == 0)  etat->roque_noir_grand  = 0;
    }

    // Roque : déplacer aussi la tour
    if (piece_jouee == 'K' && coup.depuis == 60 && abs(coup.vers - coup.depuis) == 2) {
        if (coup.vers == 62) { hist.case_depart_tour_roque = 63; hist.case_arrivee_tour_roque = 61; }
        else                 { hist.case_depart_tour_roque = 56; hist.case_arrivee_tour_roque = 59; }
    }
    if (piece_jouee == 'k' && coup.depuis == 4 && abs(coup.vers - coup.depuis) == 2) {
        if (coup.vers == 6)  { hist.case_depart_tour_roque = 7;  hist.case_arrivee_tour_roque = 5;  }
        else{ hist.case_depart_tour_roque = 0;  hist.case_arrivee_tour_roque = 3;  }
    }
    if (hist.case_depart_tour_roque != -1) {
        hist.piece_tour_roque = etat->plateau[hist.case_depart_tour_roque];
        nouveau_hash ^= zobrist_pieces[indice_piece(hist.piece_tour_roque)][hist.case_depart_tour_roque];
        nouveau_hash ^= zobrist_pieces[indice_piece(hist.piece_tour_roque)][hist.case_arrivee_tour_roque];
        etat->plateau[hist.case_arrivee_tour_roque] = hist.piece_tour_roque;
        etat->plateau[hist.case_depart_tour_roque]  = VIDE;
    }

    // Droits de roque APRÈS modification
    if (etat->roque_blanc_petit) nouveau_hash ^= zobrist_roque[0];
    if (etat->roque_blanc_grand) nouveau_hash ^= zobrist_roque[1];
    if (etat->roque_noir_petit)  nouveau_hash ^= zobrist_roque[2];
    if (etat->roque_noir_grand)  nouveau_hash ^= zobrist_roque[3];

    if (piece_jouee == 'K') etat->pos_roi_blanc = coup.vers;
    if (piece_jouee == 'k') etat->pos_roi_noir  = coup.vers;

    etat->plateau[coup.vers]   = piece_finale;
    etat->plateau[coup.depuis] = VIDE;

    etat->case_en_passant = -1;
    if ((piece_jouee == 'P' || piece_jouee == 'p') && abs(coup.vers - coup.depuis) == 16) {
        etat->case_en_passant = (coup.depuis + coup.vers) / 2;
        nouveau_hash ^= zobrist_en_passant[COLONNE(etat->case_en_passant)];
    }

    etat->hash   = nouveau_hash;
    etat->trait ^= 1;

    return hist;
}

void annuler_coup(Etat* etat, Coup coup, Historique hist) {
    char piece_depuis;
    if (coup.promotion)
        piece_depuis = est_majuscule(etat->plateau[coup.vers]) ? 'P' : 'p';
    else
        piece_depuis = etat->plateau[coup.vers];

    etat->plateau[coup.depuis] = piece_depuis;
    etat->plateau[coup.vers]   = hist.piece_capturee;

    if (hist.case_depart_tour_roque != -1) {
        etat->plateau[hist.case_depart_tour_roque]  = hist.piece_tour_roque;
        etat->plateau[hist.case_arrivee_tour_roque] = VIDE;
    }
    // Remettre le pion capturé en passant
    if (hist.case_pion_cap_ep >= 0) {
        char pion_restitue = (piece_depuis == 'P') ? 'p' : 'P';
        etat->plateau[hist.case_pion_cap_ep] = pion_restitue;
    }

    etat->roque_blanc_petit = hist.roque_blanc_petit;
    etat->roque_blanc_grand = hist.roque_blanc_grand;
    etat->roque_noir_petit  = hist.roque_noir_petit;
    etat->roque_noir_grand  = hist.roque_noir_grand;
    etat->pos_roi_blanc     = hist.pos_roi_blanc;
    etat->pos_roi_noir      = hist.pos_roi_noir;
    etat->score_materiel    = hist.score_materiel;
    etat->hash              = hist.hash;
    etat->trait            ^= 1;
    etat->case_en_passant = hist.case_en_passant_avant;
}


/* -----------------------------------------------------------------------
 * Détection d'attaque
 * ----------------------------------------------------------------------- */

// Retourne true si case_cible est attaquée par couleur_attaquant
bool case_attaquee(const Etat* etat, int case_cible, int couleur_attaquant) {
    int ligne_cible = LIGNE(case_cible);
    int col_cible   = COLONNE(case_cible);

    // Pions
    char pion    = (couleur_attaquant == 0) ? 'P' : 'p';
    int  dir_pion = (couleur_attaquant == 0) ? 1 : -1; // Direction depuis laquelle le pion attaque
    if (etat->plateau[CASE(ligne_cible + dir_pion, (((col_cible - 1) % 8) + 8) % 8)] == pion) return true;
    if (etat->plateau[CASE(ligne_cible + dir_pion, (((col_cible + 1) % 8) + 8) % 8)] == pion) return true;


    // Cavaliers
    char cavalier = (couleur_attaquant == 0) ? 'N' : 'n';
    int sauts_cavalier[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
    for (int i = 0; i < 8; i++) {
        int ligne_saut = ligne_cible + sauts_cavalier[i][0];
        int col_saut   = col_cible   + sauts_cavalier[i][1];
        if (ligne_saut >= 0 && ligne_saut < 8 && col_saut >= -8 && col_saut <16)
            if (etat->plateau[CASE(ligne_saut, ((col_saut % 8) + 8) % 8)] == cavalier) return true;
    }

    // Roi
    char roi = (couleur_attaquant == 0) ? 'K' : 'k';
    for (int dl = -1; dl <= 1; dl++) {
        for (int dc = -1; dc <= 1; dc++) {
            if (dl == 0 && dc == 0) continue;
            int l = ligne_cible + dl, c = col_cible + dc;
            if (l >= 0 && l < 8 && c >= -8 && c < 16)
                if (etat->plateau[CASE(l, ((c % 8) + 8) % 8)] == roi) return true;
        }
    }
    // Tours / Dames (lignes et colonnes)
    char tour = (couleur_attaquant == 0) ? 'R' : 'r';
    char dame = (couleur_attaquant == 0) ? 'Q' : 'q';
    int directions[4][2] = {{-1,0},{1,0},{0,-1},{0,1}}; // Haut, Bas, Gauche, Droite
    for (int d = 0; d < 4; d++) {
        int dl = directions[d][0], dc = directions[d][1];
        for (int pas = 1; pas < 8; pas++) {
            int l = ligne_cible + dl * pas;
            int c = col_cible + dc * pas;
            if (l < 0 || l >= 8 || c < -8 || c >= 16) break; // Sortie du plateau
            char piece_rencontree = etat->plateau[CASE(l, ((c % 8) + 8) % 8)];
            if (piece_rencontree != VIDE) {
                if (piece_rencontree == tour || piece_rencontree == dame) return true;
                break; // Bloqué par une pièce non attaquante
            }
        }
    }

    // Fous / Dames (diagonales)
    char fou = (couleur_attaquant == 0) ? 'B' : 'b';
    int directions_diagonale[4][2] = {{-1,-1},{-1,1},{1,-1},{1,1}}; // Haut-Gauche, Haut-Droite, Bas-Gauche, Bas-Droite
    for (int d = 0; d < 4; d++) {
        int dl = directions_diagonale[d][0], dc = directions_diagonale[d][1];
        for (int pas = 1; pas < 8; pas++) {
            int l = ligne_cible + dl * pas;
            int c = col_cible + dc * pas;
            if (l < 0 || l >= 8 || c < -8 || c >= 16) break; // Sortie du plateau
            char piece_rencontree = etat->plateau[CASE(l, ((c % 8) + 8) % 8)];
            if (piece_rencontree != VIDE) {
                if (piece_rencontree == fou || piece_rencontree == dame) return true;
                break; // Bloqué par une pièce non attaquante
            }
        }
    }
    return false;
}

bool roi_en_echec(Etat* etat, int couleur) {
    int pos_roi = (couleur == 0) ? etat->pos_roi_blanc : etat->pos_roi_noir;
    return pos_roi >= 0 && case_attaquee(etat, pos_roi, 1 - couleur);
}


/* -----------------------------------------------------------------------
 * Validation des coups
 * ----------------------------------------------------------------------- */


bool est_legal(Etat* etat, Coup coup) {
    
    if (coup.depuis < 0 || coup.depuis >= 64 || 
        coup.vers < 0   || coup.vers >= 64) return false;
    if (coup.depuis == coup.vers) return false;
    char piece = etat->plateau[coup.depuis];
    if (piece == VIDE || couleur_piece(piece) != etat->trait) return false;
    if (couleur_piece(etat->plateau[coup.vers]) == etat->trait) return false;

    
    int couleur = couleur_piece(piece);
    Historique hist = jouer_coup(etat, coup);
    bool ok = !roi_en_echec(etat, couleur);
    annuler_coup(etat, coup, hist);
    return ok;
}


/* -----------------------------------------------------------------------
 * Génération de coups
 * ----------------------------------------------------------------------- */

void generer_coups_pseudo_legaux(Etat* etat, ListeCoups* liste) {
    liste->nombre = 0;

    for (int case_dep = 0; case_dep < 64; case_dep++) {
        char piece_jouee = etat->plateau[case_dep];
        if (piece_jouee == VIDE || couleur_piece(piece_jouee) != etat->trait) continue;

        int ligne_dep  = LIGNE(case_dep);
        int col_dep   = COLONNE(case_dep);

        if (piece_jouee == 'P' || piece_jouee == 'p') {
            int couleur      = (piece_jouee == 'P') ? 0 : 1;
            int direction    = (piece_jouee == 'P') ? -1 : 1;
            int ligne_depart = (piece_jouee == 'P') ?  6 : 1;
            int ligne_arr    = ligne_dep + direction;

            // Avance simple (hors promotion)
            int col_arr = col_dep;
            int case_arr = case_dep + direction * 8;
            if (case_arr >= 0 && case_arr < 64 &&
                etat->plateau[case_arr] == VIDE && !(ligne_arr == 0 || ligne_arr == 7))
            {
                liste->coups[liste->nombre++] = (Coup){case_dep, case_arr, '\0'};
                // Double pas depuis la ligne de départ
                if (ligne_dep == ligne_depart) {
                    case_arr = case_dep + direction * 16;
                    if (etat->plateau[case_arr] == VIDE)
                        liste->coups[liste->nombre++] = (Coup){case_dep, case_arr, '\0'};
                }
            }

            // Captures (hors promotion)
            for (int sens_col = -1; sens_col <= 1; sens_col += 2) {
                col_arr = col_dep + sens_col;
                case_arr = CASE(ligne_arr, ((col_arr % 8) + 8) % 8);
                if (case_arr >= 0 && case_arr < 64 &&
                    etat->plateau[case_arr] != VIDE && couleur_piece(etat->plateau[case_arr]) != etat->trait && !(ligne_arr == 0 || ligne_arr == 7))
                {
                    liste->coups[liste->nombre++] = (Coup){case_dep, case_arr, '\0'};
                }
            }

            // Prise en passant
            if (etat->case_en_passant >= 0 && !(ligne_arr == 0 || ligne_arr == 7)) {
                for (int sens_col = -1; sens_col <= 1; sens_col += 2) {
                    col_arr = col_dep + sens_col;
                    case_arr = CASE(ligne_arr, ((col_arr % 8) + 8) % 8);
                    if (case_arr == etat->case_en_passant) {
                        liste->coups[liste->nombre++] = (Coup){case_dep, case_arr, '\0'};
                    }
                }
            }

            // Promotions (avance + capture)
            if (ligne_arr == 0 || ligne_arr == 7) {
                char promotions[4] = {'Q', 'R', 'B', 'N'};
                for (int i = 0; i < 4; i++) {
                    char piece_promo = (couleur == 0) ? promotions[i] : minuscule(promotions[i]);
                    case_arr = case_dep + direction * 8;
                    if (etat->plateau[case_arr] == VIDE) {
                        liste->coups[liste->nombre++] = (Coup){case_dep, case_arr, piece_promo};
                    }
                    for (int sens_col = -1; sens_col <= 1; sens_col += 2) {
                        int col_arr = col_dep + sens_col;
                        case_arr = CASE(ligne_arr, ((col_arr % 8) + 8) % 8);
                        if (case_arr >= 0 && case_arr < 64 &&
                            etat->plateau[case_arr] != VIDE && couleur_piece(etat->plateau[case_arr]) != etat->trait)
                        {
                            liste->coups[liste->nombre++] = (Coup){case_dep, case_arr, piece_promo};
                        }
                    }
                }
             }
        }
        if (piece_jouee == 'R' || piece_jouee == 'r'|| piece_jouee == 'Q' || piece_jouee == 'q') {
            int directions[2][2] = {{1,1},{-1,-1}};
            bool cases_visitees[64] = {0}; // Pour éviter les doublons de position
            for (int d = 0; d < 2; d++){
                for (int l = ligne_dep + directions[d][0]; l >= 0 && l < 8; l += directions[d][0]){
                    int case_arr = CASE(l , col_dep);
                    if (etat->plateau[case_arr] == VIDE || couleur_piece(etat->plateau[case_arr]) != etat->trait)
                        if (!cases_visitees[case_arr]) {
                            liste->coups[liste->nombre++] = (Coup){case_dep, case_arr, '\0'};
                            cases_visitees[case_arr] = true;
                        }
                    if (etat->plateau[case_arr] != VIDE) break; // Bloqué
                }
                for (int c = col_dep + directions[d][1]; c >= -7  && c < 16; c += directions[d][1]){
                    int case_arr = CASE(ligne_dep , ((c % 8) + 8) % 8);
                    if (etat->plateau[case_arr] == VIDE || couleur_piece(etat->plateau[case_arr]) != etat->trait)
                        if (!cases_visitees[case_arr]) {
                            liste->coups[liste->nombre++] = (Coup){case_dep, case_arr, '\0'};
                            cases_visitees[case_arr] = true;
                        }
                    if (etat->plateau[case_arr] != VIDE) break; // Bloqué
                }
            }
        }
        if (piece_jouee == 'N' || piece_jouee == 'n') {
            int sauts[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
            for (int i = 0; i < 8; i++) {
                int l = ligne_dep + sauts[i][0], c = col_dep + sauts[i][1];
                if (l < 0 || l > 7 ) continue;
                int case_arr = CASE(l, ((c % 8) + 8) % 8); // Gestion du wrapping horizontal
                if (etat->plateau[case_arr] == VIDE || couleur_piece(etat->plateau[case_arr]) != etat->trait)
                    liste->coups[liste->nombre++] = (Coup){case_dep, case_arr};
            }
        }

        if (piece_jouee == 'B' || piece_jouee == 'b'|| piece_jouee == 'Q' || piece_jouee == 'q') {
            bool cases_visitees[64] = {0}; // Pour éviter les doublons de position
            int directions[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
            for (int d = 0; d < 4; d++) {
                for (int l = ligne_dep + directions[d][0], c = col_dep + directions[d][1]; l >= 0 && l < 8 && c >= -7 && c < 16; l += directions[d][0], c += directions[d][1]) {
                    int case_arr = CASE(l, ((c % 8) + 8) % 8); // passage horizontal pour les bords
                    if (etat->plateau[case_arr] == VIDE || couleur_piece(etat->plateau[case_arr]) != etat->trait)
                        if (!cases_visitees[case_arr]) {
                            liste->coups[liste->nombre++] = (Coup){case_dep, case_arr,'\0'};
                            cases_visitees[case_arr] = true;
                        }
                    if (etat->plateau[case_arr] != VIDE) break;
                }
            }
        }
        else if (piece_jouee == 'K' || piece_jouee == 'k') {
            for (int dl = -1; dl <= 1; dl++) {
                for (int dc = -1; dc <= 1; dc++) {
                    if (dl == 0 && dc == 0) continue;
                    int l = ligne_dep + dl, c = col_dep + dc;
                    if (l < 0 || l > 7 ) continue;
                    int case_arr = CASE(l, ((c % 8) + 8) % 8);// Passage horizontal pour les bords
                    if (etat->plateau[case_arr] == VIDE || couleur_piece(etat->plateau[case_arr]) != etat->trait)
                        liste->coups[liste->nombre++] = (Coup){case_dep, case_arr,'\0'};
                }
            }
            // Roques
            if (piece_jouee == 'K' && case_dep == 60) {
                if (etat->roque_blanc_petit &&
                    etat->plateau[61] == VIDE && etat->plateau[62] == VIDE &&
                    !case_attaquee(etat, 60, 1) && !case_attaquee(etat, 61, 1) &&
                    !case_attaquee(etat, 62, 1) && !case_attaquee(etat, 63, 1))
                    liste->coups[liste->nombre++] = (Coup){60, 62, '\0'};
                if (etat->roque_blanc_grand &&
                    etat->plateau[59] == VIDE && etat->plateau[58] == VIDE && etat->plateau[57] == VIDE &&
                    !case_attaquee(etat, 60, 1) && !case_attaquee(etat, 59, 1) &&
                    !case_attaquee(etat, 58, 1)&& !case_attaquee(etat, 57, 1) && !case_attaquee(etat, 56, 1))
                    liste->coups[liste->nombre++] = (Coup){60, 58, '\0'};
            }
            if (piece_jouee == 'k' && case_dep == 4) {
                if (etat->roque_noir_petit &&
                    etat->plateau[5] == VIDE && etat->plateau[6] == VIDE &&
                    !case_attaquee(etat, 4, 0) && !case_attaquee(etat, 5, 0) &&
                    !case_attaquee(etat, 6, 0)&& !case_attaquee(etat, 7, 0))
                    liste->coups[liste->nombre++] = (Coup){4, 6, '\0'};
                if (etat->roque_noir_grand &&
                    etat->plateau[3] == VIDE && etat->plateau[2] == VIDE && etat->plateau[1] == VIDE &&
                    !case_attaquee(etat, 4, 0) && !case_attaquee(etat, 3, 0) &&
                    !case_attaquee(etat, 2, 0)&& !case_attaquee(etat, 1, 0) && !case_attaquee(etat, 0, 0))
                    liste->coups[liste->nombre++] = (Coup){4, 2, '\0'};
            }
        }
    }
}

void filtrer_coups_legaux(Etat* etat, ListeCoups* liste) {
    int nb = 0;
    for (int i = 0; i < liste->nombre; i++)
        if (est_legal(etat, liste->coups[i]))
            liste->coups[nb++] = liste->coups[i];
    liste->nombre = nb;
}


/* -----------------------------------------------------------------------
 * Tri des coups
 *
 * Ordre : coup TT > captures MVV-LVA > coups tueurs > historique
 * Un bon tri réduit considérablement l'arbre exploré.
 * ----------------------------------------------------------------------- */

int score_tri_coup(Etat* etat, Coup coup, int profondeur, InfoRecherche* info, Coup meilleur_tt)
{
    if (meilleur_tt.depuis == coup.depuis && meilleur_tt.vers == coup.vers)
        return 100000;

    char piece_capturee = etat->plateau[coup.vers];
    char piece_jouee    = etat->plateau[coup.depuis];

    if (piece_capturee != VIDE) {
        int val_victime   = abs(valeur_piece(piece_capturee));
        int val_attaquant = abs(valeur_piece(piece_jouee));
        return 10000 + val_victime * 10 - val_attaquant / 10;
    }

    if (profondeur < PROFONDEUR_MAX) {
        if (info->coups_tueurs[profondeur][0].depuis == coup.depuis &&
            info->coups_tueurs[profondeur][0].vers   == coup.vers) return 9000;
        if (info->coups_tueurs[profondeur][1].depuis == coup.depuis &&
            info->coups_tueurs[profondeur][1].vers   == coup.vers) return 8000;
    }

    return info->historique[coup.depuis][coup.vers];
}

// Tri par sélection (liste courte, allocation zéro)
void trier_coups(Etat* etat, ListeCoups* liste, int profondeur, InfoRecherche* info, Coup meilleur_tt)
{
    for (int i = 0; i < liste->nombre - 1; i++) {
        int best_idx   = i;
        int best_score = score_tri_coup(etat, liste->coups[i], profondeur, info, meilleur_tt);
        for (int j = i + 1; j < liste->nombre; j++) {
            int s = score_tri_coup(etat, liste->coups[j], profondeur, info, meilleur_tt);
            if (s > best_score) { best_score = s; best_idx = j; }
        }
        if (best_idx != i) {
            Coup tmp               = liste->coups[i];
            liste->coups[i]        = liste->coups[best_idx];
            liste->coups[best_idx] = tmp;
        }
    }
}


/* -----------------------------------------------------------------------
 * Évaluation statique
 * ----------------------------------------------------------------------- */


bool est_mat(Etat* etat) {
    if (!roi_en_echec(etat, etat->trait)) return false;
    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);
    filtrer_coups_legaux(etat, &liste);
    return liste.nombre == 0;
}

int valeur_phase(char piece) {
    if (piece == 'P' || piece == 'p') return 0;
    if (piece == 'N' || piece == 'n') return 1;
    if (piece == 'B' || piece == 'b') return 1;
    if (piece == 'R' || piece == 'r') return 2;
    if (piece == 'Q' || piece == 'q') return 4;
    return 0;
}

int phase_jeu(Etat* etat) {
    // 0 = ouverture/milieu, 256 = finale
    int materiel = 0;
    for (int i = 0; i < 64; i++) {
        char p = etat->plateau[i];
        if (p != VIDE)
            materiel += valeur_phase(p);
    }

    return (256 * (16 - materiel)) / 16;
}

int pst_score(char piece, int case_idx,int phase) {
    // Les noirs utilisent la table miroir (case ^= 56)
    int sq = (couleur_piece(piece) == 1) ? (case_idx ^ 56) : case_idx;
    int signe = (couleur_piece(piece) == 0) ? 1 : -1;
    if (piece == 'P' || piece == 'p') return signe * (PST_PION[sq]);
    if (piece == 'N' || piece == 'n') return signe * (PST_CAVALIER[sq]);
    if (piece == 'B' || piece == 'b') return signe * (PST_FOU[sq]);
    if (piece == 'R' || piece == 'r') return signe * (PST_TOUR[sq]);
    if (piece == 'Q' || piece == 'q') return signe * (PST_DAME[sq]);
    if (piece == 'K' || piece == 'k') return signe * ((PST_ROI_MILIEU[sq] * (256 - phase) + PST_ROI_FINALE[sq] * (phase))/256);

    return 0;
}

// Poids de mobilité par pièce (en centipions par coup disponible)
static const int POIDS_MOBILITE[] = {
    0,   // P — les pions ne comptent pas (leur mobilité = structure)
    4,   // N — cavalier très sensible à la mobilité
    3,   // B — fou idem
    2,   // R — tour moins critique
    1,   // Q — la dame a toujours des cases, peu discriminant
    0    // K — le roi ne compte pas
};

int mobilite_piece(const Etat* etat, int case_idx) {
    char piece = etat->plateau[case_idx];
    if (piece == VIDE) return 0;

    char type = minuscule(piece);
    int couleur = couleur_piece(piece);
    int mobilite = 0;
    int ligne = LIGNE(case_idx), col = COLONNE(case_idx);

    if (type == 'n') {
        int sauts[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
        for (int i = 0; i < 8; i++) {
            int l = ligne + sauts[i][0], c = col + sauts[i][1];
            if (l < 0 || l > 7 || c < 0 || c > 7) continue;
            if (couleur_piece(etat->plateau[CASE(l,c)]) != couleur) mobilite++;
        }
        return mobilite * POIDS_MOBILITE[1];
    }

    if (type == 'b') {
        int dirs[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
        for (int d = 0; d < 4; d++) {
            for (int l = ligne+dirs[d][0], c = col+dirs[d][1];
                 l >= 0 && l < 8 && c >= 0 && c < 8;
                 l += dirs[d][0], c += dirs[d][1]) {
                int ca = CASE(l, c);
                if (couleur_piece(etat->plateau[ca]) != couleur) mobilite++;
                if (etat->plateau[ca] != VIDE) break;
            }
        }
        return mobilite * POIDS_MOBILITE[2];
    }

    if (type == 'r') {
        int dirs[4][2] = {{0,1},{0,-1},{1,0},{-1,0}};
        for (int d = 0; d < 4; d++) {
            for (int l = ligne+dirs[d][0], c = col+dirs[d][1];
                 l >= 0 && l < 8 && c >= 0 && c < 8;
                 l += dirs[d][0], c += dirs[d][1]) {
                int ca = CASE(l, c);
                if (couleur_piece(etat->plateau[ca]) != couleur) mobilite++;
                if (etat->plateau[ca] != VIDE) break;
            }
        }
        return mobilite * POIDS_MOBILITE[3];
    }

    if (type == 'q') {
        int dirs[8][2] = {{0,1},{0,-1},{1,0},{-1,0},{1,1},{1,-1},{-1,1},{-1,-1}};
        for (int d = 0; d < 8; d++) {
            for (int l = ligne+dirs[d][0], c = col+dirs[d][1];
                 l >= 0 && l < 8 && c >= 0 && c < 8;
                 l += dirs[d][0], c += dirs[d][1]) {
                int ca = CASE(l, c);
                if (couleur_piece(etat->plateau[ca]) != couleur) mobilite++;
                if (etat->plateau[ca] != VIDE) break;
            }
        }
        return mobilite * POIDS_MOBILITE[4];
    }

    return 0;
}

int evaluer_mobilite(const Etat* etat) {
    int score = 0;
    for (int i = 0; i < 64; i++) {
        char piece = etat->plateau[i];
        if (piece == VIDE) continue;
        int m = mobilite_piece(etat, i);
        score += (couleur_piece(piece) == 0) ? m : -m;
    }
    return score;
}



// Score du point de vue du camp à jouer (convention Negamax)
int evaluer_position(Etat* etat) {
    int score = etat->score_materiel;

    int phase = phase_jeu(etat);
    //PST
    for (int i = 0; i < 64; i++) {
        char piece = etat->plateau[i];
        if (piece != VIDE)
            score += pst_score(piece, i,phase);
    }

    //Mobilité
    score += evaluer_mobilite(etat);



    if (roi_en_echec(etat, etat->trait))
        score += (etat->trait == 0) ? -50 : 50;

    return (etat->trait == 0) ? score : -score;
}


/* -----------------------------------------------------------------------
 * Negamax + alpha-bêta + Quiescence
 * ----------------------------------------------------------------------- */

int quiescence(Etat* etat, int alpha, int beta,int profondeur) {
    int score = evaluer_position(etat);

    if (profondeur <= 0) return score;

    if (score >= beta) return beta;
    if (score > alpha)  alpha = score;

    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);

    for (int i = 0; i < liste.nombre; i++) {
        Coup c = liste.coups[i];
        if (etat->plateau[c.vers] == VIDE && !c.promotion) continue;  // filtre avant de jouer

        if (!est_legal(etat, c)) continue;  // filtre après coup (expose le roi)
        int gain = valeur_piece(etat->plateau[c.vers]);

        Historique hist = jouer_coup(etat, c);
        
        int score_capture = -quiescence(etat, -beta, -alpha,profondeur-1);
        annuler_coup(etat, c, hist);

        if (score_capture >= beta) return beta;
        if (score_capture > alpha) alpha = score_capture;
    }

    return alpha;
}

int negamax(Etat* etat, int profondeur, int alpha, int beta, InfoRecherche* info) {
    uint64_t cle     = etat->hash;
    int alpha_initial = alpha;

    int score_cache;
    Coup coup_tt = {-1, -1};
    if (tt_chercher(cle, profondeur, alpha, beta, &score_cache, &coup_tt))
        return score_cache;

    if (profondeur == 0) return quiescence(etat, alpha, beta,12);

    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);

    if (liste.nombre == 0) {
        if (roi_en_echec(etat, etat->trait))
            return -20000 + (PROFONDEUR_MAX - profondeur);  // mat le plus rapide
        return 0;  // pat
    }

    int nb_legaux = 0;

    trier_coups(etat, &liste, profondeur, info, coup_tt);

    int meilleur_score = -INFINI;
    Coup meilleur_coup = {-1, -1, '\0'};

    bool en_echec = roi_en_echec(etat, etat->trait);

    //Null move pruning    
    
    bool est_endgame = (abs(etat->score_materiel) < 1300);
    if (!en_echec && !est_endgame && profondeur >= 3) {
        etat->trait ^= 1;
        etat->hash  ^= zobrist_trait_blanc;
        int ep_avant = etat->case_en_passant;
        if (ep_avant != -1) {
            etat->hash ^= zobrist_en_passant[COLONNE(ep_avant)];
            etat->case_en_passant = -1;
        }
        int R = (profondeur >= 6) ? 3 : 2;
        int score_null = -negamax(etat, profondeur - 1 - R, -beta, -beta + 1, info);
        etat->trait ^= 1;
        etat->hash  ^= zobrist_trait_blanc;
        etat->case_en_passant = ep_avant;
        if (ep_avant != -1)
            etat->hash ^= zobrist_en_passant[COLONNE(ep_avant)];
        if (score_null >= beta)
            return beta;
    }
    

    for (int i = 0; i < liste.nombre; i++) {
        Coup c         = liste.coups[i];
        bool est_capture = (etat->plateau[c.vers] != VIDE);
        bool est_promotion = (c.promotion != '\0');

        Historique hist = jouer_coup(etat, c);
        if (roi_en_echec(etat, etat->trait)) {
            annuler_coup(etat, c, hist);
            continue;
        }
        nb_legaux++;

        int reduction = 0;
        if (nb_legaux > 2
            && profondeur >= 2
            && !est_capture
            && !est_promotion
            && !en_echec)
        {
            reduction = LMR_TABLE[profondeur][nb_legaux];
            if (reduction < 1) reduction = 1;
            if (reduction > profondeur - 1) reduction = profondeur - 1;

            // Ajustements histoire
            int hist_score = info->historique[c.depuis][c.vers];
            if (hist_score >  2000) reduction--;   // bon coup historique → moins réduire
            if (hist_score < -2000) reduction++;   // mauvais coup historique → plus réduire
            if (reduction < 0) reduction = 0;
        }
            
        int score;
        if (reduction > 0){
            score = -negamax(etat, profondeur - 1 - reduction, -alpha - 1, -alpha, info);
            if (score > alpha)
                score = -negamax(etat, profondeur - 1, -beta, -alpha, info);
        } else {
            score = -negamax(etat, profondeur - 1, -beta, -alpha , info);
        }

        annuler_coup(etat, c, hist);

        if (score > meilleur_score) { meilleur_score = score; meilleur_coup = c; }
        if (score > alpha)            alpha = score;


        if (alpha >= beta) {
            // Coupure bêta : mémorise le coup tueur et l'historique
            if (profondeur < PROFONDEUR_MAX && hist.piece_capturee == VIDE) {
                if (!(info->coups_tueurs[profondeur][0].depuis == c.depuis &&
                      info->coups_tueurs[profondeur][0].vers   == c.vers)) {
                    info->coups_tueurs[profondeur][1] = info->coups_tueurs[profondeur][0];
                    info->coups_tueurs[profondeur][0] = c;
                }
            }
            info->historique[c.depuis][c.vers] += profondeur * profondeur;
            break;
        }
    }

    if (nb_legaux == 0) {
        if (roi_en_echec(etat, etat->trait))
            return -20000 + (PROFONDEUR_MAX - profondeur);
        return 0;
    }

    TypeBorne type_borne = (meilleur_score <= alpha_initial) ? BORNE_SUP
                         : (meilleur_score >= beta)          ? BORNE_INF : EXACT;
    tt_stocker(cle, profondeur, meilleur_score, type_borne, meilleur_coup);

    return meilleur_score;
}

Coup trouver_meilleur_coup(Etat* etat, int profondeur_max) {
    InfoRecherche info;
    for (int d = 0; d < PROFONDEUR_MAX; d++) {
        info.coups_tueurs[d][0].depuis = info.coups_tueurs[d][0].vers = -1;
        info.coups_tueurs[d][1].depuis = info.coups_tueurs[d][1].vers = -1;
    }
    for (int i = 0; i < 64; i++)
        for (int j = 0; j < 64; j++)
            info.historique[i][j] = 0;

    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);
    filtrer_coups_legaux(etat, &liste);
    if (liste.nombre == 0) return (Coup){-1, -1, '\0'};

    Coup meilleur = liste.coups[0];

    // Approfondissement itératif : le résultat de chaque profondeur
    // améliore le tri de la suivante via la TT
    for (int profondeur = 1; profondeur <= profondeur_max; profondeur++) {
        clock_t debut_ms = clock();

        Coup meilleur_iter  = liste.coups[0];
        int  meilleur_score = -INFINI;

        Coup coup_tt = {-1, -1};
        int  score_cache;
        tt_chercher(etat->hash, profondeur, -INFINI, INFINI, &score_cache, &coup_tt);
        trier_coups(etat, &liste, profondeur, &info, coup_tt);

        int alpha_root = -INFINI;

        for (int i = 0; i < liste.nombre; i++) {
            Coup c          = liste.coups[i];
            Historique hist = jouer_coup(etat, c);
            int score       = -negamax(etat, profondeur - 1, -INFINI, -alpha_root, &info);
            annuler_coup(etat, c, hist);
            if (score > meilleur_score) {
                meilleur_score = score;
                meilleur_iter  = c;
                alpha_root     = score;  // tighten the window as we find better moves
            }
        }

        clock_t fin_ms = clock();
        meilleur = meilleur_iter;
        long long millis = (long long)(fin_ms - debut_ms) * 1000 / CLOCKS_PER_SEC;

        char notation[6];
        printf("  profondeur %2d : %s  (%+d)",
               profondeur, coup_en_chaine(meilleur, notation), meilleur_score);
        printf("    temps: %lld ms\n", millis);

        if (meilleur_score >= 20000 - PROFONDEUR_MAX) {
            printf("  -> Mat detecte, arret de la recherche.\n");
            break;
        }
    }

    return meilleur;
}


/* -----------------------------------------------------------------------
 * Boucle de jeu (mode interactif)
 * ----------------------------------------------------------------------- */

void boucle_jeu(char* fen, int profondeur, int couleur_ia) {
    Etat etat;
    charger_fen(&etat, fen);

    printf("\n");
    afficher_plateau(&etat);

    while (true) {
        if (etat.trait == couleur_ia) {
            printf("\nTour de l'IA (%s)\n", couleur_ia == 0 ? "Blanc" : "Noir");
            Coup coup_ia = trouver_meilleur_coup(&etat, profondeur);

            if (coup_ia.depuis == -1) {
                printf(roi_en_echec(&etat, etat.trait) ?
                       "Echec et mat! %s gagne.\n" : "Match nul par pat!\n",
                       couleur_ia == 0 ? "Noir" : "Blanc");
                break;
            }

            char notation[6];
            printf("L'IA joue: %s\n\n", coup_en_chaine(coup_ia, notation));
            jouer_coup(&etat, coup_ia);
            afficher_plateau(&etat);
        } else {
            printf("\nTour du joueur (%s). Entrez votre coup (ex: e2e4): ",
                   couleur_ia == 0 ? "Noir" : "Blanc");

            ListeCoups l;
            generer_coups_pseudo_legaux(&etat, &l);
        
            for (int i = 0; i < l.nombre; i++) {
                Etat copie = etat;                          // work on a copy
                int couleur = couleur_piece(copie.plateau[l.coups[i].depuis]);
                Historique hist = jouer_coup(&copie, l.coups[i]);
                if (roi_en_echec(&copie, couleur)) continue; // illegal, skip
                char notation[6];
                printf("  %s\n", coup_en_chaine(l.coups[i], notation));
                // copie is discarded — original etat is untouched
            }

            char saisie[6];
            if (scanf("%5s", saisie) != 1) break;

            Coup coup_joueur = chaine_en_coup(saisie);
            if (!est_legal(&etat, coup_joueur)) {
                printf("Coup invalide!\n");
                continue;
            }

            jouer_coup(&etat, coup_joueur);
            printf("\n");
            afficher_plateau(&etat);
        }

        if (est_mat(&etat)) {
            printf("\nEchec et mat! %s gagne.\n", etat.trait == 0 ? "Noir" : "Blanc");
            break;
        }
    }
}

void resoudre_probleme(char* fen, int profondeur) {
    Etat etat;
    charger_fen(&etat, fen);

    afficher_plateau(&etat);
    printf("\nTrait aux %s\n", etat.trait == 0 ? "blancs" : "noirs");
    printf("Recherche a profondeur %d...\n", profondeur);

    Coup solution = trouver_meilleur_coup(&etat, profondeur);

    if (solution.depuis == -1) { printf("\nAucun coup trouve!\n"); return; }

    char notation[6];
    printf("\nSolution: %s\n", coup_en_chaine(solution, notation));
    jouer_coup(&etat, solution);
    printf("\nApres le coup:\n");
    afficher_plateau(&etat);
}


/* -----------------------------------------------------------------------
 * Protocole UCI
 * ----------------------------------------------------------------------- */

static Etat      g_etat;
static bool      g_arreter   = false;
static long long g_debut_ms  = 0;
static long long g_limite_ms = 0;
static long long g_noeuds    = 0;

long long temps_ms_actuel() {
    LARGE_INTEGER frequence, compteur;
    QueryPerformanceFrequency(&frequence);
    QueryPerformanceCounter(&compteur);
    return (long long)(compteur.QuadPart * 1000 / frequence.QuadPart);
}

int quiescence_uci(Etat* etat, int alpha, int beta,int profondeur) {
    // Hard stop — respect the UCI time limit
    if (g_arreter) return 0;
    g_noeuds++;
    if ((g_noeuds & 1023) == 0) {
        if (g_limite_ms > 0 && temps_ms_actuel() - g_debut_ms >= g_limite_ms)
            g_arreter = true;
    }
    if (g_arreter) return 0;

    int score = evaluer_position(etat);

    if (profondeur <= 0) return score;

    if (score >= beta) return beta;
    if (score > alpha)  alpha = score;

    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);
    

    for (int i = 0; i < liste.nombre; i++) {
        if (g_arreter) break;          // <-- also check mid-loop
        Coup c = liste.coups[i];
        if (etat->plateau[c.vers] == VIDE && !c.promotion) continue;

        int couleur = couleur_piece(etat->plateau[c.depuis]);
        int gain = valeur_piece(etat->plateau[c.vers]);
        if (score + gain + 100 < alpha) continue;  // élagage gain insuffisant
        Historique hist = jouer_coup(etat, c);
        if (roi_en_echec(etat, couleur)) {
            annuler_coup(etat, c, hist);
            continue;  // coup illégal (échec au roi), ignore
        }
        int score_capture = -quiescence_uci(etat, -beta, -alpha,profondeur-1);
        annuler_coup(etat, c, hist);

        if (score_capture >= beta) return beta;
        if (score_capture > alpha) alpha = score_capture;
    }

    return alpha;
}

int negamax_uci(Etat* etat, int profondeur, int alpha, int beta, InfoRecherche* info) {
    g_noeuds++;
    if ((g_noeuds & 1023) == 0) {
        if (g_limite_ms > 0 && temps_ms_actuel() - g_debut_ms >= g_limite_ms)
            g_arreter = true;
    }
    if (g_arreter) return 0;

    uint64_t cle      = etat->hash;
    int alpha_initial = alpha;

    int score_cache;
    Coup coup_tt = {-1, -1};
    if (tt_chercher(cle, profondeur, alpha, beta, &score_cache, &coup_tt))
        return score_cache;

    if (profondeur == 0) return quiescence_uci(etat, alpha, beta,12);

    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);

    if (liste.nombre == 0) {
        if (roi_en_echec(etat, etat->trait))
            return -20000 + (PROFONDEUR_MAX - profondeur);
        return 0;
    }
    int nb_legaux = 0;

    trier_coups(etat, &liste, profondeur, info, coup_tt);

    int meilleur_score = -INFINI;
    Coup meilleur_coup = {-1, -1, '\0'};

    bool en_echec = roi_en_echec(etat, etat->trait);

    bool est_endgame = (abs(etat->score_materiel) < 1300);
    if (!en_echec && !est_endgame && profondeur >= 3 && !g_arreter) {
        etat->trait ^= 1;
        etat->hash  ^= zobrist_trait_blanc;
        int ep_avant = etat->case_en_passant;
        if (ep_avant != -1) {
            etat->hash ^= zobrist_en_passant[COLONNE(ep_avant)];
            etat->case_en_passant = -1;
        }
        int R = (profondeur >= 6) ? 3 : 2;
        int score_null = -negamax_uci(etat, profondeur - 1 - R, -beta, -beta + 1, info);
        etat->trait ^= 1;
        etat->hash  ^= zobrist_trait_blanc;
        etat->case_en_passant = ep_avant;
        if (ep_avant != -1)
            etat->hash ^= zobrist_en_passant[COLONNE(ep_avant)];
        if (!g_arreter && score_null >= beta)
            return beta;
    }

    for (int i = 0; i < liste.nombre; i++) {
        if (g_arreter) break;
        Coup c          = liste.coups[i];
        bool est_capture = (etat->plateau[c.vers] != VIDE);
        bool est_promotion = (c.promotion != '\0');

        int couleur = couleur_piece(etat->plateau[c.depuis]);
        Historique hist = jouer_coup(etat, c);
        if (roi_en_echec(etat, couleur)) {
            annuler_coup(etat, c, hist);
            continue;  // coup illégal (échec au roi), ignore
        }
        nb_legaux++;

        int reduction = 0;
        if (nb_legaux > 2
            && profondeur >= 2
            && !est_capture
            && !est_promotion
            && !en_echec)
        {
            reduction = LMR_TABLE[profondeur][nb_legaux];
            if (reduction < 1) reduction = 1;
            if (reduction > profondeur - 1) reduction = profondeur - 1;

            // Ajustements histoire
            int hist_score = info->historique[c.depuis][c.vers];
            if (hist_score >  2000) reduction--;   // bon coup historique → moins réduire
            if (hist_score < -2000) reduction++;   // mauvais coup historique → plus réduire
            if (reduction < 0) reduction = 0;
        }

        int score;
        if (reduction > 0){
            score = -negamax_uci(etat, profondeur - 1 - reduction, -alpha - 1, -alpha, info);
            if (!g_arreter && score > alpha)
                score = -negamax_uci(etat, profondeur - 1, -beta, -alpha, info);
        } else {
            score = -negamax_uci(etat, profondeur - 1, -beta, -alpha , info);
        }

        annuler_coup(etat, c, hist);

        if (score > meilleur_score) { meilleur_score = score; meilleur_coup = c; }
        if (score > alpha)            alpha = score;
        if (alpha >= beta) {
            if ( hist.piece_capturee == VIDE) {
                if (!(info->coups_tueurs[profondeur][0].depuis == c.depuis &&
                      info->coups_tueurs[profondeur][0].vers   == c.vers)) {
                    info->coups_tueurs[profondeur][1] = info->coups_tueurs[profondeur][0];
                    info->coups_tueurs[profondeur][0] = c;
                }
            }
            info->historique[c.depuis][c.vers] += profondeur * profondeur;
            break;
        }
    }
    if (nb_legaux == 0) {
            if (roi_en_echec(etat, etat->trait))
                return -20000 + (PROFONDEUR_MAX - profondeur);
            return 0;
        }   
    
    TypeBorne type_borne = (meilleur_score <= alpha_initial) ? BORNE_SUP
                         : (meilleur_score >= beta)          ? BORNE_INF : EXACT;
    if (!g_arreter)
        tt_stocker(cle, profondeur, meilleur_score, type_borne, meilleur_coup);

    
    return meilleur_score;
}

Coup uci_recherche(int profondeur_max, long long limite_ms) {
    InfoRecherche info;
    for (int d = 0; d < PROFONDEUR_MAX; d++)
        info.coups_tueurs[d][0] = info.coups_tueurs[d][1] = (Coup){-1, -1, '\0'};
    memset(info.historique, 0, sizeof(info.historique));

    g_debut_ms  = temps_ms_actuel();
    g_limite_ms = limite_ms;
    g_noeuds    = 0;
    g_arreter   = false;

    ListeCoups liste;
    generer_coups_pseudo_legaux(&g_etat, &liste);
    filtrer_coups_legaux(&g_etat, &liste);
    if (liste.nombre == 0) return (Coup){-1, -1, '\0'};

    Coup meilleur = liste.coups[0];

    for (int prof = 1; prof <= profondeur_max && !g_arreter; prof++) {

        // Ne commence pas une nouvelle profondeur si 60% du budget est déjà consommé
        if (limite_ms > 0 && temps_ms_actuel() - g_debut_ms > limite_ms * 60 / 100)
            break;

        int meilleur_score = -INFINI;
        Coup meilleur_iter = liste.coups[0];

        for (int i = 0; i < liste.nombre && !g_arreter; i++) {
            Coup c          = liste.coups[i];
            Historique hist = jouer_coup(&g_etat, c);
            int score       = -negamax_uci(&g_etat, prof - 1, -INFINI, INFINI, &info);
            annuler_coup(&g_etat, c, hist);
            if (!g_arreter && score > meilleur_score) {
                meilleur_score = score;
                meilleur_iter  = c;
            }
        }

        if (!g_arreter) {
            meilleur = meilleur_iter;
            long long elapsed = temps_ms_actuel() - g_debut_ms;
            long long nps     = elapsed > 0 ? g_noeuds * 1000 / elapsed : 0;
            char pv[6];
            if (abs(meilleur_score) >= 19000) {
                int coups_mat = (20000 - abs(meilleur_score) + 1) / 2;
                printf("info depth %d score mate %d nodes %lld time %lld nps %lld pv %s\n",
                       prof, meilleur_score > 0 ? coups_mat : -coups_mat,
                       g_noeuds, elapsed, nps, coup_en_chaine(meilleur, pv));
            } else {
                printf("info depth %d score cp %d nodes %lld time %lld nps %lld pv %s\n",
                       prof, meilleur_score,
                       g_noeuds, elapsed, nps, coup_en_chaine(meilleur, pv));
            }
            fflush(stdout);
        }
    }
    return meilleur;
}


void handle_uci() {
    printf("id name JP 1.0\n");
    printf("id author JP\n");
    printf("option name Hash type spin default 64 min 1 max 1024\n");
    printf("uciok\n");
    fflush(stdout);
}

void handle_isready() {
    init_zobrist();
    printf("readyok\n");
    fflush(stdout);
}

void handle_ucinewgame() {
    initialiser_partie(&g_etat);
    memset(table_transposition, 0, sizeof(table_transposition));
}

void handle_position(const char* line) {
    const char* ptr = line + 9;

    if (strncmp(ptr, "startpos", 8) == 0) {
        initialiser_partie(&g_etat);
        ptr += 8;
    } else if (strncmp(ptr, "fen", 3) == 0) {
        ptr += 4;
        const char* moves_ptr = strstr(ptr, " moves");
        if (moves_ptr) {
            char fen_buf[128];
            int len = (int)(moves_ptr - ptr);
            if (len >= 128) len = 127;
            strncpy(fen_buf, ptr, len);
            fen_buf[len] = '\0';
            charger_fen(&g_etat, fen_buf);
            ptr = moves_ptr;
        } else {
            char fen_buf[128];
            strncpy(fen_buf, ptr, 127);
            fen_buf[127] = '\0';
            charger_fen(&g_etat, fen_buf);
            return;
        }
    }

    const char* mv_ptr = strstr(ptr, "moves");
    if (mv_ptr) {
        mv_ptr += 5;
        while (*mv_ptr == ' ') mv_ptr++;
        char mv[6];
        while (sscanf(mv_ptr, "%5s", mv) == 1) {
            Coup c = chaine_en_coup(mv);
            Historique hist;
            // On joue sans vérifier la légalité pour rester synchronisé
            // même si le coup vient d'un plateau cylindrique
            if (est_legal(&g_etat, c))
                jouer_coup(&g_etat, c);
            else {
                // Coup illégal en classique (probablement un coup wrap) :
                // on l'applique de force pour maintenir la synchronisation
                jouer_coup(&g_etat, c);
            }
            mv_ptr += strlen(mv);
            while (*mv_ptr == ' ') mv_ptr++;
        }
    }
}

void handle_go(const char* line) {
    int wtime = -1, btime = -1, winc = 0, binc = 0;
    int movetime = -1, depth = 6, movestogo = 30;
    bool infinite = false;

    const char* tok;
    if (strstr(line, "infinite"))          infinite  = true;
    if ((tok = strstr(line, "depth")))     depth     = atoi(tok + 6);
    if ((tok = strstr(line, "movetime")))  movetime  = atoi(tok + 9);
    if ((tok = strstr(line, "wtime")))     wtime     = atoi(tok + 6);
    if ((tok = strstr(line, "btime")))     btime     = atoi(tok + 6);
    if ((tok = strstr(line, "winc")))      winc      = atoi(tok + 5);
    if ((tok = strstr(line, "binc")))      binc      = atoi(tok + 5);
    if ((tok = strstr(line, "movestogo"))) movestogo = atoi(tok + 10);

    long long limite_ms = 0;

    if (infinite) {
        limite_ms = 0;
        depth     = PROFONDEUR_MAX;
    } else if (movetime > 0) {
        limite_ms = movetime - 50;  // 50ms de marge pour l'overhead
        depth     = PROFONDEUR_MAX;
    } else {
        int temps_restant = (g_etat.trait == 0) ? wtime : btime;
        int increment     = (g_etat.trait == 0) ? winc  : binc;

        if (temps_restant > 0) {
            long long budget = temps_restant / (movestogo + 2) + increment / 2;
            if (budget < 50)                budget = 50;
            if (budget > temps_restant / 3) budget = temps_restant / 3;
            limite_ms = budget;
        } else {
            limite_ms = 3000;
        }
        depth = PROFONDEUR_MAX;
    }

    Coup meilleur = uci_recherche(depth, limite_ms);

    if (meilleur.depuis == -1) {
        printf("bestmove 0000\n");
    } else {
        char buf[6];
        printf("bestmove %s\n", coup_en_chaine(meilleur, buf));
    }
    fflush(stdout);
}

void handle_stop() {
    g_arreter = true;
}

void uci_loop() {
    char line[4096];
    setbuf(stdout, NULL);
    setbuf(stdin,  NULL);

    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\n")] = 0;

        if      (strcmp(line, "uci")          == 0) handle_uci();
        else if (strcmp(line, "isready")       == 0) handle_isready();
        else if (strcmp(line, "ucinewgame")    == 0) handle_ucinewgame();
        else if (strncmp(line, "position", 8) == 0) handle_position(line);
        else if (strncmp(line, "go", 2)        == 0) handle_go(line);
        else if (strcmp(line, "stop")          == 0) handle_stop();
        else if (strcmp(line, "quit")          == 0) break;
        else if (strncmp(line, "ismate", 6) == 0) {
            // Répond "mate 1" ou "mate 0"
            ListeCoups liste;
            generer_coups_pseudo_legaux(&g_etat, &liste);
            filtrer_coups_legaux(&g_etat, &liste);
            bool en_echec = roi_en_echec(&g_etat, g_etat.trait);
            if (liste.nombre == 0 && en_echec)
                printf("mate 1\n");
            else if (liste.nombre == 0)
                printf("mate 0\n");  // pat
            else
                printf("mate -1\n"); // partie continue
            fflush(stdout);
        }
        else if (strncmp(line, "islegal ", 8) == 0) {   
            // Vérifie si un coup est légal selon les règles cylindriques
            // "islegal e2e4" → "legal 1" ou "legal 0"
            Coup c = chaine_en_coup(line + 8);
            printf("legal %d\n", est_legal(&g_etat, c) ? 1 : 0);
            fflush(stdout);
        }
    }
}

// ======================================================================================================================================
// PERFT — Comptage de nœuds légaux (test de génération de coups)
// ======================================================================================================================================

// Compte récursivement le nombre de positions légales à exactement `profondeur` demi-coups.
// Sert à valider la génération de coups : les valeurs de référence sont connues pour chaque position.
uint64_t perft(Etat* etat, int profondeur) {
    if (profondeur == 0) return 1;

    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);

    uint64_t noeuds = 0;
    for (int i = 0; i < liste.nombre; i++) {
        int couleur = etat->trait;
        Historique hist = jouer_coup(etat, liste.coups[i]);
        if (!roi_en_echec(etat, couleur)) {
            noeuds += perft(etat, profondeur - 1);
        }
        annuler_coup(etat, liste.coups[i], hist);
    }
    return noeuds;
}

// Affiche, pour chaque profondeur de 1 à `profondeur_max` :
//   - le nombre de coups légaux à la racine (profondeur 1)
//   - le nombre total de nœuds explorés
//   - le temps écoulé
void perft_divise(char* fen, int profondeur_max) {
    Etat etat;
    charger_fen(&etat, fen);

    afficher_plateau(&etat);
    printf("\nPerft — trait aux %s\n", etat.trait == 0 ? "blancs" : "noirs");
    printf("%-10s %-20s %-15s %s\n", "Prof.", "Noeuds", "Coups racine", "Temps");
    printf("------------------------------------------------------------\n");

    // Coups légaux à la racine (identiques pour toutes les profondeurs)
    ListeCoups racine;
    generer_coups_pseudo_legaux(&etat, &racine);
    filtrer_coups_legaux(&etat, &racine);
    int coups_racine = racine.nombre;

    for (int d = 1; d <= profondeur_max; d++) {
        clock_t debut = clock();
        uint64_t noeuds = perft(&etat, d);
        clock_t fin = clock();

        long long millis = (long long)(fin - debut) * 1000 / CLOCKS_PER_SEC;
        printf("  %-8d %-20llu %-15d %lld ms\n", d, noeuds, coups_racine, millis);
    }
    printf("------------------------------------------------------------\n");
}

/* -----------------------------------------------------------------------
 * main
 * ----------------------------------------------------------------------- */
// 
/*
int main() {
    init_zobrist();

    // Exemple : perft depuis la position de départ standard
    // perft_divise("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 1 1", 6);

    // Ou la partie normale :
    boucle_jeu("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 9, 1);
    return 0;
}
//*/

//*
int main() {
    // Print hash of initial position to verify consistency
    init_zobrist();
    uci_loop();
    return 0;
}
//*/

// Kasparov vs Deep Blue, 1997, Game 1 : 6rk/1p3p1p/2n2q2/1NQp1p2/8/PP5P/5PP1/2R3K1 b - - 2 27 derniere position egale
// 4 knights game : r1bqkb1r/pppp1ppp/2n2n2/4p3/4P3/2N2N2/PPPP1PPP/R1BQKB1R w KQkq - 0 1
// Final : R7/P5k1/8/8/5P2/8/r7/6K1 w - - 0 1


/*
.\cutechess-cli.exe `
  -engine cmd=.\jp_engine.exe name=MyEngine proto=uci `
  -engine cmd=.\stockfish.exe name=SF1320 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1320 `
  -engine cmd=.\stockfish.exe name=SF1340 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1340 `
  -engine cmd=.\stockfish.exe name=SF1360 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1360 `
  -engine cmd=.\stockfish.exe name=SF1380 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1380 `
  -engine cmd=.\stockfish.exe name=SF1400 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1400 `
  -engine cmd=.\stockfish.exe name=SF1420 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1420 `
  -engine cmd=.\stockfish.exe name=SF1440 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1440 `
  -engine cmd=.\stockfish.exe name=SF1460 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1460 `
  -tournament gauntlet `
  -games 50 `
  -rounds 2 `
  -each tc=10+0.05 `
  -pgnout results.pgn `
  -concurrency 8
*/

/*
.\cutechess-cli.exe `
  -engine cmd=.\jp_engine.exe name=MyEngine proto=uci `
  -engine cmd=.\stockfish.exe name=SF1500 proto=uci option.UCI_LimitStrength=true option.UCI_Elo=1500 `
  -tournament gauntlet `
  -games 50 `
  -rounds 6 `
  -each tc=10+0.05 `
  -pgnout results.pgn `
  -concurrency 8
*/

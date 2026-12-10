#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <windows.h>   // QueryPerformanceCounter (wall clock)


/* -----------------------------------------------------------------------
 * Constantes
 * ----------------------------------------------------------------------- */

#define VIDE           '.'
#define INFINI         1000000
#define PROFONDEUR_MAX 100
#define MAX_COUPS      256

#define CASE(ligne, col)  ((ligne) * 8 + (col))
#define LIGNE(index)      ((index) / 8)
#define COLONNE(index)    ((index) % 8)

int PST_PION[64] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
    5, 5, 10, 25, 25, 10, 5, 5,
    0, 0, 0, 20, 20, 0, 0, 0,
    5, -5, -10, 0, 0, -10, -5, 5,
    5, 10, 10, -20, -20, 10, 10, 5,
    0, 0, 0, 0, 0, 0, 0, 0
};

int PST_CAVALIER[64] = {
    -50, -40, -30, -30, -30, -30, -40, -50,
    -40, -20, 0, 0, 0, 0, -20, -40,
    -30, 0, 10, 15, 15, 10, 0, -30,
    -30, 5, 15, 20, 20, 15, 5, -30,
    -30, 0, 15, 20, 20, 15, 0, -30,
    -30, 5, 10, 15, 15, 10, 5, -30,
    -40, -20, 0, 5, 5, 0, -20, -40,
    -50,-40,-30,-30,-30,-30,-40,-50
};

int PST_FOU[64] = {
    -20, -10, -10, -10, -10, -10, -10, -20,
    -10, 0, 0, 0, 0, 0, 0, -10,
    -10, 0, 5, 10, 10, 5, 0, -10,
    -10, 5, 5, 10, 10, 5, 5, -10,
    -10, 0, 10, 10, 10, 10, 0, -10,
    -10, 5, 5, 5, 5, 5, 5, -10,
    -10, 5, 0, 0, 0, 0, 5,-10,
    -20,-10,-10,-10,-10,-10,-10,-20
};

int PST_TOUR[64] = {
    0, 0, 0, 0, 0, 0, 0, 0,
    5, 10, 10, 10, 10, 10, 10, 5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    -5, 0, 0, 0, 0, 0, 0, -5,
    0, 0, 0, 5, 5, 0, 0, 0
};

int PST_DAME[64] = {
    -20, -10, -10, -5, -5, -10, -10, -20,
    -10, 0, 0, 0, 0, 0, 0, -10,
    -10, 0, 5, 5, 5, 5, 0, -10,
    -5, 0, 5, 5, 5, 5, 0, -5,
    0, 0, 5, 5, 5, 5, 0,-10,
    -10, 5, 5, 5, 5, 5, 0,-10,
    -10, 0, 5, 0, 0, 0, 0,-10,
    -20,-10,-10,-5,-5,-10,-10,-20
};

int PST_ROI_MILIEU[64] = {
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -30, -40, -40, -50, -50, -40, -40, -30,
    -20, -30, -30, -40, -40, -30, -30, -20,
    -10, -20, -20, -20, -20, -20, -20, -10,
    20, 20, 0, 0, 0, 0, 20, 20,
    20, 30, 10, 0, 0, 10, 30, 20
};

int PST_ROI_FINALE[64] = {
    -50, -40, -30, -20, -20, -30, -40, -50,
    -30, -20, -10, 0, 0, -10, -20, -30,
    -30, -10, 20, 30, 30, 20, -10, -30,
    -30, -10, 30, 40, 40, 30, -10, -30,
    -30, -10, 30, 40, 40, 30, -10, -30,
    -30, -10, 20, 30, 30, 20, -10, -30,
    -30, -30, 0, 0, 0, 0, -30, -30,
    -50, -30, -30, -30, -30, -30, -30, -50
};

/* -----------------------------------------------------------------------
 * Structures
 * ----------------------------------------------------------------------- */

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
    int  case_en_passant_avant;
    int  case_pion_cap_ep;
} Historique;

typedef struct {
    char plateau[64];
    int  trait;
    int  roque_blanc_petit;
    int  roque_blanc_grand;
    int  roque_noir_petit;
    int  roque_noir_grand;
    int  pos_roi_blanc;
    int  pos_roi_noir;
    int  score_materiel;
    int  case_en_passant;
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

// (aucune table de transposition)


/* -----------------------------------------------------------------------
 * Utilitaires basiques
 * ----------------------------------------------------------------------- */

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

int couleur_piece(char piece) {
    if (piece >= 'A' && piece <= 'Z') return 0;
    if (piece >= 'a' && piece <= 'z') return 1;
    return -1;
}

int valeur_piece(char piece) {
    switch(piece) {
        case 'P': return  100;  case 'N': return  320;  case 'B': return  330;
        case 'R': return  500;  case 'Q': return  900;  case 'K': return  20000;
        case 'p': return -100;  case 'n': return -320;  case 'b': return -330;
        case 'r': return -500;  case 'q': return -900;  case 'k': return -20000;
        default:  return 0;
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
    etat->pos_roi_blanc     = 60;
    etat->pos_roi_noir      = 4;
    etat->case_en_passant   = -1;

    etat->score_materiel = 0;
    for (int i = 0; i < 64; i++)
        etat->score_materiel += valeur_piece(etat->plateau[i]);
}

void charger_fen(Etat* etat, char* fen) {
    for (int i = 0; i < 64; i++) etat->plateau[i] = '.';
    etat->roque_blanc_petit = etat->roque_blanc_grand = 0;
    etat->roque_noir_petit  = etat->roque_noir_grand  = 0;

    int case_idx = 0, pos = 0;
    while (fen[pos] && fen[pos] != ' ' && case_idx < 64) {
        if (fen[pos] >= '1' && fen[pos] <= '8')
            case_idx += fen[pos] - '0';
        else if (fen[pos] != '/')
            etat->plateau[case_idx++] = fen[pos];
        pos++;
    }

    while (fen[pos] == ' ') pos++;
    etat->trait = (fen[pos] == 'w') ? 0 : 1;

    while (fen[pos] && fen[pos] != ' ') pos++;
    while (fen[pos] == ' ') pos++;
    while (fen[pos] && fen[pos] != ' ') {
        if (fen[pos] == 'K') etat->roque_blanc_petit = 1;
        if (fen[pos] == 'Q') etat->roque_blanc_grand = 1;
        if (fen[pos] == 'k') etat->roque_noir_petit  = 1;
        if (fen[pos] == 'q') etat->roque_noir_grand  = 1;
        pos++;
    }

    while (fen[pos] == ' ') pos++;
    etat->case_en_passant = -1;
    if (fen[pos] && fen[pos] != '-' && fen[pos] >= 'a' && fen[pos] <= 'h') {
        int col_ep   = fen[pos]     - 'a';
        int ligne_ep = '8' - fen[pos + 1];
        etat->case_en_passant = CASE(ligne_ep, col_ep);
    }

    etat->pos_roi_blanc = etat->pos_roi_noir = -1;
    etat->score_materiel = 0;
    for (int case_i = 0; case_i < 64; case_i++) {
        if (etat->plateau[case_i] == 'K') etat->pos_roi_blanc = case_i;
        if (etat->plateau[case_i] == 'k') etat->pos_roi_noir  = case_i;
        etat->score_materiel += valeur_piece(etat->plateau[case_i]);
    }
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
 * ----------------------------------------------------------------------- */

Historique jouer_coup(Etat* etat, Coup coup) {
    Historique hist;
    char piece_jouee = etat->plateau[coup.depuis];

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
    hist.case_en_passant_avant   = etat->case_en_passant;
    hist.case_pion_cap_ep        = -1;

    // Capture
    if (hist.piece_capturee != VIDE)
        etat->score_materiel -= valeur_piece(hist.piece_capturee);

    // Prise en passant
    if ((piece_jouee == 'P' || piece_jouee == 'p')
        && hist.piece_capturee == VIDE
        && coup.vers == etat->case_en_passant
        && COLONNE(coup.vers) != COLONNE(coup.depuis))
    {
        int pion_sq  = coup.vers + ((piece_jouee == 'P') ? 8 : -8);
        char pion_pris = etat->plateau[pion_sq];
        hist.case_pion_cap_ep = pion_sq;
        etat->score_materiel -= valeur_piece(pion_pris);
        etat->plateau[pion_sq] = VIDE;
    }

    // Promotion
    char piece_finale = piece_jouee;
    if (coup.promotion) {
        piece_finale = (couleur_piece(piece_jouee) == 0)
                       ? majuscule(coup.promotion)
                       : minuscule(coup.promotion);
        etat->score_materiel += valeur_piece(piece_finale) - valeur_piece(piece_jouee);
    }

    // Droits de roque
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

    // Roque : déplacer la tour
    if (piece_jouee == 'K' && coup.depuis == 60 && abs(coup.vers - coup.depuis) == 2) {
        if (coup.vers == 62) { hist.case_depart_tour_roque = 63; hist.case_arrivee_tour_roque = 61; }
        else                 { hist.case_depart_tour_roque = 56; hist.case_arrivee_tour_roque = 59; }
    }
    if (piece_jouee == 'k' && coup.depuis == 4 && abs(coup.vers - coup.depuis) == 2) {
        if (coup.vers == 6)  { hist.case_depart_tour_roque = 7;  hist.case_arrivee_tour_roque = 5;  }
        else                 { hist.case_depart_tour_roque = 0;  hist.case_arrivee_tour_roque = 3;  }
    }
    if (hist.case_depart_tour_roque != -1) {
        hist.piece_tour_roque = etat->plateau[hist.case_depart_tour_roque];
        etat->plateau[hist.case_arrivee_tour_roque] = hist.piece_tour_roque;
        etat->plateau[hist.case_depart_tour_roque]  = VIDE;
    }

    if (piece_jouee == 'K') etat->pos_roi_blanc = coup.vers;
    if (piece_jouee == 'k') etat->pos_roi_noir  = coup.vers;

    etat->plateau[coup.vers]   = piece_finale;
    etat->plateau[coup.depuis] = VIDE;

    etat->case_en_passant = -1;
    if ((piece_jouee == 'P' || piece_jouee == 'p') && abs(coup.vers - coup.depuis) == 16)
        etat->case_en_passant = (coup.depuis + coup.vers) / 2;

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
    etat->trait            ^= 1;
    etat->case_en_passant   = hist.case_en_passant_avant;
}


/* -----------------------------------------------------------------------
 * Détection d'attaque
 * ----------------------------------------------------------------------- */

bool case_attaquee(const Etat* etat, int case_cible, int couleur_attaquant) {
    int ligne_cible = LIGNE(case_cible);
    int col_cible   = COLONNE(case_cible);

    char pion = (couleur_attaquant == 0) ? 'P' : 'p';
    int  dir  = (couleur_attaquant == 0) ? -1  :  1;
    int  l    = ligne_cible - dir;
    if (l >= 0 && l < 8) {
        if (col_cible > 0 && etat->plateau[CASE(l, col_cible - 1)] == pion) return true;
        if (col_cible < 7 && etat->plateau[CASE(l, col_cible + 1)] == pion) return true;
    }

    char cavalier = (couleur_attaquant == 0) ? 'N' : 'n';
    int sauts_cavalier[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
    for (int i = 0; i < 8; i++) {
        int ls = ligne_cible + sauts_cavalier[i][0];
        int cs = col_cible   + sauts_cavalier[i][1];
        if (ls >= 0 && ls < 8 && cs >= 0 && cs < 8)
            if (etat->plateau[CASE(ls, cs)] == cavalier) return true;
    }

    char roi = (couleur_attaquant == 0) ? 'K' : 'k';
    for (int dl = -1; dl <= 1; dl++)
        for (int dc = -1; dc <= 1; dc++) {
            if (dl == 0 && dc == 0) continue;
            int lk = ligne_cible + dl, ck = col_cible + dc;
            if (lk >= 0 && lk < 8 && ck >= 0 && ck < 8)
                if (etat->plateau[CASE(lk, ck)] == roi) return true;
        }

    char tour = (couleur_attaquant == 0) ? 'R' : 'r';
    char dame = (couleur_attaquant == 0) ? 'Q' : 'q';
    int directions_ligne_col[4] = {-8, 8, -1, 1};
    for (int d = 0; d < 4; d++) {
        int pas = directions_ligne_col[d];
        for (int cs = case_cible + pas; cs >= 0 && cs < 64; cs += pas) {
            if ((pas == -1 || pas == 1) && LIGNE(cs) != LIGNE(cs - pas)) break;
            char pr = etat->plateau[cs];
            if (pr != VIDE) {
                if (pr == tour || pr == dame) return true;
                break;
            }
        }
    }

    char fou = (couleur_attaquant == 0) ? 'B' : 'b';
    int directions_diagonale[4] = {-9, -7, 7, 9};
    for (int d = 0; d < 4; d++) {
        int pas = directions_diagonale[d];
        for (int cs = case_cible + pas; cs >= 0 && cs < 64; cs += pas) {
            if (abs(COLONNE(cs) - COLONNE(cs - pas)) != 1) break;
            char pr = etat->plateau[cs];
            if (pr != VIDE) {
                if (pr == fou || pr == dame) return true;
                break;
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

        int ligne_dep = LIGNE(case_dep);
        int col_dep   = COLONNE(case_dep);

        if (piece_jouee == 'P' || piece_jouee == 'p') {
            int couleur      = (piece_jouee == 'P') ? 0 : 1;
            int direction    = (piece_jouee == 'P') ? -1 : 1;
            int ligne_depart = (piece_jouee == 'P') ?  6 : 1;
            int ligne_arr    = ligne_dep + direction;

            int case_arr = case_dep + direction * 8;
            if (case_arr >= 0 && case_arr < 64 &&
                etat->plateau[case_arr] == VIDE && !(ligne_arr == 0 || ligne_arr == 7))
            {
                liste->coups[liste->nombre++] = (Coup){case_dep, case_arr, '\0'};
                if (ligne_dep == ligne_depart) {
                    case_arr = case_dep + direction * 16;
                    if (etat->plateau[case_arr] == VIDE)
                        liste->coups[liste->nombre++] = (Coup){case_dep, case_arr, '\0'};
                }
            }

            for (int sens_col = -1; sens_col <= 1; sens_col += 2) {
                if (col_dep + sens_col < 0 || col_dep + sens_col > 7) continue;
                int case_capture = case_dep + direction * 8 + sens_col;
                if (case_capture >= 0 && case_capture < 64 &&
                    etat->plateau[case_capture] != VIDE &&
                    couleur_piece(etat->plateau[case_capture]) != etat->trait &&
                    !(ligne_arr == 0 || ligne_arr == 7))
                {
                    liste->coups[liste->nombre++] = (Coup){case_dep, case_capture, '\0'};
                }
            }

            if (etat->case_en_passant >= 0 && !(ligne_arr == 0 || ligne_arr == 7)) {
                int ep = etat->case_en_passant;
                if (LIGNE(ep) == ligne_arr && abs(COLONNE(ep) - col_dep) == 1)
                    liste->coups[liste->nombre++] = (Coup){case_dep, ep, '\0'};
            }

            if (ligne_arr == 0 || ligne_arr == 7) {
                char promotions[4] = {'Q', 'R', 'B', 'N'};
                for (int i = 0; i < 4; i++) {
                    char pp = (couleur == 0) ? promotions[i] : minuscule(promotions[i]);
                    int ca = case_dep + direction * 8;
                    if (ca >= 0 && ca < 64 && etat->plateau[ca] == VIDE)
                        liste->coups[liste->nombre++] = (Coup){case_dep, ca, pp};
                    for (int sens_col = -1; sens_col <= 1; sens_col += 2) {
                        if (col_dep + sens_col < 0 || col_dep + sens_col > 7) continue;
                        int cc = case_dep + direction * 8 + sens_col;
                        if (cc >= 0 && cc < 64 && etat->plateau[cc] != VIDE &&
                            couleur_piece(etat->plateau[cc]) != etat->trait)
                            liste->coups[liste->nombre++] = (Coup){case_dep, cc, pp};
                    }
                }
            }
        }
        else if (piece_jouee == 'R' || piece_jouee == 'r') {
            int directions[4][2] = {{0,1},{0,-1},{1,0},{-1,0}};
            for (int d = 0; d < 4; d++) {
                for (int l = ligne_dep + directions[d][0], c = col_dep + directions[d][1];
                     l >= 0 && l < 8 && c >= 0 && c < 8;
                     l += directions[d][0], c += directions[d][1])
                {
                    int ca = CASE(l, c);
                    if (etat->plateau[ca] == VIDE || couleur_piece(etat->plateau[ca]) != etat->trait)
                        liste->coups[liste->nombre++] = (Coup){case_dep, ca, '\0'};
                    if (etat->plateau[ca] != VIDE) break;
                }
            }
        }
        else if (piece_jouee == 'N' || piece_jouee == 'n') {
            int sauts[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
            for (int i = 0; i < 8; i++) {
                int l = ligne_dep + sauts[i][0], c = col_dep + sauts[i][1];
                if (l < 0 || l > 7 || c < 0 || c > 7) continue;
                int ca = CASE(l, c);
                if (etat->plateau[ca] == VIDE || couleur_piece(etat->plateau[ca]) != etat->trait)
                    liste->coups[liste->nombre++] = (Coup){case_dep, ca, '\0'};
            }
        }
        else if (piece_jouee == 'B' || piece_jouee == 'b') {
            int directions[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
            for (int d = 0; d < 4; d++) {
                for (int l = ligne_dep + directions[d][0], c = col_dep + directions[d][1];
                     l >= 0 && l < 8 && c >= 0 && c < 8;
                     l += directions[d][0], c += directions[d][1])
                {
                    int ca = CASE(l, c);
                    if (etat->plateau[ca] == VIDE || couleur_piece(etat->plateau[ca]) != etat->trait)
                        liste->coups[liste->nombre++] = (Coup){case_dep, ca, '\0'};
                    if (etat->plateau[ca] != VIDE) break;
                }
            }
        }
        else if (piece_jouee == 'Q' || piece_jouee == 'q') {
            int directions[8][2] = {{0,1},{0,-1},{1,0},{-1,0},{1,1},{1,-1},{-1,1},{-1,-1}};
            for (int d = 0; d < 8; d++) {
                for (int l = ligne_dep + directions[d][0], c = col_dep + directions[d][1];
                     l >= 0 && l < 8 && c >= 0 && c < 8;
                     l += directions[d][0], c += directions[d][1])
                {
                    int ca = CASE(l, c);
                    if (etat->plateau[ca] == VIDE || couleur_piece(etat->plateau[ca]) != etat->trait)
                        liste->coups[liste->nombre++] = (Coup){case_dep, ca, '\0'};
                    if (etat->plateau[ca] != VIDE) break;
                }
            }
        }
        else if (piece_jouee == 'K' || piece_jouee == 'k') {
            for (int dl = -1; dl <= 1; dl++) {
                for (int dc = -1; dc <= 1; dc++) {
                    if (dl == 0 && dc == 0) continue;
                    int l = ligne_dep + dl, c = col_dep + dc;
                    if (l < 0 || l > 7 || c < 0 || c > 7) continue;
                    int ca = CASE(l, c);
                    if (etat->plateau[ca] == VIDE || couleur_piece(etat->plateau[ca]) != etat->trait)
                        liste->coups[liste->nombre++] = (Coup){case_dep, ca, '\0'};
                }
            }
            if (piece_jouee == 'K' && case_dep == 60) {
                if (etat->roque_blanc_petit &&
                    etat->plateau[61] == VIDE && etat->plateau[62] == VIDE &&
                    !case_attaquee(etat, 60, 1) && !case_attaquee(etat, 61, 1) &&
                    !case_attaquee(etat, 62, 1))
                    liste->coups[liste->nombre++] = (Coup){60, 62, '\0'};
                if (etat->roque_blanc_grand &&
                    etat->plateau[59] == VIDE && etat->plateau[58] == VIDE && etat->plateau[57] == VIDE &&
                    !case_attaquee(etat, 60, 1) && !case_attaquee(etat, 59, 1) &&
                    !case_attaquee(etat, 58, 1))
                    liste->coups[liste->nombre++] = (Coup){60, 58, '\0'};
            }
            if (piece_jouee == 'k' && case_dep == 4) {
                if (etat->roque_noir_petit &&
                    etat->plateau[5] == VIDE && etat->plateau[6] == VIDE &&
                    !case_attaquee(etat, 4, 0) && !case_attaquee(etat, 5, 0) &&
                    !case_attaquee(etat, 6, 0))
                    liste->coups[liste->nombre++] = (Coup){4, 6, '\0'};
                if (etat->roque_noir_grand &&
                    etat->plateau[3] == VIDE && etat->plateau[2] == VIDE && etat->plateau[1] == VIDE &&
                    !case_attaquee(etat, 4, 0) && !case_attaquee(etat, 3, 0) &&
                    !case_attaquee(etat, 2, 0))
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
 * Tri des coups (sans coup TT — MVV-LVA + tueurs + historique)
 * ----------------------------------------------------------------------- */

int score_tri_coup(Etat* etat, Coup coup, int profondeur, InfoRecherche* info) {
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

void trier_coups(Etat* etat, ListeCoups* liste, int profondeur, InfoRecherche* info) {
    for (int i = 0; i < liste->nombre - 1; i++) {
        int best_idx   = i;
        int best_score = score_tri_coup(etat, liste->coups[i], profondeur, info);
        for (int j = i + 1; j < liste->nombre; j++) {
            int s = score_tri_coup(etat, liste->coups[j], profondeur, info);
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
    int materiel = 0;
    for (int i = 0; i < 64; i++) {
        char p = etat->plateau[i];
        if (p != VIDE) materiel += valeur_phase(p);
    }
    return (256 * (16 - materiel)) / 16;
}

int pst_score(char piece, int case_idx, int phase) {
    int sq    = (couleur_piece(piece) == 1) ? (case_idx ^ 56) : case_idx;
    int signe = (couleur_piece(piece) == 0) ? 1 : -1;
    if (piece == 'P' || piece == 'p') return signe * PST_PION[sq];
    if (piece == 'N' || piece == 'n') return signe * PST_CAVALIER[sq];
    if (piece == 'B' || piece == 'b') return signe * PST_FOU[sq];
    if (piece == 'R' || piece == 'r') return signe * PST_TOUR[sq];
    if (piece == 'Q' || piece == 'q') return signe * PST_DAME[sq];
    if (piece == 'K' || piece == 'k')
        return signe * ((PST_ROI_MILIEU[sq] * (256 - phase) + PST_ROI_FINALE[sq] * phase) / 256);
    return 0;
}

static const int POIDS_MOBILITE[] = { 0, 4, 3, 2, 1, 0 };

int mobilite_piece(const Etat* etat, int case_idx) {
    char piece = etat->plateau[case_idx];
    if (piece == VIDE) return 0;

    char type   = minuscule(piece);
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

int evaluer_position(Etat* etat) {
    int score = etat->score_materiel;
    int phase = phase_jeu(etat);
    for (int i = 0; i < 64; i++) {
        char piece = etat->plateau[i];
        if (piece != VIDE) score += pst_score(piece, i, phase);
    }
    score += evaluer_mobilite(etat);
    if (roi_en_echec(etat, etat->trait))
        score += (etat->trait == 0) ? -50 : 50;
    return (etat->trait == 0) ? score : -score;
}


/* -----------------------------------------------------------------------
 * Negamax + alpha-bêta + Quiescence  (sans TT)
 * ----------------------------------------------------------------------- */

int quiescence(Etat* etat, int alpha, int beta, int profondeur) {
    int score = evaluer_position(etat);

    if (profondeur <= 0) return score;
    if (score >= beta)   return beta;
    if (score > alpha)   alpha = score;

    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);

    for (int i = 0; i < liste.nombre; i++) {
        Coup c = liste.coups[i];
        if (etat->plateau[c.vers] == VIDE && !c.promotion) continue;
        if (!est_legal(etat, c)) continue;

        Historique hist     = jouer_coup(etat, c);
        int score_capture   = -quiescence(etat, -beta, -alpha, profondeur - 1);
        annuler_coup(etat, c, hist);

        if (score_capture >= beta) return beta;
        if (score_capture > alpha) alpha = score_capture;
    }
    return alpha;
}

int negamax(Etat* etat, int profondeur, int alpha, int beta, InfoRecherche* info) {
    if (profondeur == 0) return quiescence(etat, alpha, beta, 12);

    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);

    if (liste.nombre == 0) {
        if (roi_en_echec(etat, etat->trait))
            return -20000 + (PROFONDEUR_MAX - profondeur);
        return 0;
    }

    int nb_legaux = 0;
    bool en_echec = roi_en_echec(etat, etat->trait);

    // Null move pruning
    bool est_endgame = (abs(etat->score_materiel) < 1300);
    if (!en_echec && !est_endgame && profondeur >= 3) {
        etat->trait ^= 1;
        int ep_avant = etat->case_en_passant;
        etat->case_en_passant = -1;
        int R = (profondeur >= 6) ? 3 : 2;
        int score_null = -negamax(etat, profondeur - 1 - R, -beta, -beta + 1, info);
        etat->trait ^= 1;
        etat->case_en_passant = ep_avant;
        if (score_null >= beta) return beta;
    }

    trier_coups(etat, &liste, profondeur, info);

    int  meilleur_score = -INFINI;
    Coup meilleur_coup  = {-1, -1, '\0'};

    for (int i = 0; i < liste.nombre; i++) {
        Coup c            = liste.coups[i];
        bool est_capture  = (etat->plateau[c.vers] != VIDE);
        bool est_promotion = (c.promotion != '\0');

        Historique hist = jouer_coup(etat, c);
        if (roi_en_echec(etat, etat->trait)) {
            annuler_coup(etat, c, hist);
            continue;
        }
        nb_legaux++;

        int reduction = 0;
        if (nb_legaux > 3 && profondeur >= 3 && !est_capture && !est_promotion && !en_echec)
            reduction = (nb_legaux > 6) ? 2 : 1;

        int score;
        if (reduction > 0) {
            score = -negamax(etat, profondeur - 1 - reduction, -alpha - 1, -alpha, info);
            if (score > alpha)
                score = -negamax(etat, profondeur - 1, -beta, -alpha, info);
        } else {
            score = -negamax(etat, profondeur - 1, -beta, -alpha, info);
        }

        annuler_coup(etat, c, hist);

        if (score > meilleur_score) { meilleur_score = score; meilleur_coup = c; }
        if (score > alpha)            alpha = score;

        if (alpha >= beta) {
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

    for (int profondeur = 1; profondeur <= profondeur_max; profondeur++) {
        clock_t debut_ms = clock();

        Coup meilleur_iter  = liste.coups[0];
        int  meilleur_score = -INFINI;
        int  alpha_root     = -INFINI;

        trier_coups(etat, &liste, profondeur, &info);

        for (int i = 0; i < liste.nombre; i++) {
            Coup c          = liste.coups[i];
            Historique hist = jouer_coup(etat, c);
            int score       = -negamax(etat, profondeur - 1, -INFINI, -alpha_root, &info);
            annuler_coup(etat, c, hist);
            if (score > meilleur_score) {
                meilleur_score = score;
                meilleur_iter  = c;
                alpha_root     = score;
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

int quiescence_uci(Etat* etat, int alpha, int beta, int profondeur) {
    if (g_arreter) return 0;
    g_noeuds++;
    if ((g_noeuds & 1023) == 0) {
        if (g_limite_ms > 0 && temps_ms_actuel() - g_debut_ms >= g_limite_ms)
            g_arreter = true;
    }
    if (g_arreter) return 0;

    int score = evaluer_position(etat);

    if (profondeur <= 0) return score;
    if (score >= beta)   return beta;
    if (score > alpha)   alpha = score;

    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);

    for (int i = 0; i < liste.nombre; i++) {
        if (g_arreter) break;
        Coup c = liste.coups[i];
        if (etat->plateau[c.vers] == VIDE && !c.promotion) continue;

        int couleur = couleur_piece(etat->plateau[c.depuis]);
        int gain = valeur_piece(etat->plateau[c.vers]);
        if (score + gain + 100 < alpha) continue;

        Historique hist = jouer_coup(etat, c);
        if (roi_en_echec(etat, couleur)) {
            annuler_coup(etat, c, hist);
            continue;
        }
        int score_capture = -quiescence_uci(etat, -beta, -alpha, profondeur - 1);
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

    if (profondeur == 0) return quiescence_uci(etat, alpha, beta, 12);

    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);

    if (liste.nombre == 0) {
        if (roi_en_echec(etat, etat->trait))
            return -20000 + (PROFONDEUR_MAX - profondeur);
        return 0;
    }

    int  nb_legaux = 0;
    bool en_echec  = roi_en_echec(etat, etat->trait);

    // Null move pruning
    bool est_endgame = (abs(etat->score_materiel) < 1300);
    if (!en_echec && !est_endgame && profondeur >= 3 && !g_arreter) {
        etat->trait ^= 1;
        int ep_avant = etat->case_en_passant;
        etat->case_en_passant = -1;
        int R = (profondeur >= 6) ? 3 : 2;
        int score_null = -negamax_uci(etat, profondeur - 1 - R, -beta, -beta + 1, info);
        etat->trait ^= 1;
        etat->case_en_passant = ep_avant;
        if (!g_arreter && score_null >= beta) return beta;
    }

    trier_coups(etat, &liste, profondeur, info);

    int  meilleur_score = -INFINI;
    Coup meilleur_coup  = {-1, -1, '\0'};

    for (int i = 0; i < liste.nombre; i++) {
        if (g_arreter) break;
        Coup c             = liste.coups[i];
        bool est_capture   = (etat->plateau[c.vers] != VIDE);
        bool est_promotion = (c.promotion != '\0');

        int couleur = couleur_piece(etat->plateau[c.depuis]);
        Historique hist = jouer_coup(etat, c);
        if (roi_en_echec(etat, couleur)) {
            annuler_coup(etat, c, hist);
            continue;
        }
        nb_legaux++;

        int reduction = 0;
        if (nb_legaux > 3 && profondeur >= 3 && !est_capture && !est_promotion && !en_echec)
            reduction = (nb_legaux > 6) ? 2 : 1;

        int score;
        if (reduction > 0) {
            score = -negamax_uci(etat, profondeur - 1 - reduction, -alpha - 1, -alpha, info);
            if (!g_arreter && score > alpha)
                score = -negamax_uci(etat, profondeur - 1, -beta, -alpha, info);
        } else {
            score = -negamax_uci(etat, profondeur - 1, -beta, -alpha, info);
        }

        annuler_coup(etat, c, hist);

        if (score > meilleur_score) { meilleur_score = score; meilleur_coup = c; }
        if (score > alpha)            alpha = score;

        if (alpha >= beta) {
            if (hist.piece_capturee == VIDE) {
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
        if (limite_ms > 0 && temps_ms_actuel() - g_debut_ms > limite_ms * 60 / 100)
            break;

        int  meilleur_score = -INFINI;
        Coup meilleur_iter  = liste.coups[0];

        trier_coups(&g_etat, &liste, prof, &info);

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
    printf("id name JP_NoTT 1.0\n");
    printf("id author JP\n");
    printf("uciok\n");
    fflush(stdout);
}

void handle_isready() {
    printf("readyok\n");
    fflush(stdout);
}

void handle_ucinewgame() {
    initialiser_partie(&g_etat);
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
            if (est_legal(&g_etat, c)) jouer_coup(&g_etat, c);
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
        limite_ms = movetime - 50;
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
    }
}


/* -----------------------------------------------------------------------
 * main
 * ----------------------------------------------------------------------- */

int main() {
    initialiser_partie(&g_etat);
    uci_loop();
    return 0;
}
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <windows.h>

// ======================================================================================================================================
// CONSTANTES ET MACROS
// ======================================================================================================================================

#define TAILLE_TT    1048576   // 2^20 entrées dans la table de transposition
#define VIDE         '.'       // Case vide sur le plateau
#define INFINI       1000000   // Score "infini" pour les bornes alpha-beta
#define PROFONDEUR_MAX 100     // Profondeur maximale de recherche
#define MAX_COUPS    256       // Nombre maximum de coups légaux dans une position

// Conversion entre coordonnées (ligne/colonne) et index linéaire 0-63
#define CASE(ligne, col)  ((ligne) * 8 + (col))
#define LIGNE(index)      ((index) / 8)
#define COLONNE(index)    ((index) % 8)

// ======================================================================================================================================
// STRUCTURES DE DONNÉES
// ======================================================================================================================================

// Type d'entrée dans la table de transposition :
// EXACT    = score exact trouvé
// BORNE_INF = score minimal garanti (cutoff beta)
// BORNE_SUP = score maximal garanti (cutoff alpha)
typedef enum { EXACT, BORNE_INF, BORNE_SUP } TypeBorne;

// Tout ce qu'il faut sauvegarder pour pouvoir annuler un coup
typedef struct {
    char piece_capturee;          // Pièce prise (VIDE si coup silencieux)
    int  roque_blanc_petit;       // Droits de roque avant le coup
    int  roque_blanc_grand;
    int  roque_noir_petit;
    int  roque_noir_grand;
    int  pos_roi_blanc;           // Position des rois avant le coup
    int  pos_roi_noir;
    int  score_materiel;          // Score matériel avant le coup
    int  case_depart_tour_roque;  // Cases de la tour déplacée lors d'un roque (-1 si pas de roque)
    int  case_arrivee_tour_roque;
    char piece_tour_roque;        // Valeur de la tour déplacée
    int case_en_passant_avant;    // Case d'en passant avant le coup (-1 si non disponible)
    int case_pion_cap_ep;       // Case du pion capturé en passant (si applicable)
    uint64_t hash;                // Hash Zobrist avant le coup (pour restauration O(1))
} Historique;

// Une entrée dans la table de transposition (cache des positions déjà analysées)
typedef struct {
    uint64_t cle_zobrist;  // Clé Zobrist pour détecter les collisions
    int      profondeur;   // Profondeur à laquelle ce score a été calculé
    int      score;
    TypeBorne type_borne;
    int      coup_depuis;  // Meilleur coup trouvé (case de départ...)
    int      coup_vers;    // ...et case d'arrivée)
} EntreeTT;

// État complet du jeu à un instant donné
typedef struct {
    char     plateau[64];         // Pièces sur les 64 cases
    int      trait;               // Qui doit jouer : 0 = blancs, 1 = noirs
    int      roque_blanc_petit;   // Droits de roque encore disponibles
    int      roque_blanc_grand;
    int      roque_noir_petit;
    int      roque_noir_grand;
    int      pos_roi_blanc;       // Cache des positions des rois (évite de scanner tout le plateau)
    int      pos_roi_noir;
    int      score_materiel;      // Somme des valeurs de pièces (mis à jour à chaque coup)
    int      case_en_passant;         // Case cible pour la prise en passant (-1 si non disponible)
    uint64_t hash;                // Hash Zobrist courant (mis à jour incrémentalement)
} Etat;

// Un coup : case de départ et case d'arrivée
typedef struct {
    int depuis;
    int vers;
    char promotion;  // 'Q', 'R', 'B', 'N' ou '\0'
} Coup;

// Liste de coups générés pour une position
typedef struct {
    Coup coups[MAX_COUPS];
    int  nombre;
} ListeCoups;

// Heuristiques pour trier les coups et accélérer la recherche
typedef struct {
    Coup coups_tueurs[PROFONDEUR_MAX][2]; // Coups qui ont causé une coupure beta récemment
    int  historique[64][64];              // Score cumulatif d'efficacité de chaque coup
} InfoRecherche;

// ======================================================================================================================================
// VARIABLES GLOBALES
// ======================================================================================================================================

EntreeTT table_transposition[TAILLE_TT];
uint64_t zobrist_pieces[12][64];  // Une clé aléatoire par (type de pièce × case)
uint64_t zobrist_roque[4];        // Une clé par droit de roque (petit/grand × blanc/noir)
uint64_t zobrist_trait_blanc;     // Clé XORée quand c'est aux blancs de jouer
uint64_t zobrist_en_passant[8];      // Une clé par colonne d'en passant possible (0-7), XORée si la case d'en passant est active

// ======================================================================================================================================
// UTILITAIRES
// ======================================================================================================================================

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

// Retourne la couleur d'une pièce : 0 = blanc, 1 = noir, -1 = case vide
int couleur_piece(char piece) {
    if (piece >= 'A' && piece <= 'Z') return 0; // Majuscules = blancs
    if (piece >= 'a' && piece <= 'z') return 1; // Minuscules = noirs
    return -1;
}

// Valeur centipawn d'une pièce (positive pour les blancs, négative pour les noirs)
int valeur_piece(char piece) {
    switch(piece) {
        case 'P': return  100;  case 'N': return  325;  case 'B': return  400;
        case 'R': return  500;  case 'Q': return  1100;  case 'K': return  20000;
        case 'p': return -100;  case 'n': return -325;  case 'b': return -400;
        case 'r': return -500;  case 'q': return -1100;  case 'k': return -20000;
        default:  return 0;
    }
}

// Indice de la pièce dans le tableau Zobrist (0-11)
int indice_piece(char piece) {
    switch(piece) {
        case 'P': return 0; case 'N': return 1; case 'B': return 2;
        case 'R': return 3; case 'Q': return 4; case 'K': return 5;
        case 'p': return 6; case 'n': return 7; case 'b': return 8;
        case 'r': return 9; case 'q': return 10; case 'k': return 11;
        default:  return -1;
    }
}

// Convertit un coup en notation algébrique (ex: e2e4)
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

// Convertit une saisie texte (ex: "e2e4") en structure Coup
Coup chaine_en_coup(char notation[5]) {
    Coup coup;
    coup.depuis = CASE('8' - notation[1], notation[0] - 'a');
    coup.vers   = CASE('8' - notation[3], notation[2] - 'a');
    coup.promotion = (notation[4] != '\0') ? notation[4] : '\0';
    return coup;
}

// ======================================================================================================================================
// HASHING ZOBRIST
// ======================================================================================================================================

// Initialise toutes les clés aléatoires et vide la table de transposition
void init_zobrist() {
    memset(table_transposition, 0, sizeof(table_transposition));
    srand(12345); // Seed fixe pour des parties reproductibles

    for (int type = 0; type < 12; type++)
        for (int case_idx = 0; case_idx < 64; case_idx++)
            zobrist_pieces[type][case_idx] = ((uint64_t)rand() << 32) | rand();

    for (int i = 0; i < 4; i++)
        zobrist_roque[i] = ((uint64_t)rand() << 32) | rand();

    zobrist_trait_blanc = ((uint64_t)rand() << 32) | rand();
    for (int col = 0; col < 8; col++)
        zobrist_en_passant[col] = ((uint64_t)rand() << 32) | rand();
}

// Calcule le hash Zobrist depuis zéro (utilisé seulement à l'initialisation).
// Pendant la recherche, le hash est mis à jour incrémentalement dans jouer_coup().
uint64_t calculer_hash(Etat* etat) {
    uint64_t hash = 0;

    // XOR de chaque pièce présente sur le plateau
    for (int case_idx = 0; case_idx < 64; case_idx++) {
        int idx = indice_piece(etat->plateau[case_idx]);
        if (idx >= 0) hash ^= zobrist_pieces[idx][case_idx];
    }

    // Les droits de roque font partie de la position : deux positions identiques
    // mais avec des droits de roque différents doivent avoir des hash différents
    if (etat->roque_blanc_petit) hash ^= zobrist_roque[0];
    if (etat->roque_blanc_grand) hash ^= zobrist_roque[1];
    if (etat->roque_noir_petit)  hash ^= zobrist_roque[2];
    if (etat->roque_noir_grand)  hash ^= zobrist_roque[3];

    // Le trait (qui joue) fait aussi partie de la position
    if (etat->trait == 0) hash ^= zobrist_trait_blanc;
    if (etat->case_en_passant != -1) hash ^= zobrist_en_passant[COLONNE(etat->case_en_passant)];

    return hash;
}

// ======================================================================================================================================
// TABLE DE TRANSPOSITION
// ======================================================================================================================================

// Cherche une position dans le cache. Retourne true si on peut réutiliser le score.
bool tt_chercher(uint64_t cle, int profondeur, int alpha, int beta, int* score_trouve, Coup* meilleur_coup) {
    EntreeTT entree = table_transposition[cle % TAILLE_TT];

    // Vérifie que c'est bien la même position (pas une collision) et que
    // la profondeur d'analyse est suffisante pour être réutilisable
    if (entree.cle_zobrist == cle && entree.profondeur >= profondeur) {

        // Récupère le meilleur coup connu pour guider le tri (même si le score n'est pas réutilisable)
        if (entree.coup_depuis >= 0) {
            meilleur_coup->depuis = entree.coup_depuis;
            meilleur_coup->vers   = entree.coup_vers;
        }

        // Score exact : on peut le retourner directement
        if (entree.type_borne == EXACT) {
            *score_trouve = entree.score;
            return true;
        }
        // Borne inférieure : si même le score minimal dépasse beta, coupure garantie
        if (entree.type_borne == BORNE_INF && entree.score >= beta) {
            *score_trouve = entree.score;
            return true;
        }
        // Borne supérieure : si même le score maximal ne dépasse pas alpha, coupure garantie
        if (entree.type_borne == BORNE_SUP && entree.score <= alpha) {
            *score_trouve = entree.score;
            return true;
        }
    }
    return false;
}

// Stocke le résultat d'une analyse dans le cache
void tt_stocker(uint64_t cle, int profondeur, int score,TypeBorne type_borne, Coup meilleur_coup) {
    int index = cle % TAILLE_TT;
    EntreeTT* entree = &table_transposition[index];

    // On remplace seulement si la case est vide, c'est la même position,
    // ou si la nouvelle analyse est plus profonde (donc plus fiable)
    if (entree->cle_zobrist == 0 || entree->cle_zobrist == cle || profondeur >= entree->profondeur) {
        entree->cle_zobrist = cle;
        entree->profondeur  = profondeur;
        entree->score       = score;
        entree->type_borne  = type_borne;
        entree->coup_depuis = meilleur_coup.depuis;
        entree->coup_vers   = meilleur_coup.vers;
    }
}

// ======================================================================================================================================
// INITIALISATION ET CHARGEMENT FEN
// ======================================================================================================================================

// Initialise une partie depuis la position de départ standard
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

    etat->trait             = 0; // Les blancs commencent
    etat->roque_blanc_petit = etat->roque_blanc_grand = 1;
    etat->roque_noir_petit  = etat->roque_noir_grand  = 1;
    etat->pos_roi_blanc     = 60; // e1
    etat->pos_roi_noir      = 4;  // e8
    etat->case_en_passant = -1; // Pas de case d'en passant au départ

    // Calcul du score matériel initial (somme de toutes les pièces)
    etat->score_materiel = 0;
    for (int i = 0; i < 64; i++)
        etat->score_materiel += valeur_piece(etat->plateau[i]);

    etat->hash = calculer_hash(etat);
}

// Charge une position depuis une chaîne FEN (format standard d'échecs)
void charger_fen(Etat* etat, char* fen) {
    for (int i = 0; i < 64; i++) etat->plateau[i] = '.';
    etat->roque_blanc_petit = etat->roque_blanc_grand = 0;
    etat->roque_noir_petit  = etat->roque_noir_grand  = 0;

    // --- Partie 1 : placement des pièces ---
    int case_idx = 0, pos = 0;
    while (fen[pos] && fen[pos] != ' ' && case_idx < 64) {
        if (fen[pos] >= '1' && fen[pos] <= '8') {
            case_idx += fen[pos] - '0'; // Chiffre = N cases vides consécutives
        } else if (fen[pos] != '/') {
            etat->plateau[case_idx++] = fen[pos];
        }
        pos++;
    }

    // --- Partie 2 : trait (w = blancs, b = noirs) ---
    while (fen[pos] == ' ') pos++;
    etat->trait = (fen[pos] == 'w') ? 0 : 1;

    // --- Partie 3 : droits de roque (ex: "KQkq" ou "-") ---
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
    // --- Recalcul des caches ---
    etat->pos_roi_blanc = etat->pos_roi_noir = -1;
    etat->score_materiel = 0;
    for (int case_i = 0; case_i < 64; case_i++) {
        if (etat->plateau[case_i] == 'K') etat->pos_roi_blanc = case_i;
        if (etat->plateau[case_i] == 'k') etat->pos_roi_noir  = case_i;
        etat->score_materiel += valeur_piece(etat->plateau[case_i]);
    }

    etat->hash = calculer_hash(etat);
}

// Affiche le plateau dans le terminal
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

// ======================================================================================================================================
// JOUER ET ANNULER UN COUP (MAKE / UNMAKE)
// ======================================================================================================================================

// Joue un coup sur l'état, retourne un historique pour pouvoir l'annuler
Historique jouer_coup(Etat* etat, Coup coup) {
    Historique hist;
    char piece_jouee = etat->plateau[coup.depuis];

    // Sauvegarde complète de l'état irréversible avant de modifier quoi que ce soit
    hist.piece_capturee         = etat->plateau[coup.vers];
    hist.roque_blanc_petit      = etat->roque_blanc_petit;
    hist.roque_blanc_grand      = etat->roque_blanc_grand;
    hist.roque_noir_petit       = etat->roque_noir_petit;
    hist.roque_noir_grand       = etat->roque_noir_grand;
    hist.pos_roi_blanc          = etat->pos_roi_blanc;
    hist.pos_roi_noir           = etat->pos_roi_noir;
    hist.score_materiel         = etat->score_materiel;
    hist.case_depart_tour_roque = -1;
    hist.case_arrivee_tour_roque = -1;
    hist.piece_tour_roque       = VIDE;
    hist.hash                   = etat->hash; // snapshot O(1) du hash actuel
    hist.case_en_passant_avant = etat->case_en_passant; // Sauvegarde de la case d'en passant avant le coup
    hist.case_pion_cap_ep = -1; // Initialisation de la case du pion

    // ----------------------------------------------------------------------------------------------------------------------------------
    // Mise à jour incrémentale du hash Zobrist
    // Chaque modification est reflétée par un XOR, ce qui est auto-inverse
    // ----------------------------------------------------------------------------------------------------------------------------------
    uint64_t nouveau_hash = etat->hash;

    // 1. Changer de trait : XOR de la clé de côté
    nouveau_hash ^= zobrist_trait_blanc;

    // 2. Retirer les droits de roque AVANT modification (pour les XOR correctement)
    if (etat->roque_blanc_petit) nouveau_hash ^= zobrist_roque[0];
    if (etat->roque_blanc_grand) nouveau_hash ^= zobrist_roque[1];
    if (etat->roque_noir_petit)  nouveau_hash ^= zobrist_roque[2];
    if (etat->roque_noir_grand)  nouveau_hash ^= zobrist_roque[3];
    if (etat->case_en_passant != -1) nouveau_hash ^= zobrist_en_passant[COLONNE(etat->case_en_passant)];
    // 3. Enlever la pièce de sa case de départ
    nouveau_hash ^= zobrist_pieces[indice_piece(piece_jouee)][coup.depuis];

    // 4. Enlever la pièce capturée (si présente)
    if (hist.piece_capturee != VIDE) {
        int idx_capture = indice_piece(hist.piece_capturee);
        if (idx_capture >= 0) nouveau_hash ^= zobrist_pieces[idx_capture][coup.vers];
        etat->score_materiel -= valeur_piece(hist.piece_capturee);
    }
    // Prise en passant : le pion capturé n'est PAS sur coup.vers mais sur la rangée du pion attaquant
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


    // 5. Poser la pièce sur sa case d'arrivée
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

    // ----------------------------------------------------------------------------------------------------------------------------------
    // Mise à jour des droits de roque si une pièce critique bouge
    // ----------------------------------------------------------------------------------------------------------------------------------
    if (piece_jouee == 'K') etat->roque_blanc_petit = etat->roque_blanc_grand = 0;
    if (piece_jouee == 'k') etat->roque_noir_petit  = etat->roque_noir_grand  = 0;
    if (piece_jouee == 'R') {
        if (coup.depuis == 63) etat->roque_blanc_petit = 0; // Tour h1
        if (coup.depuis == 56) etat->roque_blanc_grand = 0; // Tour a1
    }
    if (piece_jouee == 'r') {
        if (coup.depuis == 7)  etat->roque_noir_petit  = 0; // Tour h8
        if (coup.depuis == 0)  etat->roque_noir_grand  = 0; // Tour a8
    }

    // ----------------------------------------------------------------------------------------------------------------------------------
    // Cas spécial : roque → déplacer aussi la tour manuellement
    // ----------------------------------------------------------------------------------------------------------------------------------
    if (piece_jouee == 'K' && coup.depuis == 60 && abs(coup.vers - coup.depuis) == 2) {
        if (coup.vers == 62) { hist.case_depart_tour_roque = 63; hist.case_arrivee_tour_roque = 61; } // Petit roque
        else                 { hist.case_depart_tour_roque = 56; hist.case_arrivee_tour_roque = 59; } // Grand roque
    }
    if (piece_jouee == 'k' && coup.depuis == 4 && abs(coup.vers - coup.depuis) == 2) {
        if (coup.vers == 6)  { hist.case_depart_tour_roque = 7;  hist.case_arrivee_tour_roque = 5; }
        else                 { hist.case_depart_tour_roque = 0;  hist.case_arrivee_tour_roque = 3; }
    }
    if (hist.case_depart_tour_roque != -1) {
        hist.piece_tour_roque = etat->plateau[hist.case_depart_tour_roque];
        // 6. Mettre à jour le hash pour le déplacement de la tour du roque
        nouveau_hash ^= zobrist_pieces[indice_piece(hist.piece_tour_roque)][hist.case_depart_tour_roque];
        nouveau_hash ^= zobrist_pieces[indice_piece(hist.piece_tour_roque)][hist.case_arrivee_tour_roque];
        etat->plateau[hist.case_arrivee_tour_roque] = hist.piece_tour_roque;
        etat->plateau[hist.case_depart_tour_roque]  = VIDE;
    }

    // 7. Ajouter les nouveaux droits de roque dans le hash
    if (etat->roque_blanc_petit) nouveau_hash ^= zobrist_roque[0];
    if (etat->roque_blanc_grand) nouveau_hash ^= zobrist_roque[1];
    if (etat->roque_noir_petit)  nouveau_hash ^= zobrist_roque[2];
    if (etat->roque_noir_grand)  nouveau_hash ^= zobrist_roque[3];

    // ----------------------------------------------------------------------------------------------------------------------------------
    // Appliquer le déplacement principal
    // ----------------------------------------------------------------------------------------------------------------------------------
    if (piece_jouee == 'K') etat->pos_roi_blanc = coup.vers;
    if (piece_jouee == 'k') etat->pos_roi_noir  = coup.vers;

    etat->plateau[coup.vers]   = piece_finale;
    etat->plateau[coup.depuis] = VIDE;

    etat->case_en_passant = -1;
    if ((piece_jouee == 'P' || piece_jouee == 'p') && abs(coup.vers - coup.depuis) == 16) {
        etat->case_en_passant = (coup.depuis + coup.vers) / 2;
        nouveau_hash ^= zobrist_en_passant[COLONNE(etat->case_en_passant)];
    }

    etat->hash  = nouveau_hash;
    etat->trait ^= 1; // Changer de camp
    return hist;
}

// Annule un coup en restaurant exactement l'état précédent
void annuler_coup(Etat* etat, Coup coup, Historique hist) {
    char piece_depuis;
    if (coup.promotion) {
        piece_depuis = est_majuscule(coup.promotion) ? 'P' : 'p';
    }
    else {
        piece_depuis = etat->plateau[coup.vers];
    }


    // Remettre la pièce à sa case de départ
    etat->plateau[coup.depuis] = piece_depuis;
    etat->plateau[coup.vers]   = hist.piece_capturee;

    // Si c'était un roque, remettre la tour à sa place
    if (hist.case_depart_tour_roque != -1) {
        etat->plateau[hist.case_depart_tour_roque]  = hist.piece_tour_roque;
        etat->plateau[hist.case_arrivee_tour_roque] = VIDE;
    }

    // Remettre le pion capturé en passant
    if (hist.case_pion_cap_ep >= 0) {
        char pion_restitue = (piece_depuis == 'P') ? 'p' : 'P';
        etat->plateau[hist.case_pion_cap_ep] = pion_restitue;
    }


    // Restauration complète de l'état irréversible
    etat->roque_blanc_petit = hist.roque_blanc_petit;
    etat->roque_blanc_grand = hist.roque_blanc_grand;
    etat->roque_noir_petit  = hist.roque_noir_petit;
    etat->roque_noir_grand  = hist.roque_noir_grand;
    etat->pos_roi_blanc     = hist.pos_roi_blanc;
    etat->pos_roi_noir      = hist.pos_roi_noir;
    etat->score_materiel    = hist.score_materiel;
    etat->hash              = hist.hash; // Restauration O(1) sans aucun recalcul
    etat->trait            ^= 1;
}

// ======================================================================================================================================
// DÉTECTION D'ATTAQUE
// ======================================================================================================================================

// Retourne true si la case `case_cible` est attaquée par la couleur `couleur_attaquant`
bool case_attaquee(const Etat* etat, int case_cible, int couleur_attaquant) {
    int ligne_cible = LIGNE(case_cible);
    int col_cible   = COLONNE(case_cible);

    // --- Pions adverses ---
    // Un pion blanc en (r-1, c±1) attaque la case (r, c) — direction inverse
    char pion    = (couleur_attaquant == 0) ? 'P' : 'p';
    int  dir_pion = (couleur_attaquant == 0) ? 1 : -1; // Direction depuis laquelle le pion attaque
    if (etat->plateau[CASE(ligne_cible + dir_pion, (((col_cible - 1) % 8) + 8) % 8)] == pion) return true;
    if (etat->plateau[CASE(ligne_cible + dir_pion, (((col_cible + 1) % 8) + 8) % 8)] == pion) return true;

    // --- Cavaliers adverses (8 sauts en L) ---
    char cavalier = (couleur_attaquant == 0) ? 'N' : 'n';
    int sauts_cavalier[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
    for (int i = 0; i < 8; i++) {
        int ligne_saut = ligne_cible + sauts_cavalier[i][0];
        int col_saut   = col_cible   + sauts_cavalier[i][1];
        if (ligne_saut >= 0 && ligne_saut < 8 && col_saut >= -8 && col_saut <16)
            if (etat->plateau[CASE(ligne_saut, ((col_saut % 8) + 8) % 8)] == cavalier) return true;
    }

    // --- Roi adverse (cases adjacentes) ---
    char roi = (couleur_attaquant == 0) ? 'K' : 'k';
    for (int dl = -1; dl <= 1; dl++) {
        for (int dc = -1; dc <= 1; dc++) {
            if (dl == 0 && dc == 0) continue;
            int l = ligne_cible + dl, c = col_cible + dc;
            if (l >= 0 && l < 8 && c >= -8 && c < 16)
                if (etat->plateau[CASE(l, ((c % 8) + 8) % 8)] == roi) return true;
        }
    }
    // --- Tours et Dames adverses (glissement sur lignes et colonnes) ---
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

    // --- Fous et Dames adverses (glissement en diagonale) ---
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

// Retourne true si le roi de la couleur `couleur` est en échec
bool roi_en_echec(Etat* etat, int couleur) {
    int pos_roi = (couleur == 0) ? etat->pos_roi_blanc : etat->pos_roi_noir;
    return pos_roi >= 0 && case_attaquee(etat, pos_roi, 1 - couleur);
}

// ======================================================================================================================================
// VALIDATION DES COUPS
// ======================================================================================================================================

// Vérifie si un coup respecte les règles de déplacement (sans vérifier l'échec)
bool est_pseudo_legal(const Etat* etat, Coup coup) {
    if (coup.depuis < 0 || coup.depuis >= 64 || coup.vers < 0 || coup.vers >= 64) return false;
    if (coup.depuis == coup.vers) return false;

    char piece_jouee = etat->plateau[coup.depuis];
    if (piece_jouee == VIDE || couleur_piece(piece_jouee) != etat->trait) return false;
    if (couleur_piece(etat->plateau[coup.vers]) == etat->trait) return false; // Ne peut pas capturer sa propre pièce

    int ligne_dep = LIGNE(coup.depuis), col_dep = COLONNE(coup.depuis);
    int ligne_arr = LIGNE(coup.vers),   col_arr = COLONNE(coup.vers);
    int delta_ligne = ligne_arr - ligne_dep;
    int delta_col   = col_arr  - col_dep;

    if (piece_jouee == 'P' || piece_jouee == 'p') {
        return true; // La validation complète du déplacement du pion (avancement, captures) est faite dans case_attaquee() pour éviter la redondance
    }

    if (piece_jouee == 'R' || piece_jouee == 'r') {
        return true; // La validation complète du déplacement de la tour (glissement sur lignes/colonnes) est faite dans case_attaquee() pour éviter la redondance
    }

    if (piece_jouee == 'B' || piece_jouee == 'b') {
        return true; // La validation complète du déplacement du fou (glissement en diagonale) est faite dans case_attaquee() pour éviter la redondance
    }

    if (piece_jouee == 'Q' || piece_jouee == 'q') {
        return true; // La validation complète du déplacement de la dame (glissement sur lignes/colonnes et diagonales) est faite dans case_attaquee() pour éviter la redondance
    }

    if (piece_jouee == 'N' || piece_jouee == 'n') {
        // Le cavalier fait un saut en L : 2 cases dans une direction + 1 case perpendiculaire
        if ((abs(delta_ligne) == 2 && (abs(delta_col) == 1|| abs(delta_col) == 7 )) || (abs(delta_ligne) == 1 && (abs(delta_col) == 2|| abs(delta_col) == 6 )))
            return true;
        return false;
    }

    if (piece_jouee == 'K' || piece_jouee == 'k') {
        // --- Roque : vérification des cases libres et non-attaquées ---
        if (piece_jouee == 'K' && coup.depuis == 60) {
            if (coup.vers == 62 && etat->roque_blanc_petit &&
                etat->plateau[61] == VIDE && etat->plateau[62] == VIDE &&
                !case_attaquee(etat, 60, 1) && !case_attaquee(etat, 61, 1) &&
                !case_attaquee(etat, 62, 1)) return true;
            if (coup.vers == 58 && etat->roque_blanc_grand &&
                etat->plateau[59] == VIDE && etat->plateau[58] == VIDE && etat->plateau[57] == VIDE &&
                !case_attaquee(etat, 60, 1) && !case_attaquee(etat, 59, 1) &&
                !case_attaquee(etat, 58, 1)) return true;
        }
        if (piece_jouee == 'k' && coup.depuis == 4) {
            if (coup.vers == 6 && etat->roque_noir_petit &&
                etat->plateau[5] == VIDE && etat->plateau[6] == VIDE &&
                !case_attaquee(etat, 4, 0) && !case_attaquee(etat, 5, 0) &&
                !case_attaquee(etat, 6, 0)) return true;
            if (coup.vers == 2 && etat->roque_noir_grand &&
                etat->plateau[3] == VIDE && etat->plateau[2] == VIDE && etat->plateau[1] == VIDE &&
                !case_attaquee(etat, 4, 0) && !case_attaquee(etat, 3, 0) &&
                !case_attaquee(etat, 2, 0)) return true;
        }
    }
    return false;
}

// Vérifie qu'un coup est entièrement légal (pseudo-légal + ne laisse pas le roi en échec)
bool est_legal(Etat* etat, Coup coup) {
    if (!est_pseudo_legal(etat, coup)) return false;

    int couleur_joueur = etat->trait;
    Historique hist = jouer_coup(etat, coup);
    bool ok = !roi_en_echec(etat, couleur_joueur);
    annuler_coup(etat, coup, hist);
    return ok;
}

// ======================================================================================================================================
// GÉNÉRATION DE COUPS
// ======================================================================================================================================~

// Génère tous les coups pseudo-légaux (sans vérifier l'échec du roi)
void generer_coups_pseudo_legaux(Etat* etat, ListeCoups* liste) {
    liste->nombre = 0;

    for (int case_dep = 0; case_dep < 64; case_dep++) {
        char piece_jouee = etat->plateau[case_dep];
        if (piece_jouee == VIDE || couleur_piece(piece_jouee) != etat->trait) continue;

        int ligne_dep = LIGNE(case_dep);
        int col_dep   = COLONNE(case_dep);

        if (piece_jouee == 'P' || piece_jouee == 'p') {
            int couleur = (piece_jouee == 'P') ? 0 : 1;
            int direction = (piece_jouee == 'P') ? -1 : 1;
            int ligne_depart = (piece_jouee == 'P') ? 6 :  1;
            int ligne_arr = ligne_dep + direction;

            // Avance simple (hors promotion)
            int col_arr = col_dep;
            int case_arr = CASE(ligne_arr, col_arr);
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

             // Promotions (avancement ou captures)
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
        if (piece_jouee == 'K' || piece_jouee == 'k') {
            // Déplacements normaux (une case dans toutes les directions)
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
            // Roques (la légalité complète est vérifiée dans est_pseudo_legal)
            if (piece_jouee == 'K' && case_dep == 60) {
                if (etat->roque_blanc_petit) liste->coups[liste->nombre++] = (Coup){60, 62,'\0'};
                if (etat->roque_blanc_grand) liste->coups[liste->nombre++] = (Coup){60, 58,'\0'};
            }
            if (piece_jouee == 'k' && case_dep == 4) {
                if (etat->roque_noir_petit)  liste->coups[liste->nombre++] = (Coup){4, 6,'\0'};
                if (etat->roque_noir_grand)  liste->coups[liste->nombre++] = (Coup){4, 2,'\0'};
            }
        }
    }
}

// Filtre la liste pour ne garder que les coups légaux (roi non en échec après le coup)
void filtrer_coups_legaux(Etat* etat, ListeCoups* liste) {
    int nb_legaux = 0;
    for (int i = 0; i < liste->nombre; i++) {
        if (est_legal(etat, liste->coups[i]))
            liste->coups[nb_legaux++] = liste->coups[i];
    }
    liste->nombre = nb_legaux;
}

// ======================================================================================================================================
// TRI DES COUPS
// ======================================================================================================================================

// Calcule un score pour trier un coup : les meilleurs candidats en premier
// accélère la recherche en provoquant des coupures alpha-beta plus tôt
int score_tri_coup(Etat* etat, Coup coup, int profondeur, InfoRecherche* info, Coup meilleur_tt) {
    // 1. Coup de la table de transposition → priorité absolue
    if (meilleur_tt.depuis == coup.depuis && meilleur_tt.vers == coup.vers)
        return 100000;

    char piece_capturee = etat->plateau[coup.vers];
    char piece_jouee    = etat->plateau[coup.depuis];

    // 2. MVV-LVA : capturer la pièce la plus précieuse avec la moins précieuse
    if (piece_capturee != VIDE) {
        int valeur_victime   = abs(valeur_piece(piece_capturee));
        int valeur_attaquant = abs(valeur_piece(piece_jouee));
        return 10000 + valeur_victime * 10 - valeur_attaquant / 10;
    }

    // 3. Coups tueurs : coups non-capture qui ont récemment causé une coupure beta
    if (profondeur < PROFONDEUR_MAX) {
        if (info->coups_tueurs[profondeur][0].depuis == coup.depuis &&
            info->coups_tueurs[profondeur][0].vers   == coup.vers) return 9000;
        if (info->coups_tueurs[profondeur][1].depuis == coup.depuis &&
            info->coups_tueurs[profondeur][1].vers   == coup.vers) return 8000;
    }

    // 4. Heuristique historique : score cumulé d'efficacité du coup
    return info->historique[coup.depuis][coup.vers];
}

// Tri par sélection : place le meilleur coup non-trié en tête à chaque itération
void trier_coups(Etat* etat, ListeCoups* liste, int profondeur,InfoRecherche* info, Coup meilleur_tt) {
    for (int i = 0; i < liste->nombre - 1; i++) {
        int meilleur_index = i;
        int meilleur_score = score_tri_coup(etat, liste->coups[i], profondeur, info, meilleur_tt);
        for (int j = i + 1; j < liste->nombre; j++) {
            int score = score_tri_coup(etat, liste->coups[j], profondeur, info, meilleur_tt);
            if (score > meilleur_score) {
                meilleur_score = score;
                meilleur_index = j;
            }
        }
        if (meilleur_index != i) {
            Coup tmp                    = liste->coups[i];
            liste->coups[i]             = liste->coups[meilleur_index];
            liste->coups[meilleur_index] = tmp;
        }
    }
}

// ======================================================================================================================================
// ÉVALUATION STATIQUE
// ======================================================================================================================================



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
    if (piece == 'P' || piece == 'p') return signe * (100 + PST_PION[sq]);
    if (piece == 'N' || piece == 'n') return signe * (320 + PST_CAVALIER[sq]);
    if (piece == 'B' || piece == 'b') return signe * (330 + PST_FOU[sq]);
    if (piece == 'R' || piece == 'r') return signe * (500 + PST_TOUR[sq]);
    if (piece == 'Q' || piece == 'q') return signe * (900 + PST_DAME[sq]);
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

// ======================================================================================================================================
// RECHERCHE NEGAMAX + ÉLAGAGE ALPHA-BETA
// ======================================================================================================================================

int quiescence(Etat* etat, int alpha, int beta) {
    int score = evaluer_position(etat);
    if (score >= beta) return beta;
    if (score > alpha)  alpha = score;

    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);

    for (int i = 0; i < liste.nombre; i++) {
        Coup c = liste.coups[i];
        if (etat->plateau[c.vers] == VIDE && !c.promotion) continue;  // filtre avant de jouer

        int couleur = couleur_piece(etat->plateau[c.depuis]);
        Historique hist = jouer_coup(etat, c);
        if (roi_en_echec(etat, couleur)) {
            annuler_coup(etat, c, hist);
            continue;  // coup illégal (expose le roi), on ne pénalise pas mais on n'explore pas
        }
        int score_capture = -quiescence(etat, -beta, -alpha);
        annuler_coup(etat, c, hist);

        if (score_capture >= beta) return beta;
        if (score_capture > alpha) alpha = score_capture;
    }

    return alpha;
}

int negamax(Etat* etat, int profondeur, int alpha, int beta, InfoRecherche* info) {
    uint64_t cle_position = etat->hash; // Hash déjà à jour, pas besoin de recalculer
    int alpha_initial = alpha;          // Sauvegarde pour déterminer le type de borne TT

    // --- Consultation de la table de transposition ---
    int score_cache;
    Coup meilleur_coup_cache = {-1, -1};
    if (tt_chercher(cle_position, profondeur, alpha, beta, &score_cache, &meilleur_coup_cache))
        return score_cache; // Position déjà analysée à profondeur suffisante

    // --- Nœud feuille : évaluation statique ---
    if (profondeur == 0) return quiescence(etat, alpha, beta);

    // --- Génération et filtrage des coups légaux ---
    ListeCoups liste;
    generer_coups_pseudo_legaux(etat, &liste);


    // --- Fin de partie ---
    if (liste.nombre == 0) {
        if (roi_en_echec(etat, etat->trait))
            return -20000 + (PROFONDEUR_MAX - profondeur); // Mat : score proportionnel à la rapidité
        return 0; // Pat
    }

    int nb_legaux = 0;

    // --- Tri des coups pour maximiser les coupures alpha-beta ---
    trier_coups(etat, &liste, profondeur, info, meilleur_coup_cache);

    int meilleur_score = -INFINI;
    Coup meilleur_coup = liste.coups[0];

    for (int i = 0; i < liste.nombre; i++) {
        Coup coup_teste   = liste.coups[i];
        Historique hist   = jouer_coup(etat, coup_teste);
        if (roi_en_echec(etat, etat->trait)) {
            annuler_coup(etat, coup_teste, hist);
            continue; // Coup illégal (expose le roi), on ne pénalise pas mais on n'explore pas
        }
        int score         = -negamax(etat, profondeur - 1, -beta, -alpha, info);
        annuler_coup(etat, coup_teste, hist);

        if (score > meilleur_score) {
            meilleur_score = score;
            meilleur_coup  = coup_teste;
        }
        if (score > alpha) alpha = score;

        // Coupure beta : l'adversaire éviterait cette ligne, inutile d'explorer davantage
        if (alpha >= beta) {
            // Mise à jour des heuristiques pour les coups silencieux (non-captures)
            if (profondeur < PROFONDEUR_MAX && hist.piece_capturee == VIDE) {
                // Ce coup est un "tueur" : mémorise-le pour le trier en priorité aux prochaines positions
                if (!(info->coups_tueurs[profondeur][0].depuis == coup_teste.depuis &&
                      info->coups_tueurs[profondeur][0].vers   == coup_teste.vers)) {
                    info->coups_tueurs[profondeur][1] = info->coups_tueurs[profondeur][0];
                    info->coups_tueurs[profondeur][0] = coup_teste;
                }
            }
            // Récompense ce coup dans l'historique global
            info->historique[coup_teste.depuis][coup_teste.vers] += profondeur * profondeur;
            break;
        }
    }

    // --- Stockage dans la TT avec le bon type de borne ---
    TypeBorne type_borne = (meilleur_score <= alpha_initial) ? BORNE_SUP   // N'a pas battu alpha
                         : (meilleur_score >= beta)          ? BORNE_INF   // Coupure beta
                                                             : EXACT;
    tt_stocker(cle_position, profondeur, meilleur_score, type_borne, meilleur_coup);

    return meilleur_score;
}

// Trouve le meilleur coup pour le camp à jouer à la profondeur donnée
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
    if (liste.nombre == 0) return (Coup){-1, -1,'\0'}; // Aucun coup légal trouvé

    Coup meilleur = liste.coups[0];

    // Approfondissement itératif : profondeur 1 → profondeur_max
    for (int profondeur = 1; profondeur <= profondeur_max; profondeur++) {

        clock_t debut_ms = clock();

        // Le meilleur coup de l'itération précédente est déjà dans la TT,
        // trier_coups() le placera automatiquement en tête via meilleur_coup_cache
        Coup meilleur_iter  = liste.coups[0];
        int  meilleur_score = -INFINI;

        // Tri initial à cette profondeur (exploite la TT de l'itération précédente)
        Coup coup_tt = {-1, -1};
        int  score_cache;
        tt_chercher(etat->hash, profondeur, -INFINI, INFINI, &score_cache, &coup_tt);
        trier_coups(etat, &liste, profondeur, &info, coup_tt);

        for (int i = 0; i < liste.nombre; i++) {
            Coup coup_teste = liste.coups[i];
            Historique hist = jouer_coup(etat, coup_teste);
            int score = -negamax(etat, profondeur - 1, -INFINI - meilleur_score, -meilleur_score, &info);
            annuler_coup(etat, coup_teste, hist);

            if (score > meilleur_score) {
                meilleur_score = score;
                meilleur_iter  = coup_teste;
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

// ======================================================================================================================================
// BOUCLE DE JEU
// ======================================================================================================================================

void boucle_jeu(char* fen, int profondeur, int couleur_ia) {
    Etat etat;
    charger_fen(&etat, fen);

    printf("\n");
    afficher_plateau(&etat);

    while (true) {
        if (etat.trait == couleur_ia) {
            // --- Tour de l'IA ---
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
            // --- Tour du joueur humain ---
            printf("\nTour du joueur (%s). Entrez votre coup (ex: e2e4): ",couleur_ia == 0 ? "Noir" : "Blanc");
            ListeCoups l;
            generer_coups_pseudo_legaux(&etat, &l);
            filtrer_coups_legaux(&etat, &l);
            for (int i = 0; i < l.nombre; i++) {
                char notation[6];
                printf("  %s\n", coup_en_chaine(l.coups[i], notation));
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

// Résout un problème d'échecs : affiche le meilleur coup pour la position donnée
void resoudre_probleme(char* fen, int profondeur) {
    Etat etat;
    charger_fen(&etat, fen);

    afficher_plateau(&etat);
    printf("\nTrait aux %s\n", etat.trait == 0 ? "blancs" : "noirs");
    printf("Recherche a profondeur %d...\n", profondeur);

    Coup solution = trouver_meilleur_coup(&etat, profondeur);

    if (solution.depuis == -1) {
        printf("\nAucun coup trouve!\n");
        return;
    }

    char notation[6];
    printf("\nSolution: %s\n", coup_en_chaine(solution, notation));
    jouer_coup(&etat, solution);
    printf("\nApres le coup:\n");
    afficher_plateau(&etat);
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
    filtrer_coups_legaux(etat, &liste);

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

// ======================================================================================================================================
// MAIN
// ======================================================================================================================================

int main() {
    init_zobrist();

    // Exemple : perft depuis la position de départ standard
    perft_divise("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 1 1", 7);

    // Ou la partie normale :
    // boucle_jeu("8/8/8/8/8/8/8/R5R1 w - - 0 1", 9, 1);
    return 0;
}


/// Doit ajouter les promotions pour pouvoir jouer contre d'autre moteur (ou pour résoudre des problèmes d'échecs avec promotion). La validation complète de la promotion doit être intégrée dans est_pseudo_legal() et case_attaquee(), et la génération de coups doit inclure les promotions possibles (par exemple, e7e8Q, e7e8R, e7e8B, e7e8N).
/// Si veut tester contre moteur sans nouvelle regle doit ajouter les anciennes commandes de déplacement des pièces et les règles de base (pas de wrap horizontal, pas de capture à travers les bords, etc.) dans les fonctions est_pseudo_legal() et case_attaquee(), et ajuster la génération de coups en conséquence.
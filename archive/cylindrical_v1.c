#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#endif

// ======================================================================================================================================
// CONSTANTS AND MACROS
// ======================================================================================================================================

#define TT_SIZE      1048576   // 2^20 entries in the transposition table
#define EMPTY        '.'       // Empty square on the board
#define INF_SCORE    1000000   // "Infinite" score for the alpha-beta bounds
#define MAX_DEPTH 100          // Maximum search depth
#define MAX_MOVES    256       // Maximum number of legal moves in a position

// Conversion between (row/column) coordinates and linear index 0-63
#define SQUARE(row, col)  ((row) * 8 + (col))
#define ROW_OF(index)     ((index) / 8)
#define COL_OF(index)     ((index) % 8)

// ======================================================================================================================================
// DATA STRUCTURES
// ======================================================================================================================================

// Kind of transposition table entry:
// EXACT    = exact score found
// LOWER_BOUND = guaranteed minimum score (beta cutoff)
// UPPER_BOUND = guaranteed maximum score (alpha cutoff)
typedef enum { EXACT, LOWER_BOUND, UPPER_BOUND } BoundType;

// Everything that must be saved to be able to undo a move
typedef struct {
    char captured_piece;          // Captured piece (EMPTY for a quiet move)
    int  castle_white_kingside;   // Castling rights before the move
    int  castle_white_queenside;
    int  castle_black_kingside;
    int  castle_black_queenside;
    int  white_king_sq;           // King positions before the move
    int  black_king_sq;
    int  material_score;          // Material score before the move
    int  castle_rook_from;        // Squares of the rook moved by castling (-1 if not castling)
    int  castle_rook_to;
    char castle_rook_piece;       // Value of the moved rook
    int prev_en_passant_sq;       // En passant square before the move (-1 if not available)
    int ep_captured_pawn_sq;    // Square of the pawn captured en passant (if applicable)
    uint64_t hash;                // Zobrist hash before the move (for O(1) restore)
} Undo;

// A transposition table entry (cache of already searched positions)
typedef struct {
    uint64_t zobrist_key;  // Zobrist key to detect collisions
    int      depth;        // Depth at which this score was computed
    int      score;
    BoundType bound_type;
    int      move_from;    // Best move found (origin square...)
    int      move_to;      // ...and destination square)
} TTEntry;

// Full game state at a given moment
typedef struct {
    char     board[64];           // Pieces on the 64 squares
    int      side_to_move;        // Side to move: 0 = white, 1 = black
    int      castle_white_kingside; // Castling rights still available
    int      castle_white_queenside;
    int      castle_black_kingside;
    int      castle_black_queenside;
    int      white_king_sq;       // Cached king positions (avoids scanning the whole board)
    int      black_king_sq;
    int      material_score;      // Sum of piece values (updated on every move)
    int      en_passant_sq;           // Target square for en passant capture (-1 if not available)
    uint64_t hash;                // Current Zobrist hash (updated incrementally)
} GameState;

// A move: origin square and destination square
typedef struct {
    int from;
    int to;
    char promotion;  // 'Q', 'R', 'B', 'N' or '\0'
} Move;

// List of moves generated for a position
typedef struct {
    Move moves[MAX_MOVES];
    int  count;
} MoveList;

// Heuristics to order moves and speed up the search
typedef struct {
    Move killer_moves[MAX_DEPTH][2]; // Moves that recently caused a beta cutoff
    int  history[64][64];                 // Cumulative effectiveness score of each move
} SearchInfo;

// ======================================================================================================================================
// GLOBAL VARIABLES
// ======================================================================================================================================

TTEntry transposition_table[TT_SIZE];
uint64_t zobrist_pieces[12][64];  // One random key per (piece type × square)
uint64_t zobrist_castling[4];     // One key per castling right (kingside/queenside × white/black)
uint64_t zobrist_white_to_move;   // Key XORed in when it is white to move
uint64_t zobrist_en_passant[8];      // One key per possible en passant file (0-7), XORed in if the en passant square is active

// ======================================================================================================================================
// UTILITIES
// ======================================================================================================================================

char to_lower(char c) {
    if (c >= 'A' && c <= 'Z') return c + ('a' - 'A');
    return c;
}

char to_upper(char c) {
    if (c >= 'a' && c <= 'z') return c - ('a' - 'A');
    return c;
}

bool is_upper(char c) {
    return (c >= 'A' && c <= 'Z');
}

// Returns the color of a piece: 0 = white, 1 = black, -1 = empty square
int piece_color(char piece) {
    if (piece >= 'A' && piece <= 'Z') return 0; // Uppercase = white
    if (piece >= 'a' && piece <= 'z') return 1; // Lowercase = black
    return -1;
}

// Centipawn value of a piece (positive for white, negative for black)
int piece_value(char piece) {
    switch(piece) {
        case 'P': return  100;  case 'N': return  325;  case 'B': return  400;
        case 'R': return  500;  case 'Q': return  1100;  case 'K': return  20000;
        case 'p': return -100;  case 'n': return -325;  case 'b': return -400;
        case 'r': return -500;  case 'q': return -1100;  case 'k': return -20000;
        default:  return 0;
    }
}

// Index of the piece in the Zobrist table (0-11)
int piece_index(char piece) {
    switch(piece) {
        case 'P': return 0; case 'N': return 1; case 'B': return 2;
        case 'R': return 3; case 'Q': return 4; case 'K': return 5;
        case 'p': return 6; case 'n': return 7; case 'b': return 8;
        case 'r': return 9; case 'q': return 10; case 'k': return 11;
        default:  return -1;
    }
}

// Converts a move to algebraic notation (e.g. e2e4)
char* move_to_string(Move move, char* buffer) {
    buffer[0] = 'a' + COL_OF(move.from);
    buffer[1] = '8' - ROW_OF(move.from);
    buffer[2] = 'a' + COL_OF(move.to);
    buffer[3] = '8' - ROW_OF(move.to);
    if (move.promotion) {
        buffer[4] = move.promotion;
        buffer[5] = '\0';
    } else {
        buffer[4] = '\0';
    }
    return buffer;
}

// Converts a text input (e.g. "e2e4") into a Move struct
Move string_to_move(char notation[5]) {
    Move move;
    move.from = SQUARE('8' - notation[1], notation[0] - 'a');
    move.to     = SQUARE('8' - notation[3], notation[2] - 'a');
    move.promotion = (notation[4] != '\0') ? notation[4] : '\0';
    return move;
}

// ======================================================================================================================================
// ZOBRIST HASHING
// ======================================================================================================================================

// Initializes all random keys and clears the transposition table
void init_zobrist() {
    memset(transposition_table, 0, sizeof(transposition_table));
    srand(12345); // Fixed seed for reproducible games

    for (int type = 0; type < 12; type++)
        for (int sq_index = 0; sq_index < 64; sq_index++)
            zobrist_pieces[type][sq_index] = ((uint64_t)rand() << 32) | rand();

    for (int i = 0; i < 4; i++)
        zobrist_castling[i] = ((uint64_t)rand() << 32) | rand();

    zobrist_white_to_move = ((uint64_t)rand() << 32) | rand();
    for (int col = 0; col < 8; col++)
        zobrist_en_passant[col] = ((uint64_t)rand() << 32) | rand();
}

// Computes the Zobrist hash from scratch (only used at initialization).
// During search, the hash is updated incrementally in make_move().
uint64_t compute_hash(GameState* state) {
    uint64_t hash = 0;

    // XOR of every piece on the board
    for (int sq_index = 0; sq_index < 64; sq_index++) {
        int idx = piece_index(state->board[sq_index]);
        if (idx >= 0) hash ^= zobrist_pieces[idx][sq_index];
    }

    // Castling rights are part of the position: two identical positions
    // with different castling rights must have different hashes
    if (state->castle_white_kingside) hash ^= zobrist_castling[0];
    if (state->castle_white_queenside) hash ^= zobrist_castling[1];
    if (state->castle_black_kingside) hash ^= zobrist_castling[2];
    if (state->castle_black_queenside) hash ^= zobrist_castling[3];

    // The side to move is also part of the position
    if (state->side_to_move == 0) hash ^= zobrist_white_to_move;
    if (state->en_passant_sq != -1) hash ^= zobrist_en_passant[COL_OF(state->en_passant_sq)];

    return hash;
}

// ======================================================================================================================================
// TRANSPOSITION TABLE
// ======================================================================================================================================

// Looks up a position in the cache. Returns true if the score can be reused.
bool tt_probe(uint64_t key, int depth, int alpha, int beta, int* found_score, Move* best_move) {
    TTEntry entry = transposition_table[key % TT_SIZE];

    // Checks that this really is the same position (not a collision) and that
    // the search depth is sufficient for it to be reused
    if (entry.zobrist_key == key && entry.depth >= depth) {

        // Retrieves the best known move to guide ordering (even if the score is not reusable)
        if (entry.move_from >= 0) {
            best_move->from = entry.move_from;
            best_move->to         = entry.move_to;
        }

        // Exact score: can be returned directly
        if (entry.bound_type == EXACT) {
            *found_score = entry.score;
            return true;
        }
        // Lower bound: if even the minimum score exceeds beta, cutoff is guaranteed
        if (entry.bound_type == LOWER_BOUND && entry.score >= beta) {
            *found_score = entry.score;
            return true;
        }
        // Upper bound: if even the maximum score does not exceed alpha, cutoff is guaranteed
        if (entry.bound_type == UPPER_BOUND && entry.score <= alpha) {
            *found_score = entry.score;
            return true;
        }
    }
    return false;
}

// Stores the result of a search in the cache
void tt_store(uint64_t key, int depth, int score,BoundType bound_type, Move best_move) {
    int index = key % TT_SIZE;
    TTEntry* entry = &transposition_table[index];

    // Only replace if the slot is empty, it is the same position,
    // or the new search is deeper (hence more reliable)
    if (entry->zobrist_key == 0 || entry->zobrist_key == key || depth >= entry->depth) {
        entry->zobrist_key = key;
        entry->depth        = depth;
        entry->score        = score;
        entry->bound_type   = bound_type;
        entry->move_from = best_move.from;
        entry->move_to      = best_move.to;
    }
}

// ======================================================================================================================================
// INITIALIZATION AND FEN LOADING
// ======================================================================================================================================

// Initializes a game from the standard starting position
void init_game(GameState* state) {
    char start_position[64] = {
        'r','n','b','q','k','b','n','r',
        'p','p','p','p','p','p','p','p',
        '.','.','.','.','.','.','.','.',
        '.','.','.','.','.','.','.','.',
        '.','.','.','.','.','.','.','.',
        '.','.','.','.','.','.','.','.',
        'P','P','P','P','P','P','P','P',
        'R','N','B','Q','K','B','N','R'
    };

    for (int i = 0; i < 64; i++) state->board[i] = start_position[i];

    state->side_to_move     = 0; // White moves first
    state->castle_white_kingside = state->castle_white_queenside = 1;
    state->castle_black_kingside = state->castle_black_queenside = 1;
    state->white_king_sq    = 60; // e1
    state->black_king_sq    = 4;  // e8
    state->en_passant_sq = -1; // No en passant square at the start

    // Compute the initial material score (sum of all pieces)
    state->material_score = 0;
    for (int i = 0; i < 64; i++)
        state->material_score += piece_value(state->board[i]);

    state->hash = compute_hash(state);
}

// Loads a position from a FEN string (standard chess format)
void load_fen(GameState* state, char* fen) {
    for (int i = 0; i < 64; i++) state->board[i] = '.';
    state->castle_white_kingside = state->castle_white_queenside = 0;
    state->castle_black_kingside = state->castle_black_queenside = 0;

    // --- Part 1: piece placement ---
    int sq_index = 0, pos = 0;
    while (fen[pos] && fen[pos] != ' ' && sq_index < 64) {
        if (fen[pos] >= '1' && fen[pos] <= '8') {
            sq_index += fen[pos] - '0'; // Digit = N consecutive empty squares
        } else if (fen[pos] != '/') {
            state->board[sq_index++] = fen[pos];
        }
        pos++;
    }

    // --- Part 2: side to move (w = white, b = black) ---
    while (fen[pos] == ' ') pos++;
    state->side_to_move = (fen[pos] == 'w') ? 0 : 1;

    // --- Part 3: castling rights (e.g. "KQkq" or "-") ---
    while (fen[pos] && fen[pos] != ' ') pos++;
    while (fen[pos] == ' ') pos++;
    while (fen[pos] && fen[pos] != ' ') {
        if (fen[pos] == 'K') state->castle_white_kingside = 1;
        if (fen[pos] == 'Q') state->castle_white_queenside = 1;
        if (fen[pos] == 'k') state->castle_black_kingside = 1;
        if (fen[pos] == 'q') state->castle_black_queenside = 1;
        pos++;
    }

    // --- Part 4: en passant (e.g. "e3" or "-") ---
    while (fen[pos] == ' ') pos++;
    state->en_passant_sq = -1;
    if (fen[pos] && fen[pos] != '-' && fen[pos] >= 'a' && fen[pos] <= 'h') {
        int ep_col   = fen[pos]     - 'a';
        int ep_row = '8' - fen[pos + 1];
        state->en_passant_sq = SQUARE(ep_row, ep_col);
    }
    // --- Recompute the caches ---
    state->white_king_sq = state->black_king_sq = -1;
    state->material_score = 0;
    for (int sq_i = 0; sq_i < 64; sq_i++) {
        if (state->board[sq_i] == 'K') state->white_king_sq = sq_i;
        if (state->board[sq_i] == 'k') state->black_king_sq   = sq_i;
        state->material_score += piece_value(state->board[sq_i]);
    }

    state->hash = compute_hash(state);
}

// Prints the board to the terminal
void print_board(GameState* state) {
    printf("  a b c d e f g h\n");
    for (int row = 0; row < 8; row++) {
        printf("%d ", 8 - row);
        for (int col = 0; col < 8; col++)
            printf("%c ", state->board[row * 8 + col]);
        printf("%d\n", 8 - row);
    }
    printf("  a b c d e f g h\n");
}

// ======================================================================================================================================
// MAKE AND UNMAKE A MOVE
// ======================================================================================================================================

// Plays a move on the state, returns an Undo record so it can be undone
Undo make_move(GameState* state, Move move) {
    Undo undo;
    char moved_piece = state->board[move.from];

    // Full save of the irreversible state before modifying anything
    undo.captured_piece         = state->board[move.to];
    undo.castle_white_kingside  = state->castle_white_kingside;
    undo.castle_white_queenside = state->castle_white_queenside;
    undo.castle_black_kingside  = state->castle_black_kingside;
    undo.castle_black_queenside = state->castle_black_queenside;
    undo.white_king_sq          = state->white_king_sq;
    undo.black_king_sq          = state->black_king_sq;
    undo.material_score         = state->material_score;
    undo.castle_rook_from = -1;
    undo.castle_rook_to = -1;
    undo.castle_rook_piece      = EMPTY;
    undo.hash                   = state->hash; // O(1) snapshot of the current hash
    undo.prev_en_passant_sq = state->en_passant_sq; // Save the en passant square before the move
    undo.ep_captured_pawn_sq = -1; // Initialize the pawn square

    // ----------------------------------------------------------------------------------------------------------------------------------
    // Incremental Zobrist hash update
    // Every change is reflected by an XOR, which is self-inverse
    // ----------------------------------------------------------------------------------------------------------------------------------
    uint64_t new_hash = state->hash;

    // 1. Switch side to move: XOR the side key
    new_hash ^= zobrist_white_to_move;

    // 2. Remove castling rights BEFORE the change (to XOR them correctly)
    if (state->castle_white_kingside) new_hash ^= zobrist_castling[0];
    if (state->castle_white_queenside) new_hash ^= zobrist_castling[1];
    if (state->castle_black_kingside) new_hash ^= zobrist_castling[2];
    if (state->castle_black_queenside) new_hash ^= zobrist_castling[3];
    if (state->en_passant_sq != -1) new_hash ^= zobrist_en_passant[COL_OF(state->en_passant_sq)];
    // 3. Remove the piece from its origin square
    new_hash ^= zobrist_pieces[piece_index(moved_piece)][move.from];

    // 4. Remove the captured piece (if any)
    if (undo.captured_piece != EMPTY) {
        int capture_idx = piece_index(undo.captured_piece);
        if (capture_idx >= 0) new_hash ^= zobrist_pieces[capture_idx][move.to];
        state->material_score -= piece_value(undo.captured_piece);
    }
    // En passant: the captured pawn is NOT on move.to but on the attacking pawn's rank
    if ((moved_piece == 'P' || moved_piece == 'p')
        && undo.captured_piece == EMPTY
        && move.to == state->en_passant_sq
        && COL_OF(move.to) != COL_OF(move.from))
        {
        int pawn_sq  = move.to + ((moved_piece == 'P') ? 8 : -8);
        char captured_pawn = state->board[pawn_sq];
        undo.ep_captured_pawn_sq = pawn_sq;
        new_hash ^= zobrist_pieces[piece_index(captured_pawn)][pawn_sq];
        state->material_score -= piece_value(captured_pawn);
        state->board[pawn_sq] = EMPTY;
    }


    // 5. Place the piece on its destination square
    new_hash ^= zobrist_pieces[piece_index(moved_piece)][move.to];

    char final_piece = moved_piece;
    if (move.promotion) {
        final_piece = (piece_color(moved_piece) == 0)
                       ? to_upper(move.promotion)
                       : to_lower(move.promotion);
        new_hash ^= zobrist_pieces[piece_index(moved_piece)][move.to];
        new_hash ^= zobrist_pieces[piece_index(final_piece)][move.to];
        state->material_score += piece_value(final_piece) - piece_value(moved_piece);
    }

    // ----------------------------------------------------------------------------------------------------------------------------------
    // Update castling rights if a key piece moves
    // ----------------------------------------------------------------------------------------------------------------------------------
    if (moved_piece == 'K') state->castle_white_kingside = state->castle_white_queenside = 0;
    if (moved_piece == 'k') state->castle_black_kingside = state->castle_black_queenside = 0;
    if (moved_piece == 'R') {
        if (move.from == 63) state->castle_white_kingside = 0; // Rook h1
        if (move.from == 56) state->castle_white_queenside = 0; // Rook a1
    }
    if (moved_piece == 'r') {
        if (move.from == 7)    state->castle_black_kingside = 0; // Rook h8
        if (move.from == 0)    state->castle_black_queenside = 0; // Rook a8
    }

    // ----------------------------------------------------------------------------------------------------------------------------------
    // Special case: castling → also move the rook manually
    // ----------------------------------------------------------------------------------------------------------------------------------
    if (moved_piece == 'K' && move.from == 60 && abs(move.to - move.from) == 2) {
        if (move.to == 62) { undo.castle_rook_from = 63; undo.castle_rook_to = 61; } // Kingside castling
        else                 { undo.castle_rook_from = 56; undo.castle_rook_to = 59; } // Queenside castling
    }
    if (moved_piece == 'k' && move.from == 4 && abs(move.to - move.from) == 2) {
        if (move.to == 6)    { undo.castle_rook_from = 7;        undo.castle_rook_to = 5; }
        else                 { undo.castle_rook_from = 0;        undo.castle_rook_to = 3; }
    }
    if (undo.castle_rook_from != -1) {
        undo.castle_rook_piece = state->board[undo.castle_rook_from];
        // 6. Update the hash for the castling rook's move
        new_hash ^= zobrist_pieces[piece_index(undo.castle_rook_piece)][undo.castle_rook_from];
        new_hash ^= zobrist_pieces[piece_index(undo.castle_rook_piece)][undo.castle_rook_to];
        state->board[undo.castle_rook_to] = undo.castle_rook_piece;
        state->board[undo.castle_rook_from]         = EMPTY;
    }

    // 7. Add the new castling rights to the hash
    if (state->castle_white_kingside) new_hash ^= zobrist_castling[0];
    if (state->castle_white_queenside) new_hash ^= zobrist_castling[1];
    if (state->castle_black_kingside) new_hash ^= zobrist_castling[2];
    if (state->castle_black_queenside) new_hash ^= zobrist_castling[3];

    // ----------------------------------------------------------------------------------------------------------------------------------
    // Apply the main move
    // ----------------------------------------------------------------------------------------------------------------------------------
    if (moved_piece == 'K') state->white_king_sq = move.to;
    if (moved_piece == 'k') state->black_king_sq = move.to;

    state->board[move.to]      = final_piece;
    state->board[move.from] = EMPTY;

    state->en_passant_sq = -1;
    if ((moved_piece == 'P' || moved_piece == 'p') && abs(move.to - move.from) == 16) {
        state->en_passant_sq = (move.from + move.to) / 2;
        new_hash ^= zobrist_en_passant[COL_OF(state->en_passant_sq)];
    }

    state->hash = new_hash;
    state->side_to_move ^= 1; // Switch sides
    return undo;
}

// Undoes a move by restoring the previous state exactly
void unmake_move(GameState* state, Move move, Undo undo) {
    char from_piece;
    if (move.promotion) {
        from_piece = is_upper(move.promotion) ? 'P' : 'p';
    }
    else {
        from_piece = state->board[move.to];
    }


    // Put the piece back on its origin square
    state->board[move.from] = from_piece;
    state->board[move.to]      = undo.captured_piece;

    // If it was castling, put the rook back
    if (undo.castle_rook_from != -1) {
        state->board[undo.castle_rook_from]         = undo.castle_rook_piece;
        state->board[undo.castle_rook_to] = EMPTY;
    }

    // Put back the pawn captured en passant
    if (undo.ep_captured_pawn_sq >= 0) {
        char restored_pawn = (from_piece == 'P') ? 'p' : 'P';
        state->board[undo.ep_captured_pawn_sq] = restored_pawn;
    }


    // Full restore of the irreversible state
    state->castle_white_kingside = undo.castle_white_kingside;
    state->castle_white_queenside = undo.castle_white_queenside;
    state->castle_black_kingside = undo.castle_black_kingside;
    state->castle_black_queenside = undo.castle_black_queenside;
    state->white_king_sq    = undo.white_king_sq;
    state->black_king_sq    = undo.black_king_sq;
    state->material_score   = undo.material_score;
    state->hash             = undo.hash; // O(1) restore with no recomputation
    state->side_to_move    ^= 1;
}

// ======================================================================================================================================
// ATTACK DETECTION
// ======================================================================================================================================

// Returns true if square `target_sq` is attacked by color `attacker_color`
bool is_square_attacked(const GameState* state, int target_sq, int attacker_color) {
    int target_row = ROW_OF(target_sq);
    int target_col  = COL_OF(target_sq);

    // --- Enemy pawns ---
    // A white pawn at (r-1, c±1) attacks square (r, c) — reverse direction
    char pawn    = (attacker_color == 0) ? 'P' : 'p';
    int  pawn_dir = (attacker_color == 0) ? 1 : -1; // Direction the pawn attacks from
    if (state->board[SQUARE(target_row + pawn_dir, (((target_col - 1) % 8) + 8) % 8)] == pawn) return true;
    if (state->board[SQUARE(target_row + pawn_dir, (((target_col + 1) % 8) + 8) % 8)] == pawn) return true;

    // --- Enemy knights (8 L-shaped jumps) ---
    char knight = (attacker_color == 0) ? 'N' : 'n';
    int knight_jumps[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
    for (int i = 0; i < 8; i++) {
        int jump_row = target_row + knight_jumps[i][0];
        int jump_col   = target_col  + knight_jumps[i][1];
        if (jump_row >= 0 && jump_row < 8 && jump_col >= -8 && jump_col <16)
            if (state->board[SQUARE(jump_row, ((jump_col % 8) + 8) % 8)] == knight) return true;
    }

    // --- Enemy king (adjacent squares) ---
    char king = (attacker_color == 0) ? 'K' : 'k';
    for (int dl = -1; dl <= 1; dl++) {
        for (int dc = -1; dc <= 1; dc++) {
            if (dl == 0 && dc == 0) continue;
            int l = target_row + dl, c = target_col + dc;
            if (l >= 0 && l < 8 && c >= -8 && c < 16)
                if (state->board[SQUARE(l, ((c % 8) + 8) % 8)] == king) return true;
        }
    }
    // --- Enemy rooks and queens (sliding along rows and columns) ---
    char rook = (attacker_color == 0) ? 'R' : 'r';
    char queen = (attacker_color == 0) ? 'Q' : 'q';
    int directions[4][2] = {{-1,0},{1,0},{0,-1},{0,1}}; // Up, Down, Left, Right
    for (int d = 0; d < 4; d++) {
        int dl = directions[d][0], dc = directions[d][1];
        for (int step = 1; step < 8; step++) {
            int l = target_row + dl * step;
            int c = target_col + dc * step;
            if (l < 0 || l >= 8 || c < -8 || c >= 16) break; // Off the board
            char encountered_piece = state->board[SQUARE(l, ((c % 8) + 8) % 8)];
            if (encountered_piece != EMPTY) {
                if (encountered_piece == rook || encountered_piece == queen) return true;
                break; // Blocked by a non-attacking piece
            }
        }
    }

    // --- Enemy bishops and queens (sliding diagonally) ---
    char bishop = (attacker_color == 0) ? 'B' : 'b';
    int diagonal_directions[4][2] = {{-1,-1},{-1,1},{1,-1},{1,1}}; // Up-Left, Up-Right, Down-Left, Down-Right
    for (int d = 0; d < 4; d++) {
        int dl = diagonal_directions[d][0], dc = diagonal_directions[d][1];
        for (int step = 1; step < 8; step++) {
            int l = target_row + dl * step;
            int c = target_col + dc * step;
            if (l < 0 || l >= 8 || c < -8 || c >= 16) break; // Off the board
            char encountered_piece = state->board[SQUARE(l, ((c % 8) + 8) % 8)];
            if (encountered_piece != EMPTY) {
                if (encountered_piece == bishop || encountered_piece == queen) return true;
                break; // Blocked by a non-attacking piece
            }
        }
    }
    return false;
}

// Returns true if the king of color `color` is in check
bool is_king_in_check(GameState* state, int color) {
    int king_sq = (color == 0) ? state->white_king_sq : state->black_king_sq;
    return king_sq >= 0 && is_square_attacked(state, king_sq, 1 - color);
}

// ======================================================================================================================================
// MOVE VALIDATION
// ======================================================================================================================================

// Checks whether a move follows the movement rules (without checking for check)
bool is_pseudo_legal(const GameState* state, Move move) {
    if (move.from < 0 || move.from >= 64 || move.to < 0 || move.to >= 64) return false;
    if (move.from == move.to) return false;

    char moved_piece = state->board[move.from];
    if (moved_piece == EMPTY || piece_color(moved_piece) != state->side_to_move) return false;
    if (piece_color(state->board[move.to]) == state->side_to_move) return false; // Cannot capture one's own piece

    int from_row = ROW_OF(move.from), from_col = COL_OF(move.from);
    int to_row = ROW_OF(move.to),       to_col = COL_OF(move.to);
    int delta_row = to_row - from_row;
    int delta_col   = to_col   - from_col;

    if (moved_piece == 'P' || moved_piece == 'p') {
        return true; // Full validation of pawn movement (pushes, captures) is done in is_square_attacked() to avoid redundancy
    }

    if (moved_piece == 'R' || moved_piece == 'r') {
        return true; // Full validation of rook movement (sliding along rows/columns) is done in is_square_attacked() to avoid redundancy
    }

    if (moved_piece == 'B' || moved_piece == 'b') {
        return true; // Full validation of bishop movement (sliding diagonally) is done in is_square_attacked() to avoid redundancy
    }

    if (moved_piece == 'Q' || moved_piece == 'q') {
        return true; // Full validation of queen movement (sliding along rows/columns and diagonals) is done in is_square_attacked() to avoid redundancy
    }

    if (moved_piece == 'N' || moved_piece == 'n') {
        // The knight makes an L-shaped jump: 2 squares in one direction + 1 square perpendicular
        if ((abs(delta_row) == 2 && (abs(delta_col) == 1|| abs(delta_col) == 7 )) || (abs(delta_row) == 1 && (abs(delta_col) == 2|| abs(delta_col) == 6 )))
            return true;
        return false;
    }

    if (moved_piece == 'K' || moved_piece == 'k') {
        // --- Castling: check that squares are empty and not attacked ---
        if (moved_piece == 'K' && move.from == 60) {
            if (move.to == 62 && state->castle_white_kingside &&
                state->board[61] == EMPTY && state->board[62] == EMPTY &&
                !is_square_attacked(state, 60, 1) && !is_square_attacked(state, 61, 1) &&
                !is_square_attacked(state, 62, 1)) return true;
            if (move.to == 58 && state->castle_white_queenside &&
                state->board[59] == EMPTY && state->board[58] == EMPTY && state->board[57] == EMPTY &&
                !is_square_attacked(state, 60, 1) && !is_square_attacked(state, 59, 1) &&
                !is_square_attacked(state, 58, 1)) return true;
        }
        if (moved_piece == 'k' && move.from == 4) {
            if (move.to == 6 && state->castle_black_kingside &&
                state->board[5] == EMPTY && state->board[6] == EMPTY &&
                !is_square_attacked(state, 4, 0) && !is_square_attacked(state, 5, 0) &&
                !is_square_attacked(state, 6, 0)) return true;
            if (move.to == 2 && state->castle_black_queenside &&
                state->board[3] == EMPTY && state->board[2] == EMPTY && state->board[1] == EMPTY &&
                !is_square_attacked(state, 4, 0) && !is_square_attacked(state, 3, 0) &&
                !is_square_attacked(state, 2, 0)) return true;
        }
    }
    return false;
}

// Checks that a move is fully legal (pseudo-legal + does not leave the king in check)
bool is_legal(GameState* state, Move move) {
    if (!is_pseudo_legal(state, move)) return false;

    int player_color = state->side_to_move;
    Undo undo = make_move(state, move);
    bool ok = !is_king_in_check(state, player_color);
    unmake_move(state, move, undo);
    return ok;
}

// ======================================================================================================================================
// MOVE GENERATION
// ======================================================================================================================================~

// Generates all pseudo-legal moves (without checking whether the king is in check)
void generate_pseudo_legal_moves(GameState* state, MoveList* list) {
    list->count = 0;

    for (int from_sq = 0; from_sq < 64; from_sq++) {
        char moved_piece = state->board[from_sq];
        if (moved_piece == EMPTY || piece_color(moved_piece) != state->side_to_move) continue;

        int from_row = ROW_OF(from_sq);
        int from_col  = COL_OF(from_sq);

        if (moved_piece == 'P' || moved_piece == 'p') {
            int color = (moved_piece == 'P') ? 0 : 1;
            int direction = (moved_piece == 'P') ? -1 : 1;
            int start_row = (moved_piece == 'P') ? 6 :     1;
            int to_row = from_row + direction;

            // Single push (non-promotion)
            int to_col = from_col;
            int to_sq = SQUARE(to_row, to_col);
            if (to_sq >= 0 && to_sq < 64 &&
                state->board[to_sq] == EMPTY && !(to_row == 0 || to_row == 7))
            {
                list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                // Double push from the starting row
                if (from_row == start_row) {
                    to_sq = from_sq + direction * 16;
                    if (state->board[to_sq] == EMPTY)
                        list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                }
            }

            // Captures (non-promotion)
            for (int col_dir = -1; col_dir <= 1; col_dir += 2) {
                to_col = from_col + col_dir;
                to_sq = SQUARE(to_row, ((to_col % 8) + 8) % 8);
                if (to_sq >= 0 && to_sq < 64 &&
                    state->board[to_sq] != EMPTY && piece_color(state->board[to_sq]) != state->side_to_move && !(to_row == 0 || to_row == 7))
                {
                    list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                }
            }

            // En passant capture
            if (state->en_passant_sq >= 0 && !(to_row == 0 || to_row == 7)) {
                for (int col_dir = -1; col_dir <= 1; col_dir += 2) {
                    to_col = from_col + col_dir;
                    to_sq = SQUARE(to_row, ((to_col % 8) + 8) % 8);
                    if (to_sq == state->en_passant_sq) {
                        list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                    }
                }
            }

             // Promotions (pushes or captures)
            if (to_row == 0 || to_row == 7) {
                char promotions[4] = {'Q', 'R', 'B', 'N'};
                for (int i = 0; i < 4; i++) {
                    char promo_piece = (color == 0) ? promotions[i] : to_lower(promotions[i]);
                    to_sq = from_sq + direction * 8;
                    if (state->board[to_sq] == EMPTY) {
                        list->moves[list->count++] = (Move){from_sq, to_sq, promo_piece};
                    }
                    for (int col_dir = -1; col_dir <= 1; col_dir += 2) {
                        int to_col = from_col + col_dir;
                        to_sq = SQUARE(to_row, ((to_col % 8) + 8) % 8);
                        if (to_sq >= 0 && to_sq < 64 &&
                            state->board[to_sq] != EMPTY && piece_color(state->board[to_sq]) != state->side_to_move)
                        {
                            list->moves[list->count++] = (Move){from_sq, to_sq, promo_piece};
                        }
                    }
                }
             }
        }
        if (moved_piece == 'R' || moved_piece == 'r'|| moved_piece == 'Q' || moved_piece == 'q') {
            int directions[2][2] = {{1,1},{-1,-1}};
            bool visited_squares[64] = {0}; // Avoid duplicate positions
            for (int d = 0; d < 2; d++){
                for (int l = from_row + directions[d][0]; l >= 0 && l < 8; l += directions[d][0]){
                    int to_sq = SQUARE(l , from_col);
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        if (!visited_squares[to_sq]) {
                            list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                            visited_squares[to_sq] = true;
                        }
                    if (state->board[to_sq] != EMPTY) break; // Blocked
                }
                for (int c = from_col + directions[d][1]; c >= -7 && c < 16; c += directions[d][1]){
                    int to_sq = SQUARE(from_row , ((c % 8) + 8) % 8);
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        if (!visited_squares[to_sq]) {
                            list->moves[list->count++] = (Move){from_sq, to_sq, '\0'};
                            visited_squares[to_sq] = true;
                        }
                    if (state->board[to_sq] != EMPTY) break; // Blocked
                }
            }
        }
        if (moved_piece == 'N' || moved_piece == 'n') {
            int jumps[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
            for (int i = 0; i < 8; i++) {
                int l = from_row + jumps[i][0], c = from_col + jumps[i][1];
                if (l < 0 || l > 7 ) continue;
                int to_sq = SQUARE(l, ((c % 8) + 8) % 8); // Horizontal wrap-around handling
                if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                    list->moves[list->count++] = (Move){from_sq, to_sq};
            }
        }
        if (moved_piece == 'B' || moved_piece == 'b'|| moved_piece == 'Q' || moved_piece == 'q') {
            bool visited_squares[64] = {0}; // Avoid duplicate positions
            int directions[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
            for (int d = 0; d < 4; d++) {
                for (int l = from_row + directions[d][0], c = from_col + directions[d][1]; l >= 0 && l < 8 && c >= -7 && c < 16; l += directions[d][0], c += directions[d][1]) {
                    int to_sq = SQUARE(l, ((c % 8) + 8) % 8); // horizontal wrap across the edges
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        if (!visited_squares[to_sq]) {
                            list->moves[list->count++] = (Move){from_sq, to_sq,'\0'};
                            visited_squares[to_sq] = true;
                        }
                    if (state->board[to_sq] != EMPTY) break;
                }
            }
        }
        if (moved_piece == 'K' || moved_piece == 'k') {
            // Normal moves (one square in every direction)
            for (int dl = -1; dl <= 1; dl++) {
                for (int dc = -1; dc <= 1; dc++) {
                    if (dl == 0 && dc == 0) continue;
                    int l = from_row + dl, c = from_col + dc;
                    if (l < 0 || l > 7 ) continue;
                    int to_sq = SQUARE(l, ((c % 8) + 8) % 8);// Horizontal wrap across the edges
                    if (state->board[to_sq] == EMPTY || piece_color(state->board[to_sq]) != state->side_to_move)
                        list->moves[list->count++] = (Move){from_sq, to_sq,'\0'};
                }
            }
            // Castling (full legality is checked in is_pseudo_legal)
            if (moved_piece == 'K' && from_sq == 60) {
                if (state->castle_white_kingside) list->moves[list->count++] = (Move){60, 62,'\0'};
                if (state->castle_white_queenside) list->moves[list->count++] = (Move){60, 58,'\0'};
            }
            if (moved_piece == 'k' && from_sq == 4) {
                if (state->castle_black_kingside) list->moves[list->count++] = (Move){4, 6,'\0'};
                if (state->castle_black_queenside) list->moves[list->count++] = (Move){4, 2,'\0'};
            }
        }
    }
}

// Filters the list to keep only legal moves (king not in check after the move)
void filter_legal_moves(GameState* state, MoveList* list) {
    int legal_count = 0;
    for (int i = 0; i < list->count; i++) {
        if (is_legal(state, list->moves[i]))
            list->moves[legal_count++] = list->moves[i];
    }
    list->count = legal_count;
}

// ======================================================================================================================================
// MOVE ORDERING
// ======================================================================================================================================

// Computes a score used to order a move: best candidates first
// speeds up the search by triggering alpha-beta cutoffs earlier
int move_order_score(GameState* state, Move move, int depth, SearchInfo* info, Move tt_best_move) {
    // 1. Transposition table move → top priority
    if (tt_best_move.from == move.from && tt_best_move.to == move.to)
        return 100000;

    char captured_piece = state->board[move.to];
    char moved_piece    = state->board[move.from];

    // 2. MVV-LVA: capture the most valuable piece with the least valuable one
    if (captured_piece != EMPTY) {
        int victim_value     = abs(piece_value(captured_piece));
        int attacker_value = abs(piece_value(moved_piece));
        return 10000 + victim_value * 10 - attacker_value / 10;
    }

    // 3. Killer moves: non-capture moves that recently caused a beta cutoff
    if (depth < MAX_DEPTH) {
        if (info->killer_moves[depth][0].from == move.from &&
            info->killer_moves[depth][0].to          == move.to) return 9000;
        if (info->killer_moves[depth][1].from == move.from &&
            info->killer_moves[depth][1].to          == move.to) return 8000;
    }

    // 4. History heuristic: cumulative effectiveness score of the move
    return info->history[move.from][move.to];
}

// Selection sort: move the best unsorted move to the front at each iteration
void sort_moves(GameState* state, MoveList* list, int depth,SearchInfo* info, Move tt_best_move) {
    for (int i = 0; i < list->count - 1; i++) {
        int best_index = i;
        int best_score = move_order_score(state, list->moves[i], depth, info, tt_best_move);
        for (int j = i + 1; j < list->count; j++) {
            int score = move_order_score(state, list->moves[j], depth, info, tt_best_move);
            if (score > best_score) {
                best_score = score;
                best_index = j;
            }
        }
        if (best_index != i) {
            Move tmp                    = list->moves[i];
            list->moves[i]              = list->moves[best_index];
            list->moves[best_index] = tmp;
        }
    }
}

// ======================================================================================================================================
// STATIC EVALUATION
// ======================================================================================================================================



int PST_PAWN[64] = {
     0,  0,  0,  0,  0,  0,  0,  0,
    50, 50, 50, 50, 50, 50, 50, 50,
    10, 10, 20, 30, 30, 20, 10, 10,
     5,  5, 10, 25, 25, 10,  5,  5,
     0,  0,  5, 20, 20,  5,  0,  0,
     3, -3, -8,  0,  0, -8, -3,  3,
     5, 10, 10,-20,-20, 10, 10,  5,
     0,  0,  0,  0,  0,  0,  0,  0
};


int PST_KNIGHT[64] = {
    -35,-35,-35,-30,-30,-35,-35,-35,
    -10,-10,-10,-10,-10,-10,-10,-10,
     10, 10, 10, 15, 15, 10, 10, 10,
     15, 15, 15, 20, 20, 15, 15, 15,
     15, 15, 15, 20, 20, 15, 15, 15,
     10, 10, 10, 15, 15, 10, 10, 10,
    -10,-10,-10,-10,-10,-10,-10,-10,
    -35,-35,-35,-30,-30,-35,-35,-35
};


int PST_BISHOP[64] = {
    -15,-10,-10,-10,-10,-10,-10,-15,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5, 10, 10,  5,  0,-10,
    -10,  5,  5, 10, 10,  5,  5,-10,
    -10,  0, 10, 10, 10, 10,  0,-10,
    -10,  5,  5,  5,  5,  5,  5,-10,
    -10,  5,  0,  0,  0,  0,  5,-10,
    -15,-10,-10,-10,-10,-10,-10,-15
};


int PST_ROOK[64] = {
     0,  0,  0,  2,  2,  0,  0,  0,
     5,  8,  8, 10, 10,  8,  8,  5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
    -5,  0,  0,  0,  0,  0,  0, -5,
     0,  0,  0,  5,  5,  0,  0,  0
};


int PST_QUEEN[64] = {
    -20,-10,-10, -5, -5,-10,-10,-20,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -10,  0,  5,  5,  5,  5,  0,-10,
     -5,  0,  5,  5,  5,  5,  0, -5,
     -5,  0,  5,  5,  5,  5,  0, -5,
    -10,  0,  5,  5,  5,  5,  0,-10,
    -10,  0,  0,  0,  0,  0,  0,-10,
    -20,-10,-10, -5, -5,-10,-10,-20
};


int PST_KING_MIDGAME[64] = {
    -40,-40,-50,-60,-60,-50,-40,-40,
    -40,-40,-50,-60,-60,-50,-40,-40,
    -40,-40,-50,-60,-60,-50,-40,-40,
    -40,-40,-50,-60,-60,-50,-40,-40,
    -30,-30,-40,-50,-50,-40,-30,-30,
    -20,-20,-30,-40,-40,-30,-20,-20,
    -15, 15, 25,  0,  0, 25, 15,-15,
    -20, 25, 30,  0,  0, 30, 25,-20
};

int PST_KING_ENDGAME[64] = {
    -40,-25,-15,-10,-10,-15,-25,-40,
    -25, -5, 10, 15, 15, 10, -5,-25,
    -15, 10, 25, 30, 30, 25, 10,-15,
    -10, 15, 30, 40, 40, 30, 15,-10,
    -10, 15, 30, 40, 40, 30, 15,-10,
    -15, 10, 25, 30, 30, 25, 10,-15,
    -25, -5, 10, 15, 15, 10, -5,-25,
    -40,-25,-15,-10,-10,-15,-25,-40
};

bool is_checkmate(GameState* state) {
    if (!is_king_in_check(state, state->side_to_move)) return false;
    MoveList list;
    generate_pseudo_legal_moves(state, &list);
    filter_legal_moves(state, &list);
    return list.count == 0;
}

int phase_value(char piece) {
    if (piece == 'P' || piece == 'p') return 0;
    if (piece == 'N' || piece == 'n') return 1;
    if (piece == 'B' || piece == 'b') return 1;
    if (piece == 'R' || piece == 'r') return 2;
    if (piece == 'Q' || piece == 'q') return 4;
    return 0;
}

int game_phase(GameState* state) {
    // 0 = opening/middlegame, 256 = endgame
    int material = 0;
    for (int i = 0; i < 64; i++) {
        char p = state->board[i];
        if (p != EMPTY)
            material += phase_value(p);
    }

    return (256 * (16 - material)) / 16;
}

int pst_score(char piece, int sq_index,int phase) {
    // Black uses the mirrored table (square ^= 56)
    int sq = (piece_color(piece) == 1) ? (sq_index ^ 56) : sq_index;
    int sign = (piece_color(piece) == 0) ? 1 : -1;
    if (piece == 'P' || piece == 'p') return sign * (100 + PST_PAWN[sq]);
    if (piece == 'N' || piece == 'n') return sign * (320 + PST_KNIGHT[sq]);
    if (piece == 'B' || piece == 'b') return sign * (330 + PST_BISHOP[sq]);
    if (piece == 'R' || piece == 'r') return sign * (500 + PST_ROOK[sq]);
    if (piece == 'Q' || piece == 'q') return sign * (900 + PST_QUEEN[sq]);
    if (piece == 'K' || piece == 'k') return sign * ((PST_KING_MIDGAME[sq] * (256 - phase) + PST_KING_ENDGAME[sq] * (phase))/256);

    return 0;
}

// Mobility weight per piece (in centipawns per available move)
static const int MOBILITY_WEIGHT[] = {
    0,   // P — pawns do not count (their mobility = structure)
    4,   // N — knight is very sensitive to mobility
    3,   // B — bishop, same
    2,   // R — rook, less critical
    1,   // Q — the queen always has squares, not very discriminating
    0    // K — the king does not count
};

int piece_mobility(const GameState* state, int sq_index) {
    char piece = state->board[sq_index];
    if (piece == EMPTY) return 0;

    char type = to_lower(piece);
    int color = piece_color(piece);
    int mobility = 0;
    int row = ROW_OF(sq_index), col = COL_OF(sq_index);

    if (type == 'n') {
        int jumps[8][2] = {{2,1},{2,-1},{1,2},{1,-2},{-1,2},{-1,-2},{-2,1},{-2,-1}};
        for (int i = 0; i < 8; i++) {
            int l = row + jumps[i][0], c = col + jumps[i][1];
            if (l < 0 || l > 7 || c < 0 || c > 7) continue;
            if (piece_color(state->board[SQUARE(l,c)]) != color) mobility++;
        }
        return mobility * MOBILITY_WEIGHT[1];
    }

    if (type == 'b') {
        int dirs[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
        for (int d = 0; d < 4; d++) {
            for (int l = row+dirs[d][0], c = col+dirs[d][1];
                 l >= 0 && l < 8 && c >= 0 && c < 8;
                 l += dirs[d][0], c += dirs[d][1]) {
                int ca = SQUARE(l, c);
                if (piece_color(state->board[ca]) != color) mobility++;
                if (state->board[ca] != EMPTY) break;
            }
        }
        return mobility * MOBILITY_WEIGHT[2];
    }

    if (type == 'r') {
        int dirs[4][2] = {{0,1},{0,-1},{1,0},{-1,0}};
        for (int d = 0; d < 4; d++) {
            for (int l = row+dirs[d][0], c = col+dirs[d][1];
                 l >= 0 && l < 8 && c >= 0 && c < 8;
                 l += dirs[d][0], c += dirs[d][1]) {
                int ca = SQUARE(l, c);
                if (piece_color(state->board[ca]) != color) mobility++;
                if (state->board[ca] != EMPTY) break;
            }
        }
        return mobility * MOBILITY_WEIGHT[3];
    }

    if (type == 'q') {
        int dirs[8][2] = {{0,1},{0,-1},{1,0},{-1,0},{1,1},{1,-1},{-1,1},{-1,-1}};
        for (int d = 0; d < 8; d++) {
            for (int l = row+dirs[d][0], c = col+dirs[d][1];
                 l >= 0 && l < 8 && c >= 0 && c < 8;
                 l += dirs[d][0], c += dirs[d][1]) {
                int ca = SQUARE(l, c);
                if (piece_color(state->board[ca]) != color) mobility++;
                if (state->board[ca] != EMPTY) break;
            }
        }
        return mobility * MOBILITY_WEIGHT[4];
    }

    return 0;
}

int evaluate_mobility(const GameState* state) {
    int score = 0;
    for (int i = 0; i < 64; i++) {
        char piece = state->board[i];
        if (piece == EMPTY) continue;
        int m = piece_mobility(state, i);
        score += (piece_color(piece) == 0) ? m : -m;
    }
    return score;
}

// Score from the side to move's point of view (Negamax convention)
int evaluate_position(GameState* state) {
    int score = state->material_score;

    int phase = game_phase(state);
    //PST
    for (int i = 0; i < 64; i++) {
        char piece = state->board[i];
        if (piece != EMPTY)
            score += pst_score(piece, i,phase);
    }

    //Mobility
    score += evaluate_mobility(state);



    if (is_king_in_check(state, state->side_to_move))
        score += (state->side_to_move == 0) ? -50 : 50;

    return (state->side_to_move == 0) ? score : -score;
}

// ======================================================================================================================================
// NEGAMAX SEARCH + ALPHA-BETA PRUNING
// ======================================================================================================================================

int quiescence(GameState* state, int alpha, int beta) {
    int score = evaluate_position(state);
    if (score >= beta) return beta;
    if (score > alpha)  alpha = score;

    MoveList list;
    generate_pseudo_legal_moves(state, &list);

    for (int i = 0; i < list.count; i++) {
        Move c = list.moves[i];
        if (state->board[c.to] == EMPTY && !c.promotion) continue;    // filter before playing

        int color = piece_color(state->board[c.from]);
        Undo undo = make_move(state, c);
        if (is_king_in_check(state, color)) {
            unmake_move(state, c, undo);
            continue;  // illegal move (exposes the king): not penalized, just not searched
        }
        int capture_score = -quiescence(state, -beta, -alpha);
        unmake_move(state, c, undo);

        if (capture_score >= beta) return beta;
        if (capture_score > alpha) alpha = capture_score;
    }

    return alpha;
}

int negamax(GameState* state, int depth, int alpha, int beta, SearchInfo* info) {
    uint64_t position_key = state->hash; // Hash already up to date, no need to recompute
    int original_alpha = alpha;         // Saved to determine the TT bound type

    // --- Transposition table lookup ---
    int cached_score;
    Move cached_best_move = {-1, -1};
    if (tt_probe(position_key, depth, alpha, beta, &cached_score, &cached_best_move))
        return cached_score; // Position already searched at sufficient depth

    // --- Leaf node: static evaluation ---
    if (depth == 0) return quiescence(state, alpha, beta);

    // --- Generate and filter legal moves ---
    MoveList list;
    generate_pseudo_legal_moves(state, &list);


    // --- End of game ---
    if (list.count == 0) {
        if (is_king_in_check(state, state->side_to_move))
            return -20000 + (MAX_DEPTH - depth); // Mate: score proportional to how fast it is
        return 0; // Stalemate
    }

    int legal_count = 0;

    // --- Order moves to maximize alpha-beta cutoffs ---
    sort_moves(state, &list, depth, info, cached_best_move);

    int best_score = -INF_SCORE;
    Move best_move = list.moves[0];

    for (int i = 0; i < list.count; i++) {
        Move tested_move  = list.moves[i];
        Undo undo         = make_move(state, tested_move);
        if (is_king_in_check(state, state->side_to_move)) {
            unmake_move(state, tested_move, undo);
            continue; // Illegal move (exposes the king): not penalized, just not searched
        }
        int score         = -negamax(state, depth - 1, -beta, -alpha, info);
        unmake_move(state, tested_move, undo);

        if (score > best_score) {
            best_score = score;
            best_move      = tested_move;
        }
        if (score > alpha) alpha = score;

        // Beta cutoff: the opponent would avoid this line, no need to search further
        if (alpha >= beta) {
            // Update heuristics for quiet moves (non-captures)
            if (depth < MAX_DEPTH && undo.captured_piece == EMPTY) {
                // This move is a "killer": remember it to order it first in the next positions
                if (!(info->killer_moves[depth][0].from == tested_move.from &&
                      info->killer_moves[depth][0].to          == tested_move.to)) {
                    info->killer_moves[depth][1] = info->killer_moves[depth][0];
                    info->killer_moves[depth][0] = tested_move;
                }
            }
            // Reward this move in the global history table
            info->history[tested_move.from][tested_move.to] += depth * depth;
            break;
        }
    }

    // --- Store in the TT with the right bound type ---
    BoundType bound_type = (best_score <= original_alpha) ? UPPER_BOUND    // Did not beat alpha
                         : (best_score >= beta)              ? LOWER_BOUND // Beta cutoff
                                                             : EXACT;
    tt_store(position_key, depth, best_score, bound_type, best_move);

    return best_score;
}

// Finds the best move for the side to move at the given depth
Move find_best_move(GameState* state, int max_depth) {
    SearchInfo info;
    for (int d = 0; d < MAX_DEPTH; d++) {
        info.killer_moves[d][0].from = info.killer_moves[d][0].to = -1;
        info.killer_moves[d][1].from = info.killer_moves[d][1].to = -1;
    }
    for (int i = 0; i < 64; i++)
        for (int j = 0; j < 64; j++)
            info.history[i][j] = 0;

    MoveList list;
    generate_pseudo_legal_moves(state, &list);
    filter_legal_moves(state, &list);
    if (list.count == 0) return (Move){-1, -1,'\0'}; // No legal move found

    Move best = list.moves[0];

    // Iterative deepening: depth 1 → max_depth
    for (int depth = 1; depth <= max_depth; depth++) {

        clock_t start_ms = clock();

        // The best move from the previous iteration is already in the TT,
        // sort_moves() will automatically put it first via cached_best_move
        Move iter_best_move = list.moves[0];
        int  best_score = -INF_SCORE;

        // Initial ordering at this depth (uses the TT from the previous iteration)
        Move tt_move = {-1, -1};
        int  cached_score;
        tt_probe(state->hash, depth, -INF_SCORE, INF_SCORE, &cached_score, &tt_move);
        sort_moves(state, &list, depth, &info, tt_move);

        for (int i = 0; i < list.count; i++) {
            Move tested_move = list.moves[i];
            Undo undo = make_move(state, tested_move);
            int score = -negamax(state, depth - 1, -INF_SCORE - best_score, -best_score, &info);
            unmake_move(state, tested_move, undo);

            if (score > best_score) {
                best_score = score;
                iter_best_move = tested_move;
            }
        }

        clock_t end_ms = clock();
        best = iter_best_move;
        long long millis = (long long)(end_ms - start_ms) * 1000 / CLOCKS_PER_SEC;

        char notation[6];
        printf("  depth %2d : %s  (%+d)",
               depth, move_to_string(best, notation), best_score);
        printf("    time: %lld ms\n", millis);

        if (best_score >= 20000 - MAX_DEPTH) {
            printf("  -> Mate found, stopping search.\n");
            break;
        }
    }

    return best;
}

// ======================================================================================================================================
// GAME LOOP
// ======================================================================================================================================

void game_loop(char* fen, int depth, int ai_color) {
    GameState state;
    load_fen(&state, fen);

    printf("\n");
    print_board(&state);

    while (true) {
        if (state.side_to_move == ai_color) {
            // --- AI's turn ---
            printf("\nAI's turn (%s)\n", ai_color == 0 ? "White" : "Black");
            Move ai_move = find_best_move(&state, depth);

            if (ai_move.from == -1) {
                printf(is_king_in_check(&state, state.side_to_move) ?
                       "Checkmate! %s wins.\n" : "Draw by stalemate!\n",
                       ai_color == 0 ? "Black" : "White");
                break;
            }

            char notation[6];
            printf("AI plays: %s\n\n", move_to_string(ai_move, notation));
            make_move(&state, ai_move);
            print_board(&state);
        } else {
            // --- Human player's turn ---
            printf("\nPlayer's turn (%s). Enter your move (e.g. e2e4): ",ai_color == 0 ? "Black" : "White");
            MoveList l;
            generate_pseudo_legal_moves(&state, &l);
            filter_legal_moves(&state, &l);
            for (int i = 0; i < l.count; i++) {
                char notation[6];
                printf("  %s\n", move_to_string(l.moves[i], notation));
            }
            char input[6];
            if (scanf("%5s", input) != 1) break;

            Move player_move = string_to_move(input);
            if (!is_legal(&state, player_move)) {
                printf("Invalid move!\n");
                continue;
            }

            make_move(&state, player_move);
            printf("\n");
            print_board(&state);
        }

        if (is_checkmate(&state)) {
            printf("\nCheckmate! %s wins.\n", state.side_to_move == 0 ? "Black" : "White");
            break;
        }
    }
}

// Solves a chess puzzle: prints the best move for the given position
void solve_puzzle(char* fen, int depth) {
    GameState state;
    load_fen(&state, fen);

    print_board(&state);
    printf("\nSide to move: %s\n", state.side_to_move == 0 ? "white" : "black");
    printf("Searching at depth %d...\n", depth);

    Move solution = find_best_move(&state, depth);

    if (solution.from == -1) {
        printf("\nNo move found!\n");
        return;
    }

    char notation[6];
    printf("\nSolution: %s\n", move_to_string(solution, notation));
    make_move(&state, solution);
    printf("\nAfter the move:\n");
    print_board(&state);
}

// ======================================================================================================================================
// PERFT — Legal node counting (move generation test)
// ======================================================================================================================================

// Recursively counts the number of legal positions at exactly `depth` plies.
// Used to validate move generation: reference values are known for each position.
uint64_t perft(GameState* state, int depth) {
    if (depth == 0) return 1;

    MoveList list;
    generate_pseudo_legal_moves(state, &list);
    filter_legal_moves(state, &list);

    uint64_t nodes = 0;
    for (int i = 0; i < list.count; i++) {
        int color = state->side_to_move;
        Undo undo = make_move(state, list.moves[i]);
        if (!is_king_in_check(state, color)) {
            nodes += perft(state, depth - 1);
        }
        unmake_move(state, list.moves[i], undo);
    }
    return nodes;
}

// Prints, for each depth from 1 to `max_depth`:
//   - the number of legal moves at the root (depth 1)
//   - the total number of nodes searched
//   - the elapsed time
void perft_divide(char* fen, int max_depth) {
    GameState state;
    load_fen(&state, fen);

    print_board(&state);
    printf("\nPerft — side to move: %s\n", state.side_to_move == 0 ? "white" : "black");
    printf("%-10s %-20s %-15s %s\n", "Depth", "Nodes", "Root moves", "Time");
    printf("------------------------------------------------------------\n");

    // Legal moves at the root (identical for every depth)
    MoveList root_moves;
    generate_pseudo_legal_moves(&state, &root_moves);
    filter_legal_moves(&state, &root_moves);

    int root_move_count = root_moves.count;

    for (int d = 1; d <= max_depth; d++) {
        clock_t start = clock();
        uint64_t nodes = perft(&state, d);
        clock_t end = clock();

        long long millis = (long long)(end - start) * 1000 / CLOCKS_PER_SEC;
        printf("  %-8d %-20llu %-15d %lld ms\n", d, nodes, root_move_count, millis);
    }
    printf("------------------------------------------------------------\n");
}

// ======================================================================================================================================
// MAIN
// ======================================================================================================================================

int main() {
    init_zobrist();

    // Example: perft from the standard starting position
    perft_divide("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 1 1", 7);

    // Or a normal game:
    // game_loop("8/8/8/8/8/8/8/R5R1 w - - 0 1", 9, 1);
    return 0;
}


/// Promotions must be added to be able to play against other engines (or to solve chess puzzles with promotion). Full promotion validation must be integrated into is_pseudo_legal() and is_square_attacked(), and move generation must include the possible promotions (for example, e7e8Q, e7e8R, e7e8B, e7e8N).
/// To test against an engine without the new rule, the old piece movement rules and the basic rules (no horizontal wrap, no capture across the edges, etc.) must be added to is_pseudo_legal() and is_square_attacked(), and move generation adjusted accordingly.
import os
import subprocess
import time
import sys

# Dictionnaire des pièces Unicode
PIECES = {
    'P': '♙', 'N': '♘', 'B': '♗', 'R': '♖', 'Q': '♕', 'K': '♔',
    'p': '♟', 'n': '♞', 'b': '♝', 'r': '♜', 'q': '♛', 'k': '♚',
    '.': '·'
}

class MoteurUCI:
    def __init__(self, chemin, nom):
        self.nom = nom
        self.chemin = chemin
        self.proc = subprocess.Popen(
            chemin, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, text=True, bufsize=1
        )
        self._envoyer("uci")
        self._attendre("uciok")
        self._envoyer("isready")
        self._attendre("readyok")

    def _envoyer(self, msg):
        self.proc.stdin.write(msg + "\n")
        self.proc.stdin.flush()

    # TODO(bug 20): readline() blocks, so the timeout is only checked between two
    # lines: an engine that stays silent hangs the script (same in demander_coup).
    def _attendre(self, mot_cle, timeout=5.0):
        debut = time.time()
        while time.time() - debut < timeout:
            ligne = self.proc.stdout.readline().strip()
            if mot_cle in ligne:
                return ligne
        raise TimeoutError(f"{self.nom}: '{mot_cle}' non reçu après {timeout}s")

    def nouvelle_partie(self):
        self._envoyer("ucinewgame")
        self._envoyer("isready")
        self._attendre("readyok")

    def demander_coup(self, historique_coups, movetime_ms=1000, plateau=None):
        if historique_coups:
            self._envoyer(f"position startpos moves {' '.join(historique_coups)}")
        else:
            self._envoyer("position startpos")
        self._envoyer(f"go movetime {movetime_ms}")

        debut = time.time()
        while time.time() - debut < (movetime_ms / 1000) + 2:
            ligne = self.proc.stdout.readline().strip()
            if ligne.startswith("bestmove"):
                coup = ligne.split()[1]
                
                # Validation : refuse si capture le roi
                if coup != "0000" and plateau:
                    col_dst = ord(coup[2]) - ord('a')
                    lig_dst = 8 - int(coup[3])
                    piece_destination = plateau.position[lig_dst][col_dst]
                    
                    if piece_destination in ['K', 'k']:
                        print(f"  ⚠️  {self.nom}: Coup {coup} refusé (capture de roi détectée)")
                        # TODO(bug 21): jouer_partie only ends the game on None, so "0000"
                        # is played as a move: appended to historique (sent to both engines
                        # in the next "position ... moves", where string_to_move reads it as
                        # h7h7) while appliquer_coup rejects it, and the turn passes.
                        return "0000"  # Force "pas de coup valide"
                
                return None if coup == "0000" else coup
        return None

    def fermer(self):
        self._envoyer("quit")
        self.proc.wait()


class Plateau:
    """Représente un plateau d'échecs et applique les coups"""
    def __init__(self):
        self.position = [
            ['r', 'n', 'b', 'q', 'k', 'b', 'n', 'r'],
            ['p', 'p', 'p', 'p', 'p', 'p', 'p', 'p'],
            ['.', '.', '.', '.', '.', '.', '.', '.'],
            ['.', '.', '.', '.', '.', '.', '.', '.'],
            ['.', '.', '.', '.', '.', '.', '.', '.'],
            ['.', '.', '.', '.', '.', '.', '.', '.'],
            ['P', 'P', 'P', 'P', 'P', 'P', 'P', 'P'],
            ['R', 'N', 'B', 'Q', 'K', 'B', 'N', 'R'],
        ]
        self.historique_positions = []  # Pour la règle de répétition
    
    def position_to_fen(self):
        """Convertit la position actuelle en FEN simplifié (pour détection de répétition)"""
        fen = ""
        for ligne in self.position:
            empty = 0
            for piece in ligne:
                if piece == '.':
                    empty += 1
                else:
                    if empty > 0:
                        fen += str(empty)
                        empty = 0
                    fen += piece
            if empty > 0:
                fen += str(empty)
            fen += "/"
        return fen[:-1]  # Enlève le dernier "/"
    
    def detecter_repetition(self):
        """Retourne True si la position actuelle s'est répétée 3 fois"""
        fen_actuelle = self.position_to_fen()
        count = self.historique_positions.count(fen_actuelle)
        return count >= 2  # 3ème occurrence (déjà 2 fois dans l'historique)
    
    def detecter_insuffisance_materiel(self):
        """Retourne True si le matériel restant est insuffisant pour faire mat"""
        pieces_blanches = []
        pieces_noires = []
        
        for ligne in self.position:
            for piece in ligne:
                if piece.isupper():
                    pieces_blanches.append(piece)
                elif piece.islower():
                    pieces_noires.append(piece)
        
        # Enlève les rois pour le comptage
        pieces_blanches = [p for p in pieces_blanches if p != 'K']
        pieces_noires = [p for p in pieces_noires if p != 'k']
        
        # Cas insuffisant : K vs K, K+N vs K, K+B vs K, K+B vs K+B (même couleur)
        if len(pieces_blanches) == 0 and len(pieces_noires) == 0:
            return True  # K vs K
        
        if len(pieces_blanches) == 0 and len(pieces_noires) == 1:
            return pieces_noires[0] in ['n', 'b']  # K+N ou K+B vs K
        
        if len(pieces_noires) == 0 and len(pieces_blanches) == 1:
            return pieces_blanches[0] in ['N', 'B']  # K vs K+N ou K+B
        
        if (len(pieces_blanches) == 1 and len(pieces_noires) == 1 and
            pieces_blanches[0] == 'B' and pieces_noires[0] == 'b'):
            # K+B vs K+B : vérifier si même couleur (simplifié: oui si sur même couleur)
            return True  # Simplifié: on considère toujours insuffisant
        
        return False
    
    def roi_capture(self):
        """Retourne 'blanc' si le roi noir est capturé, 'noir' si le roi blanc est capturé, None sinon"""
        roi_blanc_present = any('K' in ligne for ligne in self.position)
        roi_noir_present = any('k' in ligne for ligne in self.position)
        
        if not roi_blanc_present:
            return 'noir'  # Blanc n'a plus de roi → Noir gagne
        if not roi_noir_present:
            return 'blanc'  # Noir n'a plus de roi → Blanc gagne
        return None
    
    # TODO(bug 22): only moves the piece from one square to the other: castling
    # leaves the rook in its corner, en passant leaves the captured pawn, and
    # every promotion becomes a queen (coup_str[4] is ignored). The board then
    # differs from the engines' boards, and roi_capture, detecter_repetition
    # (which also ignores the side to move) and detecter_insuffisance_materiel,
    # as well as the king-capture check in demander_coup, all read this board.
    def appliquer_coup(self, coup_str):
        """Applique un coup au format UCI (ex: 'e2e4')"""
        if len(coup_str) < 4:
            return False
        
        col_src = ord(coup_str[0]) - ord('a')
        lig_src = 8 - int(coup_str[1])
        col_dst = ord(coup_str[2]) - ord('a')
        lig_dst = 8 - int(coup_str[3])
        
        # Vérifications basiques
        if not (0 <= col_src < 8 and 0 <= lig_src < 8 and
                0 <= col_dst < 8 and 0 <= lig_dst < 8):
            return False
        
        piece = self.position[lig_src][col_src]
        if piece == '.':
            return False
        
        # Enregistre la position avant le coup
        self.historique_positions.append(self.position_to_fen())
        
        self.position[lig_dst][col_dst] = piece
        self.position[lig_src][col_src] = '.'
        
        # Promotion (simplifié: devient Reine)
        if (piece == 'P' and lig_dst == 0) or (piece == 'p' and lig_dst == 7):
            self.position[lig_dst][col_dst] = 'Q' if piece == 'P' else 'q'
        
        return True
    
    def afficher(self):
        """Affiche le plateau de manière lisible"""
        print("\n  +---+---+---+---+---+---+---+---+")
        for i, ligne in enumerate(self.position):
            rang = 8 - i
            print(f"  | {' | '.join([PIECES.get(p, p) for p in ligne])} | {rang}")
            print("  +---+---+---+---+---+---+---+---+")
        print("    a   b   c   d   e   f   g   h\n")


def afficher_coup_et_plateau(numero_coup, trait, coup, plateau, afficher=True):
    """Affiche le coup et optionnellement le plateau après sa mise à jour"""
    if not afficher:
        return
    
    if trait == 0:  # Blanc vient de jouer
        print(f"\n  Coup {numero_coup}. {coup} (Blanc)")
    else:  # Noir vient de jouer
        print(f"           ...{coup} (Noir)")
    
    plateau.afficher()


def jouer_partie(moteur_blanc, moteur_noir, movetime_ms=500, afficher_plateau=True):
    print("\n" + "="*60)
    print(f"  {moteur_blanc.nom} (Blanc) vs {moteur_noir.nom} (Noir)")
    print("="*60)
    
    moteur_blanc.nouvelle_partie()
    moteur_noir.nouvelle_partie()

    historique = []
    plateau = Plateau()
    moteurs = [moteur_blanc, moteur_noir]
    noms = [moteur_blanc.nom, moteur_noir.nom]
    trait = 0  # 0=blanc, 1=noir
    numero_coup_complet = 1

    for num_coup in range(1000):
        moteur_actuel = moteurs[trait]
        coup = moteur_actuel.demander_coup(historique, movetime_ms, plateau)

        if coup is None:
            # Fin de partie
            if trait == 0:
                print(f"\n  *** Blanc ({moteur_blanc.nom}) n'a pas de coup valide ***")
                print(f"  → {moteur_noir.nom} gagne")
                return "0-1", historique
            else:
                print(f"\n  *** Noir ({moteur_noir.nom}) n'a pas de coup valide ***")
                print(f"  → {moteur_blanc.nom} gagne")
                return "1-0", historique

        historique.append(coup)
        plateau.appliquer_coup(coup)
        
        # Vérifie si un roi a été capturé
        roi_gagnant = plateau.roi_capture()
        if roi_gagnant:
            print(f"\n  *** Le roi a été capturé ! ***")
            if roi_gagnant == 'blanc':
                print(f"  → Blanc gagne (roi noir capturé)")
                return "1-0", historique
            else:
                print(f"  → Noir gagne (roi blanc capturé)")
                return "0-1", historique
        
        # Vérifie la règle de répétition (3 fois la même position)
        if plateau.detecter_repetition():
            print(f"\n  *** Répétition triple détectée ***")
            print(f"  → Partie nulle (répétition)")
            return "1/2-1/2", historique
        
        # Vérifie l'insuffisance de matériel
        if plateau.detecter_insuffisance_materiel():
            print(f"\n  *** Insuffisance de matériel ***")
            print(f"  → Partie nulle (insuffisance)")
            return "1/2-1/2", historique
        
        afficher_coup_et_plateau(numero_coup_complet, trait, coup, plateau, afficher_plateau)
        
        if trait == 1:  # Noir vient de jouer, on a un coup complet
            numero_coup_complet += 1
        
        trait ^= 1  # Alterne Blanc/Noir

    # Si on arrive ici, la partie a dépassé 500 coups complets
    print(f"\n  *** Limite de coups atteinte (1000 demi-coups) ***")
    print(f"  → Partie nulle")
    return "1/2-1/2", historique


def tournoi(chemin_cyl, chemin_clas, n_parties=10, movetime_ms=500, afficher_plateau=True):
    resultats = {
        "Cylindrique": 0,
        "Classique": 0,
        "Nulle": 0
    }
    
    details = []

    for i in range(n_parties):
        print(f"\n\n{'#'*60}")
        print(f"#  PARTIE {i+1}/{n_parties}")
        print(f"{'#'*60}")
        
        # Alterne les couleurs
        if i % 2 == 0:
            blanc = MoteurUCI(chemin_cyl,  "Cylindrique")
            noir  = MoteurUCI(chemin_clas, "Classique")
            noms  = ["Cylindrique", "Classique"]
        else:
            blanc = MoteurUCI(chemin_clas, "Classique")
            noir  = MoteurUCI(chemin_cyl,  "Cylindrique")
            noms  = ["Classique", "Cylindrique"]

        resultat, hist = jouer_partie(blanc, noir, movetime_ms, afficher_plateau)

        # Enregistre le résultat
        if resultat == "1-0":
            resultats[noms[0]] += 1
            gagnant = noms[0]
        elif resultat == "0-1":
            resultats[noms[1]] += 1
            gagnant = noms[1]
        else:
            resultats["Nulle"] += 1
            gagnant = "Nulle"

        details.append({
            "partie": i + 1,
            "blanc": noms[0],
            "noir": noms[1],
            "resultat": resultat,
            "coups": len(hist),
            "gagnant": gagnant
        })

        blanc.fermer()
        noir.fermer()

        # Affichage du bilan intermédiaire
        print(f"\n{'─'*60}")
        print(f"Bilan après partie {i+1}:")
        print(f"  Cylindrique: {resultats['Cylindrique']} pts")
        print(f"  Classique:   {resultats['Classique']} pts")
        print(f"  Nulles:      {resultats['Nulle']}")
        print(f"{'─'*60}")

    # Affichage du résumé final
    print(f"\n\n{'='*60}")
    print(f"RÉSUMÉ FINAL DU TOURNOI ({n_parties} parties)")
    print(f"{'='*60}")
    print(f"\nRésultats:")
    print(f"  Cylindrique: {resultats['Cylindrique']} pts")
    print(f"  Classique:   {resultats['Classique']} pts")
    print(f"  Nulles:      {resultats['Nulle']}")
    
    if resultats['Cylindrique'] > resultats['Classique']:
        print(f"\n  🎯 CYLINDRIQUE GAGNE !")
    elif resultats['Classique'] > resultats['Cylindrique']:
        print(f"\n  🎯 CLASSIQUE GAGNE !")
    else:
        print(f"\n  🤝 ÉGALITÉ !")
    
    print(f"\n{'─'*60}")
    print(f"Détails des parties:")
    for d in details:
        print(f"  {d['partie']}. {d['blanc']:15} vs {d['noir']:15} → {d['gagnant']:15} ({d['coups']:3d} coups)")

    return resultats


if __name__ == "__main__":
    # Binaires construits par `make` dans bin/ (.exe sous Windows)
    ext = ".exe" if os.name == "nt" else ""
    dossier_bin = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "bin")
    chemin_cylindrique = os.path.join(dossier_bin, "chess_engine" + ext)                     # Moteur cylindrique (variante par défaut)
    chemin_classique = os.path.join(dossier_bin, "classical_engine_for_simulation" + ext)    # Moteur classique
    
    # Avec plateau : afficher_plateau=True (défaut)
    # Sans plateau : afficher_plateau=False
    tournoi(chemin_cylindrique, chemin_classique, n_parties=50, movetime_ms=5000, afficher_plateau=False)
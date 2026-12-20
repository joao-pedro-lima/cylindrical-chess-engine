#!/usr/bin/env python3
"""Builds a set of balanced, varied opening positions (EPD) for engine matches.

Each line starts from the initial position and plays PLIES moves, each picked at random
among Stockfish's MULTIPV best moves at a low depth (so the openings look like real ones).
The final position is kept only if Stockfish, searching deeper, finds it balanced
(|eval| <= MAX_CP centipawns) and it is not a duplicate.

Only needs a `stockfish` binary (no python-chess):
    python3 tools/make_openings.py [count] [output]      # default: 300 -> tools/openings.epd
"""
import random
import re
import shutil
import subprocess
import sys

PLIES, MULTIPV, PICK_DEPTH, CHECK_DEPTH, MAX_CP = 8, 5, 8, 14, 60
SEED = 2026


class Stockfish:
    def __init__(self, path):
        self.p = subprocess.Popen([path], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  text=True, bufsize=1)
        self.send("uci"); self.wait("uciok")
        self.send("setoption name Threads value 1")
        self.send("isready"); self.wait("readyok")

    def send(self, cmd):
        self.p.stdin.write(cmd + "\n"); self.p.stdin.flush()

    def wait(self, prefix):
        lines = []
        while True:
            line = self.p.stdout.readline()
            if not line:
                raise RuntimeError("stockfish exited")
            lines.append(line.rstrip("\n"))
            if line.startswith(prefix):
                return lines

    def search(self, moves, depth, multipv):
        """Returns {multipv index: (score in cp or None if mate, first move)} at the final depth."""
        self.send(f"setoption name MultiPV value {multipv}")
        self.send("position startpos moves " + " ".join(moves) if moves else "position startpos")
        self.send(f"go depth {depth}")
        best = {}
        for line in self.wait("bestmove"):
            m = re.search(r" depth (\d+) .*multipv (\d+) score (cp|mate) (-?\d+).* pv (\S+)", line)
            if m and int(m.group(1)) == depth:
                score = int(m.group(4)) if m.group(3) == "cp" else None
                best[int(m.group(2))] = (score, m.group(5))
        return best

    def fen(self, moves):
        self.send("position startpos moves " + " ".join(moves))
        self.send("d")
        for line in self.wait("Checkers"):
            if line.startswith("Fen: "):
                return line[5:]

    def quit(self):
        self.send("quit"); self.p.wait()


def main():
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 300
    out = sys.argv[2] if len(sys.argv) > 2 else "tools/openings.epd"
    sf_path = shutil.which("stockfish") or "/usr/games/stockfish"
    rng = random.Random(SEED)
    sf = Stockfish(sf_path)
    seen, epd, tries = set(), [], 0
    while len(epd) < count:
        tries += 1
        moves = []
        for _ in range(PLIES):
            candidates = [mv for _, mv in sf.search(moves, PICK_DEPTH, MULTIPV).values()]
            if not candidates:
                break
            moves.append(rng.choice(candidates))
        if len(moves) < PLIES:
            continue
        check = sf.search(moves, CHECK_DEPTH, 1).get(1)
        if not check or check[0] is None or abs(check[0]) > MAX_CP:
            continue
        fen = sf.fen(moves)
        key = " ".join(fen.split()[:4])          # position + side + castling + en passant
        if key in seen:
            continue
        seen.add(key)
        epd.append(f"{key} c0 \"{' '.join(moves)}\"; c1 \"sf_depth{CHECK_DEPTH} {check[0]:+d}cp\";")
        if len(epd) % 50 == 0:
            print(f"{len(epd)}/{count} openings ({tries} tried)", file=sys.stderr)
    sf.quit()
    with open(out, "w") as f:
        f.write("\n".join(epd) + "\n")
    print(f"wrote {len(epd)} balanced openings to {out} ({tries} lines tried)")


if __name__ == "__main__":
    main()

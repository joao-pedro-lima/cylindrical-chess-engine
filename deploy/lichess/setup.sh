#!/usr/bin/env bash
# Sets up the Lichess bot on a Debian VM. Run it on the VM, as your user (not root):
#     bash ~/cylindrical-chess-engine/deploy/lichess/setup.sh
# It expects the repository in ~/cylindrical-chess-engine. Safe to run again.
set -euo pipefail

REPO="$HOME/cylindrical-chess-engine"
BOT="$HOME/lichess-bot"

echo "== System packages"
# On a fresh VM, cloud-init upgrades the system at first boot and holds apt's lock:
# wait for it instead of failing.
if command -v cloud-init >/dev/null; then
    echo "waiting for cloud-init (first boot) to finish..."
    cloud-init status --wait >/dev/null || true
fi
APT="sudo apt-get -o DPkg::Lock::Timeout=900"
$APT update
$APT install -y build-essential git python3 python3-venv

echo "== Build the engine"
make -C "$REPO" bin/chess_engine
printf 'uci\nquit\n' | "$REPO/bin/chess_engine" | grep -q uciok && echo "engine answers UCI: ok"

echo "== lichess-bot"
if [ ! -d "$BOT/.git" ]; then
    git clone https://github.com/lichess-bot-devs/lichess-bot.git "$BOT"
else
    git -C "$BOT" pull --ff-only
fi
[ -d "$BOT/venv" ] || python3 -m venv "$BOT/venv"
"$BOT/venv/bin/python" -m pip install --upgrade pip
"$BOT/venv/bin/python" -m pip install -r "$BOT/requirements.txt"

echo "== Token file"
if [ ! -f "$BOT/.env" ]; then
    printf 'LICHESS_BOT_TOKEN=\n' > "$BOT/.env"
fi
chmod 600 "$BOT/.env"

echo "== systemd service (installed, not started)"
sudo cp "$REPO/deploy/lichess/lichess-bot.service" /etc/systemd/system/lichess-bot.service
sudo systemctl daemon-reload

cat <<EOF

Done. Next steps (see deploy/lichess/README.md):
  1. put the bot account's token in $BOT/.env  (nano $BOT/.env)
  2. upgrade the account to BOT, once:  cd $BOT && set -a && . ./.env && set +a && venv/bin/python lichess-bot.py -u --config $REPO/deploy/lichess/config.yml
  3. start it for good:                 sudo systemctl enable --now lichess-bot
EOF

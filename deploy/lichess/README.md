# Running chess_engine as a Lichess bot

Lichess has no cylindrical variant, so the bot plays **classical chess**:
`config.yml` sends `setoption name Variant value classical` to the engine.

| File | Role |
|---|---|
| `config.yml` | lichess-bot settings: the engine, and which challenges to accept |
| `setup.sh` | installs everything on a Debian VM (packages, engine build, lichess-bot, service) |
| `lichess-bot.service` | systemd service: starts the bot at boot and restarts it if it stops |

## Current setup

The VM is MiNET's `chess` VM (https://hosting.minet.net):

| | |
|---|---|
| Address | `wild-raven.h.minet.net`, Debian 13 |
| Resources | 3 cores, 3 GB RAM, 10 GB disk |
| Log in | `ssh -i ~/.ssh/minet_chess jp@wild-raven.h.minet.net` |
| Engine | `~/cylindrical-chess-engine/bin/chess_engine` |
| lichess-bot | `~/lichess-bot` (Python venv in `~/lichess-bot/venv`) |
| Token | `~/lichess-bot/.env`, readable only by `jp` |

## One-time steps

1. **Create a new Lichess account for the bot.** It must never have played a game;
   don't use your personal account.
2. While logged in as the bot account, **create a token** with the "Play games with the bot API"
   (`bot:play`) scope:
   https://lichess.org/account/oauth/token/create?scopes[]=bot:play&description=lichess-bot
   Lichess shows the token only once, and it works like a password: don't commit it and don't share it.
3. **Put the token on the VM:**
   ```bash
   ssh -i ~/.ssh/minet_chess jp@wild-raven.h.minet.net
   nano ~/lichess-bot/.env          # LICHESS_BOT_TOKEN=lip_xxxxxxxx
   ```
4. **Upgrade the account to BOT. This cannot be undone.** The account can then only play through the API.
   ```bash
   cd ~/lichess-bot && set -a && . ./.env && set +a
   venv/bin/python lichess-bot.py -u --config ~/cylindrical-chess-engine/deploy/lichess/config.yml
   ```
   After the upgrade, it starts the bot; stop it with Ctrl+C.
5. **Start the service** (runs now and at every boot):
   ```bash
   sudo systemctl enable --now lichess-bot
   ```

## Day to day

| Action | Command (on the VM) |
|---|---|
| Is it running? | `systemctl status lichess-bot` |
| Live logs | `journalctl -u lichess-bot -f` |
| Stop / start | `sudo systemctl stop lichess-bot` / `sudo systemctl start lichess-bot` |
| Update the engine | copy the new code (below), then `make -C ~/cylindrical-chess-engine bin/chess_engine && sudo systemctl restart lichess-bot` |
| Update lichess-bot | `bash ~/cylindrical-chess-engine/deploy/lichess/setup.sh`, then `sudo systemctl restart lichess-bot` |

To copy the code from your computer (from the repository folder; `bin/` and `.git` are skipped):

```bash
tar --exclude=./bin --exclude=./.git -czf - . | ssh -i ~/.ssh/minet_chess jp@wild-raven.h.minet.net 'tar -xzf - -C ~/cylindrical-chess-engine'
```

## Accepted challenges

Edit `config.yml` to change these, then restart the service:
- standard chess only;
- bullet, blitz, rapid and classical, from 1+0 to 30+20;
- correspondence (any number of days per move) and unlimited games: the engine thinks 60 s
  per move (`correspondence: move_time`);
- casual and rated;
- against humans and bots;
- one game at a time (`concurrency: 1`).

The engine is single-threaded, so each game at once uses one core; the VM has 3.

Lichess allows a bot at most 100 games a day against other bots, with no limit against humans.
Bots can't play UltraBullet.

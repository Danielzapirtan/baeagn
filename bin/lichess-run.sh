#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
BOT_HOME="${XDG_DATA_HOME:-$HOME/.local/share}/baeagn/lichess-bot"

if [[ ! -d "$BOT_HOME" ]]; then
    mkdir -p "$(dirname "$BOT_HOME")"
    git clone --depth 1 https://github.com/lichess-bot-devs/lichess-bot.git "$BOT_HOME"
elif [[ ! -f "$BOT_HOME/lichess-bot.py" ]]; then
    echo "Existing Lichess bot directory is incomplete: $BOT_HOME" >&2
    exit 1
fi

if [[ ! -x "$BOT_HOME/venv/bin/python" ]]; then
    python3 -m venv "$BOT_HOME/venv"
fi
if ! "$BOT_HOME/venv/bin/python" -c 'import backoff, chess, requests, rich, yaml' >/dev/null 2>&1; then
    "$BOT_HOME/venv/bin/python" -m pip install -r "$BOT_HOME/requirements.txt"
fi

(
    cd "$ROOT"
    _ICCF=0 _NOEDIT=2 _CHESS960=0 sh bin/build.sh
)

cp "$ROOT/bin/lichess_engine.py" "$BOT_HOME/homemade.py"
cp "$ROOT/config.yml" $BOT_HOME
if [[ ! -f "$BOT_HOME/config.yml" ]]; then
    cp "$BOT_HOME/config.yml.default" "$BOT_HOME/config.yml"
    "$BOT_HOME/venv/bin/python" - "$BOT_HOME/config.yml" "$BOT_HOME" <<'PY'
import sys
from pathlib import Path

import yaml

config_path = Path(sys.argv[1])
bot_home = sys.argv[2]
with config_path.open(encoding="utf-8") as config_file:
    config = yaml.safe_load(config_file)

config["engine"]["name"] = "Baeagn"
config["engine"]["dir"] = "."
config["engine"]["protocol"] = "homemade"
config["engine"]["working_dir"] = bot_home
config["challenge"].update({
    "concurrency": 1,
    "variants": ["standard"],
    "time_controls": ["blitz", "rapid", "classical"],
    "modes": ["rated"],
})
config["matchmaking"]["allow_matchmaking"] = True

with config_path.open("w", encoding="utf-8") as config_file:
    yaml.safe_dump(config, config_file, sort_keys=False)
PY
fi
chmod 600 "$BOT_HOME/config.yml"

if [[ -z "${LICHESS_BOT_TOKEN:-}" ]]; then
    if [[ ! -r /dev/tty ]]; then
        echo "Set LICHESS_BOT_TOKEN or run this script from an interactive terminal." >&2
        exit 1
    fi
    read -r -s -p "Lichess bot API token (input hidden): " LICHESS_BOT_TOKEN < /dev/tty
    printf '\n' > /dev/tty
fi
if [[ -z "$LICHESS_BOT_TOKEN" ]]; then
    echo "No Lichess bot API token was provided." >&2
    exit 1
fi
export LICHESS_BOT_TOKEN
export BAEAGN_EXECUTABLE="$ROOT/baeagn"

cd "$BOT_HOME"
exec "$BOT_HOME/venv/bin/python" lichess-bot.py

#! /usr/bin/bash

set -e

MODE=${1:-legacy}
if [ "$MODE" = four-pass ] || [ "$MODE" = four-pass-previous ]; then
  SCRIPT_DIR="$(cd -- "$(dirname -- "$0")" && pwd)"
  cd "$SCRIPT_DIR"

  if [ "$MODE" = four-pass ]; then
    WORKFLOW=four-pass-multiplex.yml
  else
    WORKFLOW=four-pass.yml
  fi

  export TZ=Europe/Bucharest
  USERNAME=antoniudanielzapirtan
  WORKFLOW_SIZE=4
  url="https://api.chess.com/pub/player/$USERNAME/games/to-move"
  curl -fsSL --retry 3 --retry-delay 2 --connect-timeout 10 --max-time 30 \
    -A 'baeagn/1.0 (+https://github.com/Danielzapirtan/baeagn)' \
    -H 'Accept: application/json' "$url" >"$HOME/games1.txt"
  COUNT=$(jq -er '.games | length' "$HOME/games1.txt")
  if [ "$COUNT" -eq 0 ]; then
    echo "No games to process"
    exit 0
  fi
  WORKFLOW_LIMIT=18
  [ "$MODE" = four-pass ] && WORKFLOW_LIMIT=72
  if [ "$COUNT" -gt "$WORKFLOW_LIMIT" ]; then
    echo "Found $COUNT games; limiting this batch to the first $WORKFLOW_LIMIT"
    COUNT=$WORKFLOW_LIMIT
  fi

  REF=$(git branch --show-current)
  if [ -z "$REF" ]; then
    echo "Cannot dispatch workflows from a detached HEAD" >&2
    exit 1
  fi
  workflow_number=0
  for ((start_index = 0; start_index < COUNT; start_index += WORKFLOW_SIZE)); do
    game_count=$((COUNT - start_index))
    if [ "$game_count" -gt "$WORKFLOW_SIZE" ]; then
      game_count=$WORKFLOW_SIZE
    fi

    game_indices=
    for ((offset = 0; offset < game_count; offset++)); do
      if [ -n "$game_indices" ]; then
        game_indices+=","
      fi
      game_indices+="$((start_index + offset))"
    done

    gh workflow run "$WORKFLOW" --ref "$REF" \
      --field "game_indices=[$game_indices]"
    workflow_number=$((workflow_number + 1))
    if (( workflow_number % 4 == 0 )); then
      sleep 5
    fi
  done
  echo "Dispatched $MODE analysis for $COUNT games in $workflow_number workflows"
  exit 0
elif [ "$MODE" != legacy ]; then
  echo "Usage: bash batch.sh [legacy|four-pass|four-pass-previous]" >&2
  exit 2
fi

cd $HOME/code/*/baeagn

export TZ=Europe/Bucharest
export USERNAME=antoniudanielzapirtan
NPROCESSORS=4

#ping -c 1 8.8.8.8 &>/dev/null
#[ $? -eq 2 ] && exit 0
url1="https://api.chess.com/pub/player/$USERNAME/games/to-move"
curl -fsSL --retry 3 --retry-delay 2 --connect-timeout 10 --max-time 30 \
	-A 'baeagn/1.0 (+https://github.com/Danielzapirtan/baeagn)' \
	-H 'Accept: application/json' "$url1" >"$HOME/games1.txt"
COUNT=$(jq '.games | length' $HOME/games1.txt)
[ "x$COUNT" = "x" ] && exit 0
[ $COUNT -gt 0 ] || exit 0
COUNTF=$COUNT
PAR=4
ST=15000
if [ $COUNTF -lt $PAR ]; then
	PAR=$COUNTF
fi
SESSION_TIME=$ST
REMAINING=$COUNT
ECART=0

while true; do
if [ $REMAINING -lt 1 ]; then
  echo "$COUNTF diagrams"
  echo "$SESSION_TIME"
  echo "All workflows triggered"
  exit
fi
if [ $REMAINING -lt $NPROCESSORS ]; then
  NPROCESSORS=$REMAINING
fi
REMAINING=$(($REMAINING - $NPROCESSORS))
COUNT=$NPROCESSORS
myltg=$SESSION_TIME

cat bench.yml \
  | sed -e "s/count/$COUNT/g" \
  | sed -e "s/username/$USERNAME/g" \
	| sed -e "s/mygn/$mygn/g" \
	| sed -e "s/myltg/$myltg/g" \
	| sed -e "s/ecart/$ECART/g" \
	>.github/workflows/bench.yml
date=$(date +%Y%m%d-%H%M%S)
echo $date
sh bin/wf >/dev/null 2>&1 &
sleep 5
ECART=$(($ECART + $NPROCESSORS))
done

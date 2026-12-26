#!/usr/bin/env bash

set -euo pipefail

STAGE=${1:?Usage: four-pass-multiplex.sh STAGE}
GAME_INDICES=${GAME_INDICES:?GAME_INDICES must be a JSON array}
CPU_SECONDS=${CPU_SECONDS:?CPU_SECONDS must be set}
ROOT_DIR="$(cd -- "$(dirname -- "$0")/.." && pwd)"

if ! jq -e 'type == "array" and length >= 1 and length <= 4 and
            all(.[]; type == "number" and . >= 0 and floor == .) and
            (length == (unique | length))' \
  <<<"$GAME_INDICES" >/dev/null; then
  echo "GAME_INDICES must be an array of one to four distinct non-negative integer indices" >&2
  exit 2
fi

case "$STAGE" in
  root-candidates|opponent-reply|our-continuation|compare-leaves) ;;
  *) echo "Unknown four-pass stage: $STAGE" >&2; exit 2 ;;
esac

mapfile -t indices < <(jq -r '.[]' <<<"$GAME_INDICES")

run_game() {
  local index=$1
  local dir="$ROOT_DIR/games/$index"
  cd "$dir"

  case "$STAGE" in
    root-candidates)
      cat game-fetch.log
      test -s start.fen
      ln -s "$ROOT_DIR/baeagn.c" baeagn.c
      trap 'rm -- baeagn.c' EXIT
      _ICCF=0 _NOEDIT=2 _CHESS960=0 sh "$ROOT_DIR/bin/build.sh"

      set +e
      ulimit -t "$CPU_SECONDS"
      ./baeagn go-two >root-search.log 2>&1
      engine_status=$?
      set -e
      if [ "$engine_status" -ne 0 ] &&
         [ "$engine_status" -ne 137 ] &&
         [ "$engine_status" -ne 152 ]; then
        cat root-search.log
        return "$engine_status"
      fi

      candidate_1=$(awk '$1 == "ROOT_CANDIDATE" && $2 == 1 { move = $3 } END { print move }' root-search.log)
      candidate_2=$(awk '$1 == "ROOT_CANDIDATE" && $2 == 2 { move = $3 } END { print move }' root-search.log)
      score_1=$(awk '$1 == "ROOT_CANDIDATE" && $2 == 1 { score = $4 } END { print score }' root-search.log)
      score_2=$(awk '$1 == "ROOT_CANDIDATE" && $2 == 2 { score = $4 } END { print score }' root-search.log)
      if [ -z "$candidate_1" ] || [ -z "$candidate_2" ] ||
         [ -z "$score_1" ] || [ -z "$score_2" ]; then
        cat root-search.log
        echo "Search did not record two completed root candidates" >&2
        return 1
      fi
      if [ "$engine_status" -eq 137 ]; then
        echo "Engine reached the CPU limit; using the last completed top-two result"
      fi
      printf '%s\n' "$candidate_1" >candidate-1.uci
      printf '%s\n' "$candidate_2" >candidate-2.uci
      printf '%s\n' "$score_1" >candidate-1.score
      printf '%s\n' "$score_2" >candidate-2.score
      printf 'Root candidate 1: %s (%s)\nRoot candidate 2: %s (%s)\n' \
        "$candidate_1" "$score_1" "$candidate_2" "$score_2"
      tail -n 5 root-search.log
      ;;
    opponent-reply)
      cat game-fetch.log
      candidate_1=$(cat candidate-1.uci)
      python "$ROOT_DIR/bin/apply_uci.py" initial.fen "$candidate_1" >after-candidate-1.fen
      cp after-candidate-1.fen start.fen
      ln -s "$ROOT_DIR/baeagn.c" baeagn.c
      trap 'rm -- baeagn.c' EXIT
      _ICCF=0 _NOEDIT=2 _CHESS960=0 sh "$ROOT_DIR/bin/build.sh"

      set +e
      ulimit -t "$CPU_SECONDS"
      ./baeagn go-uci >opponent-search.log 2>&1
      engine_status=$?
      set -e
      if [ "$engine_status" -ne 0 ] &&
         [ "$engine_status" -ne 137 ] &&
         [ "$engine_status" -ne 152 ]; then
        cat opponent-search.log
        return "$engine_status"
      fi
      opponent_reply=$(sed -n 's/^BESTMOVE //p' opponent-search.log | tail -n 1)
      if [ -z "$opponent_reply" ] || [ "$opponent_reply" = none ]; then
        cat opponent-search.log
        echo "No completed opponent reply was recorded" >&2
        return 1
      fi
      if [ "$engine_status" -eq 137 ]; then
        echo "Engine reached the CPU limit after recording a completed reply"
      fi
      python "$ROOT_DIR/bin/apply_uci.py" after-candidate-1.fen "$opponent_reply" >after-reply.fen
      printf '%s\n' "$opponent_reply" >opponent-reply.uci
      tail -n 5 opponent-search.log
      ;;
    our-continuation)
      cat game-fetch.log
      cp after-reply.fen start.fen
      ln -s "$ROOT_DIR/baeagn.c" baeagn.c
      trap 'rm -- baeagn.c' EXIT
      _ICCF=0 _NOEDIT=2 _CHESS960=0 sh "$ROOT_DIR/bin/build.sh"

      set +e
      ulimit -t "$CPU_SECONDS"
      ./baeagn go-uci >our-search.log 2>&1
      engine_status=$?
      set -e
      if [ "$engine_status" -ne 0 ] &&
         [ "$engine_status" -ne 137 ] &&
         [ "$engine_status" -ne 152 ]; then
        cat our-search.log
        return "$engine_status"
      fi
      our_move=$(sed -n 's/^BESTMOVE //p' our-search.log | tail -n 1)
      our_score=$(sed -n 's/^BESTSCORE //p' our-search.log | tail -n 1)
      if [ -z "$our_move" ] || [ "$our_move" = none ] || [ -z "$our_score" ]; then
        cat our-search.log
        echo "No completed move and score were recorded for our continuation" >&2
        return 1
      fi
      if [ "$engine_status" -eq 137 ]; then
        echo "Engine reached the CPU limit after recording a completed move and score"
      fi
      python "$ROOT_DIR/bin/apply_uci.py" after-reply.fen "$our_move" >variation-leaf.fen
      printf '%s\n' "$our_move" >our-move.uci
      printf '%s\n' "$our_score" >our-score.txt
      tail -n 5 our-search.log
      ;;
    compare-leaves)
      cat game-fetch.log
      candidate_1=$(cat candidate-1.uci)
      candidate_2=$(cat candidate-2.uci)
      opponent_reply=$(cat opponent-reply.uci)
      our_move=$(cat our-move.uci)
      candidate_2_root_score=$(cat candidate-2.score)
      variation_root_score=$(cat our-score.txt)

      candidate_2_opponent_score=$((-candidate_2_root_score))
      variation_opponent_score=$((-variation_root_score))

      printf 'Extended variation: %s %s %s\n' \
        "$candidate_1" "$opponent_reply" "$our_move"
      printf 'Variation leaf, opponent perspective: %s\n' \
        "$variation_opponent_score"
      printf 'Candidate 2 leaf: %s, opponent perspective: %s\n' \
        "$candidate_2" "$candidate_2_opponent_score"

      if [ "$variation_root_score" -ge "$candidate_2_root_score" ]; then
        selected_move=$candidate_1
        selected_score=$variation_root_score
        selected_line="$candidate_1 $opponent_reply $our_move"
      else
        selected_move=$candidate_2
        selected_score=$candidate_2_root_score
        selected_line=$candidate_2
      fi

      printf 'SELECTED_ROOT_MOVE %s\n' "$selected_move"
      printf 'SELECTED_LINE %s\n' "$selected_line"
      printf 'INHERITED_SCORE_ROOT_PERSPECTIVE %s\n' "$selected_score"
      ;;
  esac
}

if [ "$STAGE" = root-candidates ]; then
  for index in "${indices[@]}"; do
    mkdir -p "$ROOT_DIR/games/$index"
    (
      cd "$ROOT_DIR/games/$index"
      fisher=false sh "$ROOT_DIR/bin/dlpgn.sh" "$index" >game-fetch.log
      test -s start.fen
      cp start.fen initial.fen
    )
  done
fi

pids=()
for index in "${indices[@]}"; do
  if [ ! -d "$ROOT_DIR/games/$index" ]; then
    echo "Missing game directory for index $index" >&2
    exit 1
  fi
  (run_game "$index") >"$ROOT_DIR/games/$index/$STAGE-job.log" 2>&1 &
  pids+=("$!")
done

result=0
for pid in "${pids[@]}"; do
  if wait "$pid"; then
    :
  else
    result=1
  fi
done

for index in "${indices[@]}"; do
  echo "===== Game $index: $STAGE ====="
  if [ -f "$ROOT_DIR/games/$index/$STAGE-job.log" ]; then
    cat "$ROOT_DIR/games/$index/$STAGE-job.log"
  else
    echo "No stage log was produced" >&2
    result=1
  fi
done

exit "$result"

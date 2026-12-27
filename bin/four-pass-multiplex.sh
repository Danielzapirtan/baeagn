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

is_int() {
  [[ "$1" =~ ^-?[0-9]+$ ]]
}

is_loss_mate_score() {
  is_int "$1" && [ "$1" -le -15000 ]
}

is_win_mate_score() {
  is_int "$1" && [ "$1" -ge 15000 ]
}

show_fetch_log() {
  if [ -f game-fetch.log ]; then
    cat game-fetch.log
  fi
}

record_terminal() {
  local outcome=$1
  shift
  printf 'terminal\n' >game-status.txt
  printf '%s\n' "$STAGE" >resolved-stage.txt
  {
    printf 'OUTCOME %s\n' "$outcome"
    printf '%s\n' "$@"
  } >outcome-summary.txt
  cat outcome-summary.txt
}

record_failure() {
  printf 'failed\n' >game-status.txt
  printf '%s\n' "$STAGE" >failed-stage.txt
  {
    printf 'FAILED_IN_STAGE %s\n' "$STAGE"
    printf '%s\n' "$@"
  } >outcome-summary.txt
  printf '%s\n' "$@" >&2
}

check_already_done() {
  if [ ! -f game-status.txt ]; then
    return 1
  fi
  show_fetch_log
  if [ -f outcome-summary.txt ]; then
    cat outcome-summary.txt
  else
    printf 'Game already resolved with status: %s\n' "$(cat game-status.txt)"
  fi
  return 0
}

run_game() {
  local index=$1
  local dir="$ROOT_DIR/games/$index"
  cd "$dir"

  if check_already_done; then
    return 0
  fi

  case "$STAGE" in
    root-candidates)
      show_fetch_log
      if [ ! -s start.fen ]; then
        record_failure "Missing or empty start.fen"
        return 1
      fi

      local inspect_out pos_state legal_count
      if ! inspect_out=$(python "$ROOT_DIR/bin/apply_uci.py" --inspect start.fen); then
        record_failure "Failed to inspect start.fen"
        return 1
      fi
      read -r pos_state legal_count <<<"$inspect_out"
      case "$pos_state" in
        OK) ;;
        CHECKMATE)
          record_terminal OPPONENT_MATED_US \
            "RECOMMENDATION RESIGN" \
            "Game over: opponent mated us at the root position."
          return 0
          ;;
        MISSING_OUR_KING)
          record_terminal OPPONENT_MATED_US \
            "RECOMMENDATION RESIGN" \
            "Game over: our king is missing (simulated mate by king capture)."
          return 0
          ;;
        MISSING_OPPONENT_KING|OPPONENT_IN_CHECK)
          record_terminal WE_MATED_OPPONENT \
            "Game over: opponent king missing or already in check on our turn (simulated mate by king capture)."
          return 0
          ;;
        MISSING_BOTH_KINGS)
          record_terminal GAME_OVER \
            "Game over: both kings are missing from the root position."
          return 0
          ;;
        STALEMATE|INSUFFICIENT_MATERIAL|NO_LEGAL_MOVES)
          record_terminal DRAW \
            "Game over: $pos_state at the root position."
          return 0
          ;;
        *)
          record_failure "Unexpected root position status: $inspect_out"
          return 1
          ;;
      esac

      ln -sf "$ROOT_DIR/baeagn.c" baeagn.c
      trap 'rm -f -- baeagn.c' EXIT
      if ! _ICCF=0 _NOEDIT=2 _CHESS960=0 sh "$ROOT_DIR/bin/build.sh"; then
        record_failure "Failed to build baeagn"
        return 1
      fi

      set +e
      ulimit -t "$CPU_SECONDS"
      ./baeagn go-two >root-search.log 2>&1
      engine_status=$?
      set -e
      if [ "$engine_status" -ne 0 ] &&
         [ "$engine_status" -ne 137 ] &&
         [ "$engine_status" -ne 152 ]; then
        cat root-search.log
        record_failure "Engine exited with status $engine_status during root-candidates"
        return "$engine_status"
      fi

      candidate_1=$(awk '$1 == "ROOT_CANDIDATE" && $2 == 1 { move = $3 } END { print move }' root-search.log)
      candidate_2=$(awk '$1 == "ROOT_CANDIDATE" && $2 == 2 { move = $3 } END { print move }' root-search.log)
      score_1=$(awk '$1 == "ROOT_CANDIDATE" && $2 == 1 { score = $4 } END { print score }' root-search.log)
      score_2=$(awk '$1 == "ROOT_CANDIDATE" && $2 == 2 { score = $4 } END { print score }' root-search.log)
      best_score=$(sed -n 's/^BESTSCORE //p' root-search.log | tail -n 1)

      if [ -z "$candidate_1" ] || [ -z "$score_1" ]; then
        cat root-search.log
        if is_loss_mate_score "$best_score"; then
          record_terminal RESIGN \
            "RECOMMENDATION RESIGN" \
            "Engine detected mate against us (score $best_score) with no root candidate move." \
            "INHERITED_SCORE_ROOT_PERSPECTIVE $best_score"
          return 0
        fi
        record_failure "Search did not record any completed root candidate"
        return 1
      fi
      if [ "$engine_status" -eq 137 ] || [ "$engine_status" -eq 152 ]; then
        echo "Engine reached the CPU limit; using the last completed root result"
      fi

      local check_1_out check_1_status check_1_state
      if ! check_1_out=$(python "$ROOT_DIR/bin/apply_uci.py" --check initial.fen "$candidate_1" after-candidate-1.fen); then
        record_failure "Failed to validate root candidate 1 ($candidate_1)"
        return 1
      fi
      read -r check_1_status check_1_state <<<"$check_1_out"
      if [ "$check_1_status" = ILLEGAL ]; then
        cat root-search.log
        if is_loss_mate_score "$score_1"; then
          record_terminal RESIGN \
            "RECOMMENDATION RESIGN" \
            "Engine proposed illegal root candidate $candidate_1 with mate score $score_1 (mate simulated by king capture)." \
            "INHERITED_SCORE_ROOT_PERSPECTIVE $score_1"
          return 0
        fi
        record_failure "Engine proposed illegal root candidate $candidate_1 (score $score_1)"
        return 1
      fi

      printf '%s\n' "$candidate_1" >candidate-1.uci
      printf '%s\n' "$score_1" >candidate-1.score

      if [ "$check_1_state" = CHECKMATE ]; then
        record_terminal WE_MATED_OPPONENT \
          "Our move $candidate_1 delivers checkmate." \
          "SELECTED_ROOT_MOVE $candidate_1" \
          "SELECTED_LINE $candidate_1" \
          "INHERITED_SCORE_ROOT_PERSPECTIVE $score_1"
        tail -n 5 root-search.log
        return 0
      fi

      if [ "$check_1_state" = STALEMATE ] || [ "$check_1_state" = INSUFFICIENT_MATERIAL ]; then
        if [ -n "$candidate_2" ] && is_int "$score_2" && [ "$score_2" -gt 0 ]; then
          local check_2_out check_2_status check_2_state
          if check_2_out=$(python "$ROOT_DIR/bin/apply_uci.py" --check initial.fen "$candidate_2"); then
            read -r check_2_status check_2_state <<<"$check_2_out"
            if [ "$check_2_status" = LEGAL ]; then
              printf '%s\n' "$candidate_2" >candidate-2.uci
              printf '%s\n' "$score_2" >candidate-2.score
              record_terminal AVOIDED_DRAW \
                "Candidate 1 ($candidate_1) leads to $check_1_state; selecting candidate 2 ($candidate_2)." \
                "SELECTED_ROOT_MOVE $candidate_2" \
                "SELECTED_LINE $candidate_2" \
                "INHERITED_SCORE_ROOT_PERSPECTIVE $score_2"
              tail -n 5 root-search.log
              return 0
            fi
          fi
        fi
        record_terminal DRAW \
          "Our move $candidate_1 leads to $check_1_state." \
          "SELECTED_ROOT_MOVE $candidate_1" \
          "SELECTED_LINE $candidate_1" \
          "INHERITED_SCORE_ROOT_PERSPECTIVE 0"
        tail -n 5 root-search.log
        return 0
      fi

      if is_loss_mate_score "$score_1"; then
        record_terminal RESIGN \
          "RECOMMENDATION RESIGN" \
          "Engine detected forced mate against us (score $score_1)." \
          "BEST_LEGAL_MOVE $candidate_1" \
          "INHERITED_SCORE_ROOT_PERSPECTIVE $score_1"
        tail -n 5 root-search.log
        return 0
      fi

      if [ -z "$candidate_2" ] || [ -z "$score_2" ]; then
        record_terminal SINGLE_CANDIDATE \
          "Only one completed root candidate was recorded." \
          "SELECTED_ROOT_MOVE $candidate_1" \
          "SELECTED_LINE $candidate_1" \
          "INHERITED_SCORE_ROOT_PERSPECTIVE $score_1"
        tail -n 5 root-search.log
        return 0
      fi

      local check_2_out check_2_status check_2_state
      if ! check_2_out=$(python "$ROOT_DIR/bin/apply_uci.py" --check initial.fen "$candidate_2"); then
        record_failure "Failed to validate root candidate 2 ($candidate_2)"
        return 1
      fi
      read -r check_2_status check_2_state <<<"$check_2_out"
      if [ "$check_2_status" = ILLEGAL ]; then
        if [ "${legal_count:-0}" -eq 1 ] || is_loss_mate_score "$score_2"; then
          record_terminal SINGLE_CANDIDATE \
            "Candidate 2 ($candidate_2, score $score_2) is illegal; selecting legal candidate 1 ($candidate_1)." \
            "SELECTED_ROOT_MOVE $candidate_1" \
            "SELECTED_LINE $candidate_1" \
            "INHERITED_SCORE_ROOT_PERSPECTIVE $score_1"
          tail -n 5 root-search.log
          return 0
        fi
        record_failure "Engine proposed illegal root candidate 2 ($candidate_2, score $score_2)"
        return 1
      fi

      printf '%s\n' "$candidate_2" >candidate-2.uci
      printf '%s\n' "$score_2" >candidate-2.score
      printf 'Root candidate 1: %s (%s)\nRoot candidate 2: %s (%s)\n' \
        "$candidate_1" "$score_1" "$candidate_2" "$score_2"
      tail -n 5 root-search.log
      ;;
    opponent-reply)
      show_fetch_log
      candidate_1=$(cat candidate-1.uci)
      candidate_1_score=$(cat candidate-1.score)
      candidate_2=$(cat candidate-2.uci)
      candidate_2_score=$(cat candidate-2.score)

      local check_c1_out check_c1_status check_c1_state
      if ! check_c1_out=$(python "$ROOT_DIR/bin/apply_uci.py" --check initial.fen "$candidate_1" after-candidate-1.fen); then
        record_failure "Failed to apply root candidate 1 ($candidate_1)"
        return 1
      fi
      read -r check_c1_status check_c1_state <<<"$check_c1_out"
      if [ "$check_c1_status" = ILLEGAL ]; then
        record_failure "Candidate 1 ($candidate_1) is not legal in initial.fen"
        return 1
      fi
      if [ "$check_c1_state" = CHECKMATE ]; then
        record_terminal WE_MATED_OPPONENT \
          "Our move $candidate_1 delivers checkmate." \
          "SELECTED_ROOT_MOVE $candidate_1" \
          "SELECTED_LINE $candidate_1" \
          "INHERITED_SCORE_ROOT_PERSPECTIVE $candidate_1_score"
        return 0
      fi
      if [ "$check_c1_state" = STALEMATE ] || [ "$check_c1_state" = INSUFFICIENT_MATERIAL ]; then
        record_terminal DRAW \
          "Our move $candidate_1 leads to $check_c1_state." \
          "SELECTED_ROOT_MOVE $candidate_1" \
          "SELECTED_LINE $candidate_1" \
          "INHERITED_SCORE_ROOT_PERSPECTIVE 0"
        return 0
      fi

      local opp_pos_out opp_pos_state
      if ! opp_pos_out=$(python "$ROOT_DIR/bin/apply_uci.py" --inspect after-candidate-1.fen); then
        record_failure "Failed to inspect after-candidate-1.fen"
        return 1
      fi
      read -r opp_pos_state _ <<<"$opp_pos_out"
      case "$opp_pos_state" in
        OK) ;;
        CHECKMATE|MISSING_OUR_KING)
          record_terminal WE_MATED_OPPONENT \
            "Our move $candidate_1 mates the opponent ($opp_pos_state)." \
            "SELECTED_ROOT_MOVE $candidate_1" \
            "SELECTED_LINE $candidate_1" \
            "INHERITED_SCORE_ROOT_PERSPECTIVE $candidate_1_score"
          return 0
          ;;
        STALEMATE|INSUFFICIENT_MATERIAL|NO_LEGAL_MOVES)
          record_terminal DRAW \
            "Position after $candidate_1 is $opp_pos_state." \
            "SELECTED_ROOT_MOVE $candidate_1" \
            "SELECTED_LINE $candidate_1" \
            "INHERITED_SCORE_ROOT_PERSPECTIVE 0"
          return 0
          ;;
        *)
          record_failure "Unexpected position after candidate 1: $opp_pos_out"
          return 1
          ;;
      esac

      cp after-candidate-1.fen start.fen
      ln -sf "$ROOT_DIR/baeagn.c" baeagn.c
      trap 'rm -f -- baeagn.c' EXIT
      if ! _ICCF=0 _NOEDIT=2 _CHESS960=0 sh "$ROOT_DIR/bin/build.sh"; then
        record_failure "Failed to build baeagn"
        return 1
      fi

      set +e
      ulimit -t "$CPU_SECONDS"
      ./baeagn go-uci >opponent-search.log 2>&1
      engine_status=$?
      set -e
      if [ "$engine_status" -ne 0 ] &&
         [ "$engine_status" -ne 137 ] &&
         [ "$engine_status" -ne 152 ]; then
        cat opponent-search.log
        record_failure "Engine exited with status $engine_status during opponent-reply"
        return "$engine_status"
      fi

      opponent_reply=$(sed -n 's/^BESTMOVE //p' opponent-search.log | tail -n 1)
      opponent_score=$(sed -n 's/^BESTSCORE //p' opponent-search.log | tail -n 1)
      if [ -z "$opponent_reply" ] || [ "$opponent_reply" = none ]; then
        cat opponent-search.log
        if is_loss_mate_score "$opponent_score"; then
          win_score=$((-opponent_score))
          record_terminal WE_MATED_OPPONENT \
            "Opponent has no legal non-mated reply after $candidate_1 (engine mate score $opponent_score)." \
            "SELECTED_ROOT_MOVE $candidate_1" \
            "SELECTED_LINE $candidate_1" \
            "INHERITED_SCORE_ROOT_PERSPECTIVE $win_score"
          return 0
        fi
        record_failure "No completed opponent reply was recorded"
        return 1
      fi
      if [ "$engine_status" -eq 137 ] || [ "$engine_status" -eq 152 ]; then
        echo "Engine reached the CPU limit after recording a completed reply"
      fi

      local check_opp_out check_opp_status check_opp_state
      if ! check_opp_out=$(python "$ROOT_DIR/bin/apply_uci.py" --check after-candidate-1.fen "$opponent_reply" after-reply.fen); then
        record_failure "Failed to validate opponent reply ($opponent_reply)"
        return 1
      fi
      read -r check_opp_status check_opp_state <<<"$check_opp_out"
      if [ "$check_opp_status" = ILLEGAL ]; then
        cat opponent-search.log
        if is_loss_mate_score "$opponent_score"; then
          win_score=$((-opponent_score))
          record_terminal WE_MATED_OPPONENT \
            "Engine proposed illegal opponent reply $opponent_reply with mate score $opponent_score (mate simulated by king capture); playing $candidate_1." \
            "SELECTED_ROOT_MOVE $candidate_1" \
            "SELECTED_LINE $candidate_1" \
            "INHERITED_SCORE_ROOT_PERSPECTIVE $win_score"
          return 0
        fi
        record_failure "Engine proposed illegal opponent reply $opponent_reply (score $opponent_score)"
        return 1
      fi

      printf '%s\n' "$opponent_reply" >opponent-reply.uci
      if [ -n "$opponent_score" ]; then
        printf '%s\n' "$opponent_score" >opponent-score.txt
      fi

      if [ "$check_opp_state" = CHECKMATE ]; then
        if is_int "$candidate_2_score" && ! is_loss_mate_score "$candidate_2_score"; then
          record_terminal AVOIDED_MATE \
            "Line $candidate_1 $opponent_reply leads to opponent mating us; selecting $candidate_2 instead." \
            "SELECTED_ROOT_MOVE $candidate_2" \
            "SELECTED_LINE $candidate_2" \
            "INHERITED_SCORE_ROOT_PERSPECTIVE $candidate_2_score"
        else
          record_terminal OPPONENT_MATED_US \
            "RECOMMENDATION RESIGN" \
            "Opponent mates us after $candidate_1 $opponent_reply, and candidate 2 ($candidate_2, score $candidate_2_score) also loses to mate." \
            "INHERITED_SCORE_ROOT_PERSPECTIVE $candidate_2_score"
        fi
        tail -n 5 opponent-search.log
        return 0
      fi

      if [ "$check_opp_state" = STALEMATE ] || [ "$check_opp_state" = INSUFFICIENT_MATERIAL ]; then
        if is_int "$candidate_2_score" && [ "$candidate_2_score" -gt 0 ]; then
          record_terminal AVOIDED_DRAW \
            "Line $candidate_1 $opponent_reply leads to $check_opp_state; selecting candidate 2 ($candidate_2)." \
            "SELECTED_ROOT_MOVE $candidate_2" \
            "SELECTED_LINE $candidate_2" \
            "INHERITED_SCORE_ROOT_PERSPECTIVE $candidate_2_score"
        else
          record_terminal DRAW \
            "Line $candidate_1 $opponent_reply leads to $check_opp_state." \
            "SELECTED_ROOT_MOVE $candidate_1" \
            "SELECTED_LINE $candidate_1 $opponent_reply" \
            "INHERITED_SCORE_ROOT_PERSPECTIVE 0"
        fi
        tail -n 5 opponent-search.log
        return 0
      fi

      tail -n 5 opponent-search.log
      ;;
    our-continuation)
      show_fetch_log
      candidate_1=$(cat candidate-1.uci)
      candidate_2=$(cat candidate-2.uci)
      candidate_2_score=$(cat candidate-2.score)
      opponent_reply=$(cat opponent-reply.uci)

      local our_pos_out our_pos_state
      if ! our_pos_out=$(python "$ROOT_DIR/bin/apply_uci.py" --inspect after-reply.fen); then
        record_failure "Failed to inspect after-reply.fen"
        return 1
      fi
      read -r our_pos_state _ <<<"$our_pos_out"
      case "$our_pos_state" in
        OK) ;;
        CHECKMATE|MISSING_OUR_KING)
          if is_int "$candidate_2_score" && ! is_loss_mate_score "$candidate_2_score"; then
            record_terminal AVOIDED_MATE \
              "Opponent mated us after $candidate_1 $opponent_reply ($our_pos_state); selecting $candidate_2 instead." \
              "SELECTED_ROOT_MOVE $candidate_2" \
              "SELECTED_LINE $candidate_2" \
              "INHERITED_SCORE_ROOT_PERSPECTIVE $candidate_2_score"
          else
            record_terminal OPPONENT_MATED_US \
              "RECOMMENDATION RESIGN" \
              "Opponent mated us after $candidate_1 $opponent_reply ($our_pos_state), and candidate 2 ($candidate_2, score $candidate_2_score) also loses to mate." \
              "INHERITED_SCORE_ROOT_PERSPECTIVE $candidate_2_score"
          fi
          return 0
          ;;
        STALEMATE|INSUFFICIENT_MATERIAL|NO_LEGAL_MOVES)
          if is_int "$candidate_2_score" && [ "$candidate_2_score" -gt 0 ]; then
            record_terminal AVOIDED_DRAW \
              "Line $candidate_1 $opponent_reply leads to $our_pos_state; selecting candidate 2 ($candidate_2)." \
              "SELECTED_ROOT_MOVE $candidate_2" \
              "SELECTED_LINE $candidate_2" \
              "INHERITED_SCORE_ROOT_PERSPECTIVE $candidate_2_score"
          else
            record_terminal DRAW \
              "Line $candidate_1 $opponent_reply leads to $our_pos_state." \
              "SELECTED_ROOT_MOVE $candidate_1" \
              "SELECTED_LINE $candidate_1 $opponent_reply" \
              "INHERITED_SCORE_ROOT_PERSPECTIVE 0"
          fi
          return 0
          ;;
        *)
          record_failure "Unexpected position after opponent reply: $our_pos_out"
          return 1
          ;;
      esac

      cp after-reply.fen start.fen
      ln -sf "$ROOT_DIR/baeagn.c" baeagn.c
      trap 'rm -f -- baeagn.c' EXIT
      if ! _ICCF=0 _NOEDIT=2 _CHESS960=0 sh "$ROOT_DIR/bin/build.sh"; then
        record_failure "Failed to build baeagn"
        return 1
      fi

      set +e
      ulimit -t "$CPU_SECONDS"
      ./baeagn go-uci >our-search.log 2>&1
      engine_status=$?
      set -e
      if [ "$engine_status" -ne 0 ] &&
         [ "$engine_status" -ne 137 ] &&
         [ "$engine_status" -ne 152 ]; then
        cat our-search.log
        record_failure "Engine exited with status $engine_status during our-continuation"
        return "$engine_status"
      fi

      our_move=$(sed -n 's/^BESTMOVE //p' our-search.log | tail -n 1)
      our_score=$(sed -n 's/^BESTSCORE //p' our-search.log | tail -n 1)
      if [ -z "$our_move" ] || [ "$our_move" = none ] || [ -z "$our_score" ]; then
        cat our-search.log
        if [ -n "$our_score" ] && is_loss_mate_score "$our_score"; then
          if is_int "$candidate_2_score" && [ "$candidate_2_score" -gt "$our_score" ] && ! is_loss_mate_score "$candidate_2_score"; then
            record_terminal AVOIDED_MATE \
              "Mate against us detected in line $candidate_1 $opponent_reply (score $our_score); selecting $candidate_2 instead." \
              "SELECTED_ROOT_MOVE $candidate_2" \
              "SELECTED_LINE $candidate_2" \
              "INHERITED_SCORE_ROOT_PERSPECTIVE $candidate_2_score"
          else
            record_terminal RESIGN \
              "RECOMMENDATION RESIGN" \
              "Mate against us detected in line $candidate_1 $opponent_reply (score $our_score) and candidate 2 ($candidate_2, score $candidate_2_score) also loses to mate." \
              "INHERITED_SCORE_ROOT_PERSPECTIVE $our_score"
          fi
          return 0
        fi
        record_failure "No completed move and score were recorded for our continuation"
        return 1
      fi
      if [ "$engine_status" -eq 137 ] || [ "$engine_status" -eq 152 ]; then
        echo "Engine reached the CPU limit after recording a completed move and score"
      fi

      local check_our_out check_our_status check_our_state
      if ! check_our_out=$(python "$ROOT_DIR/bin/apply_uci.py" --check after-reply.fen "$our_move" variation-leaf.fen); then
        record_failure "Failed to validate our continuation move ($our_move)"
        return 1
      fi
      read -r check_our_status check_our_state <<<"$check_our_out"
      if [ "$check_our_status" = ILLEGAL ]; then
        cat our-search.log
        if is_loss_mate_score "$our_score"; then
          if is_int "$candidate_2_score" && [ "$candidate_2_score" -gt "$our_score" ] && ! is_loss_mate_score "$candidate_2_score"; then
            record_terminal AVOIDED_MATE \
              "Engine proposed illegal move $our_move with mate score $our_score in line $candidate_1 $opponent_reply; selecting $candidate_2 instead." \
              "SELECTED_ROOT_MOVE $candidate_2" \
              "SELECTED_LINE $candidate_2" \
              "INHERITED_SCORE_ROOT_PERSPECTIVE $candidate_2_score"
          else
            record_terminal RESIGN \
              "RECOMMENDATION RESIGN" \
              "Engine proposed illegal move $our_move with mate score $our_score in line $candidate_1 $opponent_reply (mate simulated by king capture)." \
              "INHERITED_SCORE_ROOT_PERSPECTIVE $our_score"
          fi
          return 0
        fi
        record_failure "Engine proposed illegal continuation move $our_move (score $our_score)"
        return 1
      fi

      if [ "$check_our_state" = CHECKMATE ]; then
        printf 'WE_MATED_OPPONENT\n' >our-leaf-outcome.txt
      elif [ "$check_our_state" = STALEMATE ] || [ "$check_our_state" = INSUFFICIENT_MATERIAL ]; then
        printf 'DRAW\n' >our-leaf-outcome.txt
        our_score=0
      fi

      printf '%s\n' "$our_move" >our-move.uci
      printf '%s\n' "$our_score" >our-score.txt
      tail -n 5 our-search.log
      ;;
    compare-leaves)
      show_fetch_log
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
        if [ -f our-leaf-outcome.txt ]; then
          printf 'OUTCOME %s\n' "$(cat our-leaf-outcome.txt)"
        fi
      else
        selected_move=$candidate_2
        selected_score=$candidate_2_root_score
        selected_line=$candidate_2
      fi

      if is_loss_mate_score "$selected_score"; then
        printf 'OUTCOME RESIGN\n'
        printf 'RECOMMENDATION RESIGN\n'
      fi

      printf 'SELECTED_ROOT_MOVE %s\n' "$selected_move"
      printf 'SELECTED_LINE %s\n' "$selected_line"
      printf 'INHERITED_SCORE_ROOT_PERSPECTIVE %s\n' "$selected_score"
      ;;
  esac
}

result=0
if [ "$STAGE" = root-candidates ]; then
  for index in "${indices[@]}"; do
    mkdir -p "$ROOT_DIR/games/$index"
    if ! (
      cd "$ROOT_DIR/games/$index" &&
        fisher=false sh "$ROOT_DIR/bin/dlpgn.sh" "$index" >game-fetch.log 2>&1 &&
        test -s start.fen &&
        cp start.fen initial.fen
    ); then
      printf 'failed\n' >"$ROOT_DIR/games/$index/game-status.txt"
      printf 'root-candidates\n' >"$ROOT_DIR/games/$index/failed-stage.txt"
      {
        printf 'FAILED_IN_STAGE root-candidates\n'
        printf 'Failed to fetch game %s\n' "$index"
        if [ -f "$ROOT_DIR/games/$index/game-fetch.log" ]; then
          cat "$ROOT_DIR/games/$index/game-fetch.log"
        fi
      } >"$ROOT_DIR/games/$index/outcome-summary.txt"
      result=1
    fi
  done
fi

pids=()
for index in "${indices[@]}"; do
  mkdir -p "$ROOT_DIR/games/$index"
  if [ "$STAGE" != root-candidates ] &&
     [ ! -f "$ROOT_DIR/games/$index/game-status.txt" ] &&
     [ ! -f "$ROOT_DIR/games/$index/initial.fen" ]; then
    printf 'failed\n' >"$ROOT_DIR/games/$index/game-status.txt"
    printf '%s\n' "$STAGE" >"$ROOT_DIR/games/$index/failed-stage.txt"
    {
      printf 'FAILED_IN_STAGE %s\n' "$STAGE"
      printf 'Missing game state for index %s\n' "$index"
    } >"$ROOT_DIR/games/$index/outcome-summary.txt"
    result=1
    continue
  fi
  (run_game "$index") >"$ROOT_DIR/games/$index/$STAGE-job.log" 2>&1 &
  pids+=("$!")
done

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

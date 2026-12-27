#!/usr/bin/env python3

import sys

import chess


def terminal_state(board: chess.Board) -> str:
    white_king = board.king(chess.WHITE)
    black_king = board.king(chess.BLACK)
    if white_king is None and black_king is None:
        return "MISSING_BOTH_KINGS"
    if board.king(board.turn) is None:
        return "MISSING_OUR_KING"
    if board.king(not board.turn) is None:
        return "MISSING_OPPONENT_KING"
    if board.was_into_check():
        return "OPPONENT_IN_CHECK"
    if board.is_checkmate():
        return "CHECKMATE"
    if board.is_stalemate():
        return "STALEMATE"
    if board.is_insufficient_material():
        return "INSUFFICIENT_MATERIAL"
    if board.legal_moves.count() == 0:
        return "NO_LEGAL_MOVES"
    return "OK"


def inspect_fen(fen_path: str) -> None:
    with open(fen_path, encoding="utf-8") as fen_file:
        board = chess.Board(fen_file.read().strip())

    state = terminal_state(board)
    if state == "OK":
        print(f"OK {board.legal_moves.count()}")
    else:
        print(state)


def check_move(fen_path: str, uci_move: str, out_fen_path: str | None = None) -> None:
    with open(fen_path, encoding="utf-8") as fen_file:
        board = chess.Board(fen_file.read().strip())

    try:
        move = chess.Move.from_uci(uci_move)
    except ValueError:
        print("ILLEGAL")
        return

    if move not in board.legal_moves:
        print("ILLEGAL")
        return

    board.push(move)
    if out_fen_path is not None:
        with open(out_fen_path, "w", encoding="utf-8") as out_file:
            out_file.write(board.fen() + "\n")

    print(f"LEGAL {terminal_state(board)}")


def main() -> None:
    if len(sys.argv) == 3 and sys.argv[1] == "--inspect":
        inspect_fen(sys.argv[2])
        return

    if len(sys.argv) in (4, 5) and sys.argv[1] == "--check":
        out_fen_path = sys.argv[4] if len(sys.argv) == 5 else None
        check_move(sys.argv[2], sys.argv[3], out_fen_path)
        return

    if len(sys.argv) != 3:
        raise SystemExit(
            "usage: apply_uci.py FEN_FILE UCI_MOVE | "
            "apply_uci.py --inspect FEN_FILE | "
            "apply_uci.py --check FEN_FILE UCI_MOVE [OUT_FEN_FILE]"
        )

    with open(sys.argv[1], encoding="utf-8") as fen_file:
        board = chess.Board(fen_file.read().strip())

    move = chess.Move.from_uci(sys.argv[2])
    if move not in board.legal_moves:
        raise ValueError(f"engine move is not legal in the supplied FEN: {sys.argv[2]}")

    board.push(move)
    print(board.fen())


if __name__ == "__main__":
    main()

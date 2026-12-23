#!/usr/bin/env python3

import sys

import chess


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit("usage: apply_uci.py FEN_FILE UCI_MOVE")

    with open(sys.argv[1], encoding="utf-8") as fen_file:
        board = chess.Board(fen_file.read().strip())

    move = chess.Move.from_uci(sys.argv[2])
    if move not in board.legal_moves:
        raise ValueError(f"engine move is not legal in the supplied FEN: {sys.argv[2]}")

    board.push(move)
    print(board.fen())


if __name__ == "__main__":
    main()

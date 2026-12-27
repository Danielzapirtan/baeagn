#!/usr/bin/env python3

import logging
import os
import shutil
import subprocess
import tempfile
import threading
import time
from pathlib import Path
from queue import Empty, Queue

import chess
from chess.engine import Limit, PlayResult

from lib.engine_wrapper import MinimalEngine
from lib.lichess_types import MOVE


logger = logging.getLogger(__name__)


def _read_output(stream, lines):
    for line in stream:
        lines.put(line.rstrip("\n"))
    lines.put(None)


def _search_time(board: chess.Board, limit: Limit) -> float:
    if isinstance(limit.time, (int, float)) and limit.time > 0:
        return min(6.0, max(0.2, float(limit.time)))

    if board.turn == chess.WHITE:
        clock, increment = limit.white_clock, limit.white_inc
    else:
        clock, increment = limit.black_clock, limit.black_inc

    if isinstance(clock, (int, float)):
        inc = increment if isinstance(increment, (int, float)) else 0.0
        return min(240.0, max(0.2, float(clock) / 30.0 + float(inc) * 0.8))

    return 3.0


class ExampleEngine(MinimalEngine):
    pass


class Baeagn(ExampleEngine):
    def search(
        self,
        board: chess.Board,
        time_limit: Limit,
        ponder: bool,
        draw_offered: bool,
        root_moves: MOVE,
    ) -> PlayResult:
        del ponder
        allowed_moves = root_moves if isinstance(root_moves, list) else None
        legal_moves = list(board.legal_moves)
        if allowed_moves is not None:
            legal_moves = [move for move in legal_moves if move in allowed_moves]
        if not legal_moves:
            raise RuntimeError("Baeagn was asked to move with no allowed legal moves")

        executable = os.environ.get("BAEAGN_EXECUTABLE")
        if not executable:
            raise RuntimeError("BAEAGN_EXECUTABLE is not set; start Baeagn with bin/lichess-run.sh")

        best_move = None
        lines = Queue()
        with tempfile.TemporaryDirectory(prefix="baeagn-lichess-") as work_dir:
            Path(work_dir, "start.fen").write_text(board.fen() + "\n", encoding="utf-8")
            book_dir = Path(executable).resolve().parent
            for book_name in ("bookw.bob", "bookb.bob"):
                book_path = book_dir / book_name
                if not book_path.is_file():
                    raise RuntimeError(f"Opening book is missing: {book_path}")
                shutil.copyfile(book_path, Path(work_dir, book_name))
            process = subprocess.Popen(
                [executable, "go-uci"],
                cwd=work_dir,
                stdout=subprocess.PIPE,
                stderr=None,
                text=True,
                bufsize=1,
            )
            if process.stdout is None:
                raise RuntimeError("Could not capture Baeagn search output")

            reader = threading.Thread(
                target=_read_output,
                args=(process.stdout, lines),
                daemon=True,
            )
            reader.start()
            deadline = time.monotonic() + _search_time(board, time_limit)
            finished = False
            try:
                while time.monotonic() < deadline:
                    try:
                        line = lines.get(timeout=max(0.01, deadline - time.monotonic()))
                    except Empty:
                        break
                    if line is None:
                        finished = True
                        break
                    if line.startswith("BESTMOVE "):
                        move_text = line.split(maxsplit=1)[1]
                        if move_text == "none":
                            continue
                        move = chess.Move.from_uci(move_text)
                        if move in legal_moves:
                            best_move = move
            finally:
                if process.poll() is None:
                    process.terminate()
                try:
                    process.wait(timeout=1)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
                reader.join(timeout=1)
                process.stdout.close()

        if best_move is None:
            raise RuntimeError("Baeagn did not return an allowed legal move before its search time expired")
        if not finished:
            logger.debug("Stopped Baeagn after its allotted search time")
        return PlayResult(best_move, None, draw_offered=draw_offered)

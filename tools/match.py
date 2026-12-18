#!/usr/bin/env python3
"""Plays our engine against another engine and prints how strong it is.

Two modes:
  --old PATH         the opponent is an older version of our engine
  --stockfish        the opponent is Stockfish with its strength limited to --sf-elo

Every opening is played twice, once with each colour, so luck in the opening cancels out.
Needs:  pip install chess
"""

import argparse
import math
import os
import random
import shutil
import sys
import time
from multiprocessing import Pool

import chess
import chess.engine

MAX_PLIES = 300          # longer games are called a draw
ADJUDICATE_CP = 1000     # a side that reports +10 pawns three moves in a row has won
ADJUDICATE_MOVES = 3


def make_opening(seed, plies=6):
    """A few random opening moves, the same for both colours of a pair."""
    rng = random.Random(seed)
    while True:
        board = chess.Board()
        for _ in range(plies):
            moves = list(board.legal_moves)
            if not moves:
                break
            board.push(rng.choice(moves))
        if not board.is_game_over():
            return board


def open_engine(command, options):
    engine = chess.engine.SimpleEngine.popen_uci(command, timeout=60)
    if options:
        engine.configure(options)
    return engine


def play_game(job):
    """Returns (score of the NEW engine: 1, 0.5 or 0, list of problems)."""
    index, new_cmd, opp_cmd, opp_options, movetime, new_is_white = job
    board = make_opening(index // 2)
    problems = []
    engines = {}
    try:
        engines["new"] = open_engine(new_cmd, {})
        engines["opp"] = open_engine(opp_cmd, opp_options)
        limit = chess.engine.Limit(time=movetime / 1000.0)
        strong = {"new": 0, "opp": 0}
        winner = None  # "new", "opp" or None

        while not board.is_game_over(claim_draw=True) and board.ply() < MAX_PLIES:
            white_to_move = board.turn == chess.WHITE
            side = "new" if white_to_move == new_is_white else "opp"
            other = "opp" if side == "new" else "new"
            try:
                result = engines[side].play(board, limit, info=chess.engine.INFO_SCORE)
            except (chess.engine.EngineError, chess.engine.EngineTerminatedError, TimeoutError) as error:
                problems.append(f"game {index}: {side} engine crashed or hung ({error!r})")
                winner = other
                break
            if result.move is None or result.move not in board.legal_moves:
                problems.append(f"game {index}: {side} engine played an illegal move {result.move}")
                winner = other
                break
            score = result.info.get("score")
            if score is not None and score.pov(board.turn).score(mate_score=100000) >= ADJUDICATE_CP:
                strong[side] += 1
            else:
                strong[side] = 0
            board.push(result.move)
            if strong[side] >= ADJUDICATE_MOVES:
                winner = side
                break

        if winner is None:
            if board.is_checkmate():
                # the side to move has been mated
                mated_is_new = (board.turn == chess.WHITE) == new_is_white
                winner = "opp" if mated_is_new else "new"
            else:
                winner = "draw"
    except Exception as error:  # could not even start the engines
        problems.append(f"game {index}: could not run ({error!r})")
        winner = "draw"
    finally:
        for engine in engines.values():
            try:
                engine.quit()
            except Exception:
                pass

    score = 1.0 if winner == "new" else (0.0 if winner == "opp" else 0.5)
    return score, problems


def elo_from_score(score):
    score = min(max(score, 1e-6), 1 - 1e-6)
    return -400.0 * math.log10(1.0 / score - 1.0)


def summarize(scores):
    n = len(scores)
    wins = sum(1 for s in scores if s == 1.0)
    losses = sum(1 for s in scores if s == 0.0)
    draws = n - wins - losses
    mean = sum(scores) / n
    variance = sum((s - mean) ** 2 for s in scores) / n
    sigma = math.sqrt(variance / n)
    low = elo_from_score(mean - 1.96 * sigma)
    high = elo_from_score(mean + 1.96 * sigma)
    middle = elo_from_score(mean)
    if wins + losses > 0:
        los = 0.5 * (1.0 + math.erf((wins - losses) / math.sqrt(2.0 * (wins + losses))))
    else:
        los = 0.5
    return n, wins, draws, losses, mean, middle, low, high, los


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--new", default="./engine_new", help="the version we want to test")
    parser.add_argument("--old", help="an older version to play against")
    parser.add_argument("--stockfish", action="store_true", help="play against limited Stockfish")
    parser.add_argument("--sf-elo", type=int, default=2000)
    parser.add_argument("--games", type=int, default=100)
    parser.add_argument("--movetime", type=int, default=100, help="milliseconds per move")
    parser.add_argument("--workers", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--summary", help="write a short report to this file")
    args = parser.parse_args()

    if args.stockfish:
        opp_cmd = shutil.which("stockfish") or "/usr/games/stockfish"
        opp_options = {"UCI_LimitStrength": True, "UCI_Elo": args.sf_elo, "Threads": 1, "Hash": 16}
        opp_name = f"Stockfish limited to {args.sf_elo}"
    elif args.old:
        opp_cmd, opp_options, opp_name = args.old, {}, "older version"
    else:
        sys.exit("Give either --old PATH or --stockfish")

    games = args.games + (args.games % 2)  # pairs of games
    jobs = [(i, args.new, opp_cmd, opp_options, args.movetime, i % 2 == 0) for i in range(games)]

    print(f"Playing {games} games: new version vs {opp_name}, {args.movetime} ms per move, "
          f"{args.workers} games at a time", flush=True)
    started = time.time()
    scores, problems = [], []
    with Pool(args.workers) as pool:
        for done, (score, probs) in enumerate(pool.imap_unordered(play_game, jobs), 1):
            scores.append(score)
            problems.extend(probs)
            if done % 10 == 0 or done == games:
                print(f"  {done}/{games} games done, score so far {sum(scores)}/{done}", flush=True)

    n, wins, draws, losses, mean, elo, low, high, los = summarize(scores)
    lopsided = wins == n or losses == n
    lines = [
        f"Result: new version vs {opp_name}",
        f"Games: {n}   Wins: {wins}   Draws: {draws}   Losses: {losses}",
        f"Score: {mean * 100:.1f} percent",
    ]
    if lopsided:
        lines.append("Elo difference: cannot be measured, every game had the same result. "
                     "Use a stronger or weaker opponent.")
    else:
        lines.append(f"Elo difference: {elo:+.0f}   (95 percent range: {low:+.0f} to {high:+.0f})")
    lines.append(f"Chance that the new version really is stronger: {los * 100:.0f} percent")
    if n < 50:
        lines.append("Warning: fewer than 50 games, the result is very uncertain.")
    if args.stockfish and not lopsided:
        lines.append(f"Rough rating of the new version: {args.sf_elo + elo:.0f} "
                     f"(only a rough guide: limited Stockfish is not exactly calibrated at short moves)")
    lines.append(f"Time: {time.time() - started:.0f} s")
    if problems:
        lines.append("PROBLEMS (crashes or illegal moves):")
        lines.extend("  " + p for p in problems)
    report = "\n".join(lines)
    print("\n" + report)
    if args.summary:
        with open(args.summary, "w") as f:
            f.write("```\n" + report + "\n```\n")
    sys.exit(1 if problems else 0)


if __name__ == "__main__":
    main()

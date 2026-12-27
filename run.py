#!/usr/bin/env python3
"""run.py - Steps 4 and 5: AUTOMATE and DEBUG

Runs every test on every core, saves a log, and replays any failure
with the same seed to see whether it happens again.

  python3 run.py                  run everything once
  python3 run.py --rounds 5       five rounds, new random inputs each time
  python3 run.py --seed 1234      repeat an earlier run exactly
  python3 run.py --demo-fault     add a fake error and show that it is caught
"""
import argparse
import csv
import os
import platform
import random
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path

HERE = Path(__file__).resolve().parent
TESTS = ["int", "fp", "asm", "avx2", "mem"]
STATUS = {0: "PASS", 1: "FAIL", 2: "SKIP"}


def run_test(test, seed, core, inject=None):
    """Run one test. Returns (status, output, seconds, command)."""
    cmd = ["./tests", test, "--seed", str(seed), "--core", str(core)]
    if inject is not None:
        cmd += ["--inject", str(inject)]
    start = time.perf_counter()
    try:
        p = subprocess.run(cmd, cwd=HERE, capture_output=True, text=True, timeout=300)
        # A crash gives another exit code. That is a problem too, so call it ERROR.
        status = STATUS.get(p.returncode, "ERROR")
        output = (p.stdout + p.stderr).strip() or f"exit code {p.returncode}"
    except subprocess.TimeoutExpired:
        status, output = "ERROR", "timed out (possible hang)"
    return status, output, time.perf_counter() - start, " ".join(cmd)


def main():
    ap = argparse.ArgumentParser(description="Mini CPU validation suite")
    ap.add_argument("--rounds", type=int, default=1)
    ap.add_argument("--seed", type=int, help="master seed, to repeat an earlier run")
    ap.add_argument("--demo-fault", action="store_true", help="inject one fake error")
    args = ap.parse_args()

    if args.rounds < 1:
        ap.error("--rounds must be at least 1")
    if not (HERE / "tests").exists() or not (HERE / "cpuinfo").exists():
        sys.exit("Programs not built yet. Run: make")

    master = args.seed if args.seed is not None else random.SystemRandom().randrange(2**32)
    rng = random.Random(master)  # every test seed comes from this one number
    cores = sorted(os.sched_getaffinity(0))
    fault = (rng.choice(cores), rng.choice(["int", "fp", "asm"])) if args.demo_fault else None

    info = subprocess.run(["./cpuinfo"], cwd=HERE, capture_output=True, text=True).stdout
    print(info)
    if "microsoft" in platform.release().lower():
        print("Note: running in WSL, so core numbers below are VIRTUAL cores.\n")
    print(f"Master seed: {master}   Cores: {cores}   Rounds: {args.rounds}\n")

    rows, counts = [], {"PASS": 0, "FAIL": 0, "SKIP": 0, "ERROR": 0}
    for rnd in range(1, args.rounds + 1):
        for core in cores:
            for test in TESTS:
                seed = rng.randrange(2**32)
                inject = 1000 if fault == (core, test) and rnd == 1 else None
                status, output, secs, cmd = run_test(test, seed, core, inject)
                counts[status] += 1
                replay = ""
                print(f"round {rnd}  core {core}  {test:<5} {status:<5} {secs:6.2f}s")

                if status in ("FAIL", "ERROR"):
                    again, output2, _, _ = run_test(test, seed, core, inject)
                    replay = "same failure" if (again, output2) == (status, output) else "different result"
                    print(f"    {output.splitlines()[0]}")
                    print(f"    replayed with same seed: {replay}")
                    print(f"    to repeat: {cmd}")

                rows.append([rnd, core, test, seed, status, f"{secs:.2f}",
                             "yes" if inject is not None else "no", replay, output, cmd])

    out_dir = HERE / "results"
    out_dir.mkdir(exist_ok=True)
    name = datetime.now().strftime("%Y-%m-%d_%H-%M-%S") + ("_fault-demo" if fault else "")
    with open(out_dir / f"{name}.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["round", "core", "test", "seed", "status", "seconds",
                    "fault_injected", "replay", "output", "command"])
        w.writerows(rows)
    summary = "  ".join(f"{k}: {v}" for k, v in counts.items())
    (out_dir / f"{name}.txt").write_text(
        f"{info}\nOS: {platform.platform()}\nMaster seed: {master}\n{summary}\n")

    print(f"\n{summary}\nLog: results/{name}.csv")
    if fault:
        caught = counts["FAIL"] == 1 and counts["ERROR"] == 0
        print(f"Fake error was put in test '{fault[1]}' on core {fault[0]}:",
              "CAUGHT" if caught else "unexpected result, check the log")
        return 0 if caught else 1
    return 1 if counts["FAIL"] or counts["ERROR"] else 0


if __name__ == "__main__":
    sys.exit(main())

"""Replay Awaken candidate selection from row evidence, excluding all transfer labels."""
import csv
import math
import sys
from pathlib import Path
from statistics import mean, median


def audit(path):
    trials = {}
    schedules = {}
    for row in csv.DictReader(path.open(encoding="ascii")):
        i, task, seed, shape, correct = (int(row[k]) for k in ("id", "task", "seed", "shape", "correct"))
        peak, floor, loss, ms = (float(row[k]) for k in ("peak", "floor", "loss", "ms"))
        key = row["phase"], i, task, seed
        assert key not in trials and row["failed"] == "0"
        assert [int(row[k]) for k in ("steps", "parameters", "total")] == [240, 398, 400]
        assert 0 <= correct <= 400 and 0 <= loss < math.inf and 0 <= ms < math.inf
        assert schedules.setdefault(i, (shape, peak, floor)) == (shape, peak, floor)
        trials[key] = (loss, correct, ms)

    def select(ids, seeds=(37, 71)):
        scores = {}
        for i in ids:
            scores[i] = sum(trials.pop(("selection", i, t, seed))[0] for t in (0, 1) for seed in seeds)
        return min(ids, key=scores.get)

    fixed = select(range(4))
    child = select(range(4, 10))
    mutant = select((10, 11))
    winner = select((child, mutant), (113, 137))
    assert set(schedules) == set(range(12))
    for i, rate in enumerate((.003, .006, .012, .024)):
        assert schedules[i] == (0, rate, rate)
    peak = schedules[fixed][1]
    for i in range(6):
        assert schedules[4+i] == (1+i%3, peak*(1 if i<3 else 1.5), peak*.08)
    shape, high, low = schedules[child]
    assert schedules[10] == (shape, high, low*.5)
    assert schedules[11] == (shape, high, low*2)
    print("lineage", fixed, child, mutant, winner)
    for i in dict.fromkeys((fixed, 4, winner)):
        rows = [trials.pop(("transfer", i, t, seed)) for t in (2, 3) for seed in (211, 223, 227, 229)]
        losses, correct, times = zip(*rows)
        print(i, "loss", mean(losses), "correct", sum(correct), "/3200 median ms", median(times))
    assert not trials


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("requires enabled assertions")
    audit(Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).with_name("awaken_schedule.csv"))

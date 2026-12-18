"""Summarize one or more sanopendreas_drive.csv files from DS ASMTEST runs."""
import argparse
import csv
import math
import struct
from collections import Counter
from statistics import mean, median


def load(path):
    with open(path, newline="", encoding="ascii") as stream:
        rows = [{k: int(v) for k, v in row.items()} for row in csv.DictReader(stream)]
    if [r["frame"] for r in rows] != list(range(630, 690)):
        raise ValueError(f"{path}: expected 60 consecutive frames from 630 to 689")
    for r in rows:
        if r["inCar"] != 1 or r["frameUs"] <= 0 or r["blanks"] <= 0:
            raise ValueError(f"{path}: invalid driving sample at frame {r['frame']}")
        r["ioUs"] = r["readUs"] + r["seekUs"]
        r["otherRenderUs"] = r["renderUs"] - r["worldUs"] - r["poseUs"]
        r["otherSimUs"] = r["simUs"] - r["playerUs"] - r["updateUs"] - r["audioUs"] - r["colUs"] - r["pedUs"]
    return rows


def model_name(world, index):
    if not world:
        return str(index)
    with open(world, "rb") as data:
        header = data.read(40)
        if header[:6] not in (b"DWLD\x06\x00", b"DWLD\x07\x00") or index >= struct.unpack_from("<H", header, 16)[0]:
            raise ValueError(f"{world}: expected DWLD v6 or v7 containing model {index}")
        data.seek(struct.unpack_from("<I", header, 24)[0] + index * 36)
        name = data.read(24).split(b"\0")[0].decode("ascii")
        return f"{index} {name}"


def report(path, world):
    rows = load(path)
    late = [r for r in rows if r["blanks"] > 2]
    normal = [r for r in rows if r["blanks"] <= 2]
    times = sorted(r["frameUs"] for r in rows)
    extra = sum(r["blanks"] - 2 for r in late)
    print(f"{path}  {1e6 / mean(times):.2f} FPS  late {len(late)}/{len(rows)}  extra refreshes {extra}")
    print(f"Frame ms  median {median(times)/1000:.3f}  p95 {times[math.ceil(.95*len(times))-1]/1000:.3f}"
          f"  worst {max(times)/1000:.3f}")
    print("Mean per frame (nested timings overlap)")
    print(f"{'metric':16} {'all':>10} {'on time':>10} {'late':>10} {'delta':>10}")
    metrics = (
        "cpuUs waitUs renderUs worldUs scanUs poses poseUs otherRenderUs simUs colUs pedUs "
        "playerUs physicsUs steps trafficUs updateUs sectorsUs compileUs audioUs otherSimUs "
        "hudUs statsUs missionUs radarUs uploadUs uploadBytes reads bytes readUs seeks seekUs "
        "ioUs traffic models polys"
    )
    if "pedModelUs" in rows[0]:
        metrics += " pedModelUs pedPopUs pedSpawnUs pedTaskUs pedPhysUs pedLive"
    for key in metrics.split():
        def avg(group):
            return mean(r[key] for r in group) if group else float("nan")
        a, b = avg(normal), avg(late)
        print(f"{key:16} {avg(rows):10.2f} {a:10.2f} {b:10.2f} {b-a:+10.2f}")
    if "compileCount" in rows[0]:
        counters = ["compileCount", "failures", "evictions", "reloads"]
        if "slices" in rows[0]:
            counters.append("slices")
        print("Totals", *(f"{k}={sum(r[k] for r in rows)}"
                          for k in counters))
        costs = Counter()
        for r in rows:
            if r["slowestUs"]:
                costs[r["slowestModel"]] += r["slowestUs"]
        unit = "compile slice" if "slices" in rows[0] else "compile"
        print(f"Costliest {unit} per frame grouped by DWLD model")
        for model, us in costs.most_common(8):
            group = [r for r in rows if r["slowestModel"] == model]
            missed = sum(r["blanks"] > 2 for r in group)
            print(f"{model_name(world, model)}  {len(group)} frames  {missed} late  {us/1000:.3f} ms")
    print("Slowest intervals, ordered by CPU time within each refresh count")
    keys = "frame blanks frameUs cpuUs waitUs worldUs updateUs compileUs ioUs physicsUs poseUs hudUs uploadUs".split()
    print(" ".join(keys))
    for r in sorted(rows, key=lambda r: (r["blanks"], r["cpuUs"]), reverse=True)[:5]:
        print(" ".join(str(r[k]) for k in keys))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", nargs="+")
    parser.add_argument("--world", help="matching world.dwld for model names")
    args = parser.parse_args()
    for file in args.csv:
        report(file, args.world)

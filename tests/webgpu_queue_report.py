#!/usr/bin/env python3
"""Summarize WebGPU queue probe CSVs without hiding GPU work in submit or map time."""
from __future__ import annotations

import argparse
import csv
import json
import math
import statistics
from collections import defaultdict
from pathlib import Path


def load(path: Path):
    comments, lines = [], []
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        if line.startswith("#"):
            comments.append(line[1:].strip())
        elif line.strip():
            lines.append(line)
    if not any(line.startswith("PASS exact RGBA8") for line in comments):
        raise ValueError(f"{path}: missing successful pixel/frame oracle")
    reader = csv.DictReader(lines)
    has_canary = "canary" in (reader.fieldnames or ())
    rows = list(reader)
    groups = defaultdict(list)
    for r in rows:
        count, mode = int(r["instances"]), r["mode"]
        sample = int(r["sample"])
        values = {key: float(r[key]) for key in
                  ("submit_ms", "queue_ms", "register_ms", "native_wait_ms", "gpu_pass_ms")}
        if any(not math.isfinite(value) for value in values.values()):
            raise ValueError(f"{path}: non-finite sample {r}")
        if values["submit_ms"] < 0 or values["queue_ms"] < 0:
            raise ValueError(f"{path}: invalid CPU timing {r}")
        groups[count, mode].append(
            dict(sample=sample, **values,
                 submit_to_complete_ms=values["submit_ms"] + values["queue_ms"],
                 pixel_hash=r["pixel_hash_fnv1a"], polls=int(r["polls"]),
                 canary=int(r["canary"]) if has_canary else None))
    if not groups:
        raise ValueError(f"{path}: no measurements")
    hashes = {}
    canary_hashes = {}
    for (count, mode), rs in groups.items():
        if len({r["sample"] for r in rs}) != len(rs):
            raise ValueError(f"{path}: duplicate sample for {count} {mode}")
        if has_canary:
            previous = None
            for r in sorted(rs, key=lambda v: v["sample"]):
                canary = r["canary"]
                if count > 0 or count == -2:
                    if not 1 <= canary <= 251 or canary == previous:
                        raise ValueError(f"{path}: unchanged/invalid GPU canary for {count} {mode}")
                    previous = canary
                elif canary != 0:
                    raise ValueError(f"{path}: no-raster sample has an unexpected canary")
                base = count, canary
                h = r["pixel_hash"]
                if base in canary_hashes and canary_hashes[base] != h:
                    raise ValueError(f"{path}: identical workload/canary rendered different pixels")
                canary_hashes[base] = h
                hashes[f"{count}/{mode}/{r['sample']}"] = {"canary": canary, "pixel_hash": h}
        else:
            # Frozen early diagnostic CSVs predate the per-render canary.
            hs = {r["pixel_hash"] for r in rs}
            if len(hs) != 1:
                raise ValueError(f"{path}: rendered pixels changed within identical {count} {mode}")
            if count in hashes and hashes[count] != next(iter(hs)):
                raise ValueError(f"{path}: rendered pixels changed between completion modes at {count}")
            hashes[count] = next(iter(hs))
    return {"comments": comments, "hashes": hashes, "groups": groups, "has_canary": has_canary}


def percentile(values, frac):
    a = sorted(values)
    x = (len(a) - 1) * frac
    lo = int(x)
    hi = min(lo + 1, len(a) - 1)
    return a[lo] * (hi - x) + a[hi] * (x - lo) if hi > lo else a[lo]


def metrics(rs):
    result = {"samples": len(rs)}
    fields = ("submit_ms", "queue_ms", "submit_to_complete_ms",
              "register_ms", "native_wait_ms", "gpu_pass_ms", "polls")
    for key in fields:
        values = [r[key] for r in rs if r[key] >= 0]
        if values:
            result[key] = {"median": statistics.median(values),
                           "p95": percentile(values, .95), "max": max(values)}
    return result


def summary(data):
    return {f"{count}/{mode}": metrics(rs)
            for (count, mode), rs in sorted(data["groups"].items())}


def load_present(path: Path):
    comments, lines = [], []
    for line in path.read_text(encoding="utf-8-sig").splitlines():
        if line.startswith("#"):
            comments.append(line[1:].strip())
        elif line.strip():
            lines.append(line)
    if not any(c.startswith("PASS real hidden surface") for c in comments):
        raise ValueError(f"{path}: hidden-surface test did not pass (or true SKIP)")
    groups = defaultdict(list)
    for row in csv.DictReader(lines):
        key = int(row["present_mode"]), int(row["frames_in_flight"])
        fields = ("reuse_wait_ms", "acquire_ms", "submit_ms", "present_call_ms")
        values = {f: float(row[f]) for f in fields}
        if any(value < 0 or not math.isfinite(value) for value in values.values()):
            raise ValueError(f"{path}: invalid present timing: {row}")
        groups[key].append(dict(sample=int(row["sample"]), canary=int(row["canary"]),
                                **values, measured_calls_sum_ms=sum(values.values())))
    if not groups:
        raise ValueError(f"{path}: no native present modes actually executed")
    meta = [r for r in comments if r.startswith(("adapter=", "timestamp_queries=", "hidden Win32 surface", "unsupported native mode="))]
    canaries = {}
    output = {}
    for (mode, frames), rows in sorted(groups.items()):
        key = f"{mode}/{frames}"
        rs = sorted(rows, key=lambda r: r["sample"])
        if len({r["sample"] for r in rs}) != len(rs) or any(not 1 <= r["canary"] <= 251 for r in rs):
            raise ValueError(f"{path}: duplicate sample or invalid canary: {key}")
        if len({r["canary"] for r in rs}) != len(rs):
            raise ValueError(f"{path}: stale repeated present canary: {key}")
        canaries[key] = [(r["sample"], r["canary"]) for r in rs]
        output[key] = {"samples": len(rs)}
        for f in ("reuse_wait_ms", "acquire_ms", "submit_ms", "present_call_ms", "measured_calls_sum_ms"):
            vals = [r[f] for r in rs]
            output[key][f] = {"median": statistics.median(vals), "p95": percentile(vals, .95), "max": max(vals)}
    return {"metadata": meta, "comments": comments, "canaries": canaries, "groups": output}


def report_present(before: Path, after: Path | None):
    first = load_present(before)
    output = {"before": str(before), "before_meta": first["comments"], "before_groups": first["groups"]}
    if after:
        second = load_present(after)
        if first["metadata"] != second["metadata"] or first["canaries"] != second["canaries"]:
            raise ValueError("Present A/B adapter, surface/readback, mode, slots, or canaries differ")
        output.update(after=str(after), after_meta=second["comments"], after_groups=second["groups"])
    return output


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("before", type=Path)
    ap.add_argument("after", type=Path, nargs="?")
    ap.add_argument("--json", type=Path)
    ap.add_argument("--present", action="store_true", help="summarize native hidden-surface CSVs")
    args = ap.parse_args()
    if args.present:
        encoded = json.dumps(report_present(args.before, args.after), indent=2)
        if args.json:
            args.json.write_text(encoded + "\n", encoding="utf-8")
        print(encoded)
        return
    first = load(args.before)
    report = {"before": str(args.before), "before_meta": first["comments"],
              "before_groups": summary(first), "pixel_hashes": first["hashes"]}
    if args.after:
        second = load(args.after)
        # A/B comparisons require the same actual device/backend and workload.
        for prefix in ("adapter=", "timestamp_queries="):
            lhs = [r for r in first["comments"] if r.startswith(prefix)]
            rhs = [r for r in second["comments"] if r.startswith(prefix)]
            if lhs != rhs:
                raise ValueError(f"A/B metadata differs for {prefix}: {lhs} vs {rhs}")
        if first["has_canary"] != second["has_canary"] or first["hashes"] != second["hashes"]:
            raise ValueError("A/B pixel hashes, canaries or tested workloads differ")
        if set(first["groups"]) != set(second["groups"]):
            raise ValueError("A/B completion modes differ")
        report.update(after=str(args.after), after_meta=second["comments"],
                      after_groups=summary(second), comparison={})
        for (count, mode) in sorted(first["groups"]):
            key = f"{count}/{mode}"
            a = report["before_groups"][key]
            b = report["after_groups"][key]
            if a["samples"] != b["samples"]:
                raise ValueError(f"sample counts differ: {key}")
            before = a["submit_to_complete_ms"]["median"]
            after = b["submit_to_complete_ms"]["median"]
            report["comparison"][key] = {
                "median_before_ms": before, "median_after_ms": after,
                "speedup": before / after if after > 0 else None,
                "p95_before_ms": a["submit_to_complete_ms"]["p95"],
                "p95_after_ms": b["submit_to_complete_ms"]["p95"],
                "gpu_before_ms": a.get("gpu_pass_ms", {}).get("median"),
                "gpu_after_ms": b.get("gpu_pass_ms", {}).get("median"),
            }
    encoded = json.dumps(report, indent=2)
    if args.json:
        args.json.write_text(encoded + "\n", encoding="utf-8")
    print(encoded)


if __name__ == "__main__":
    main()

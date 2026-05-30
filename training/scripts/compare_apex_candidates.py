#!/usr/bin/env python3
"""Compare APEX fine-tune candidates against a baseline run."""

from __future__ import annotations

import argparse
import csv
import glob
import json
import math
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Iterable


MAP50_KEYS = ("metrics/map50(b)", "map50", "metrics/map50")
MAP5095_KEYS = (
    "metrics/map50-95(b)",
    "metrics/map50_95(b)",
    "map50-95",
    "map50_95",
    "metrics/map50-95",
    "metrics/map50_95",
)
EPSILON = 1e-12
REPORT_DESCRIPTOR_TOKENS = {
    "comparison",
    "eval",
    "metrics",
    "operational",
    "report",
    "val",
    "validation",
}


class BlockedError(RuntimeError):
    pass


@dataclass(frozen=True)
class TrainingMetrics:
    best_epoch: int
    map50: float
    map5095: float


@dataclass(frozen=True)
class Candidate:
    name: str
    run_path: Path
    training: TrainingMetrics
    operational: dict[str, Any] | None
    recommendation: str


def normalized_key(value: str) -> str:
    return value.strip().lower()


def parse_float(value: Any, field_name: str) -> float:
    try:
        result = float(value)
    except (TypeError, ValueError) as exc:
        raise BlockedError(f"BLOCKED: field {field_name!r} is not numeric: {value!r}") from exc
    if not math.isfinite(result):
        raise BlockedError(f"BLOCKED: field {field_name!r} is not finite")
    return result


def parse_epoch(value: Any) -> int:
    try:
        return int(float(value))
    except (TypeError, ValueError) as exc:
        raise BlockedError(f"BLOCKED: epoch is not numeric: {value!r}") from exc


def find_value(row: dict[str, str], header_map: dict[str, str], aliases: Iterable[str], label: str) -> str:
    for alias in aliases:
        actual = header_map.get(alias)
        if actual is not None:
            return row[actual]
    raise BlockedError(f"BLOCKED: results.csv lacks expected metric {label!r}. Headers found: {list(row.keys())}")


def read_training_metrics(run_path: Path) -> TrainingMetrics:
    csv_path = run_path / "results.csv"
    if not csv_path.exists():
        raise BlockedError(f"BLOCKED: missing results.csv for {run_path}")

    with csv_path.open(newline="", encoding="utf-8-sig") as f:
        reader = csv.DictReader(f)
        headers = reader.fieldnames or []
        header_map = {normalized_key(header): header for header in headers}
        if not any(key in header_map for key in MAP50_KEYS) or not any(key in header_map for key in MAP5095_KEYS):
            raise BlockedError(f"BLOCKED: results.csv lacks expected metrics. Headers found: {headers}")

        best: TrainingMetrics | None = None
        for index, row in enumerate(reader, start=1):
            if not any((value or "").strip() for value in row.values()):
                continue
            map50 = parse_float(find_value(row, header_map, MAP50_KEYS, "mAP50"), "mAP50")
            map5095 = parse_float(find_value(row, header_map, MAP5095_KEYS, "mAP50-95"), "mAP50-95")
            epoch_value = row.get(header_map.get("epoch", ""), index)
            metrics = TrainingMetrics(best_epoch=parse_epoch(epoch_value), map50=map50, map5095=map5095)
            if best is None or (metrics.map5095, metrics.map50, metrics.best_epoch) > (
                best.map5095,
                best.map50,
                best.best_epoch,
            ):
                best = metrics

    if best is None:
        raise BlockedError(f"BLOCKED: {csv_path} has no metric rows")
    return best


def expand_report_paths(report_args: list[str]) -> list[Path]:
    paths: list[Path] = []
    for arg in report_args:
        matches = glob.glob(arg)
        paths.extend(Path(match) for match in matches)
        if not matches and not any(char in arg for char in "*?[]"):
            paths.append(Path(arg))
    return paths


def read_report(path: Path) -> list[dict[str, Any]]:
    if not path.exists():
        raise BlockedError(f"BLOCKED: missing operational report {path}")
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as exc:
        raise BlockedError(f"BLOCKED: malformed operational report {path}: {exc}") from exc
    if not isinstance(data, list) or not all(isinstance(row, dict) for row in data):
        raise BlockedError(f"BLOCKED: operational report {path} must be a list of rows")
    return data


def best_operational_row(rows: list[dict[str, Any]], source: str) -> dict[str, Any]:
    if not rows:
        raise BlockedError(f"BLOCKED: operational report {source} has no rows")

    def sort_key(row: dict[str, Any]) -> tuple[float, float, float, float]:
        return (
            parse_float(row.get("di_recall"), "di_recall"),
            -parse_float(row.get("wo_as_di_rate"), "wo_as_di_rate"),
            -parse_float(row.get("FP_di_per_1000_frames"), "FP_di_per_1000_frames"),
            parse_float(row.get("di_precision"), "di_precision"),
        )

    return max(rows, key=sort_key)


def row_matches_run(row: dict[str, Any], run_path: Path) -> bool:
    run_name = run_path.name.lower()
    model = str(row.get("model", "")).replace("\\", "/").lower()
    parts = [part for part in model.split("/") if part]
    return run_name in parts


def report_stem_matches_run(report_path: Path, run_path: Path) -> bool:
    run_name = run_path.name.lower()
    stem = report_path.stem.lower()
    if stem == run_name:
        return True

    stem_parts = [part for part in stem.split("_") if part]
    run_parts = [part for part in run_name.split("_") if part]
    if len(stem_parts) <= len(run_parts):
        return False

    starts_with_run = stem_parts[: len(run_parts)] == run_parts
    ends_with_run = stem_parts[-len(run_parts) :] == run_parts
    if starts_with_run:
        return stem_parts[len(run_parts)] in REPORT_DESCRIPTOR_TOKENS
    if ends_with_run:
        return stem_parts[-len(run_parts) - 1] in REPORT_DESCRIPTOR_TOKENS
    return False


def matching_operational_rows(report_path: Path, rows: list[dict[str, Any]], run_path: Path) -> list[dict[str, Any]]:
    run_name = run_path.name.lower()
    row_matches = [row for row in rows if row_matches_run(row, run_path)]
    if row_matches:
        return row_matches
    if report_stem_matches_run(report_path, run_path):
        return rows
    return []


def load_operational_reports(report_args: list[str], run_paths: list[Path]) -> dict[str, dict[str, Any]]:
    loaded: list[tuple[Path, list[dict[str, Any]]]] = []
    for path in expand_report_paths(report_args):
        rows = read_report(path)
        if not rows:
            raise BlockedError(f"BLOCKED: operational report {path} has no rows")
        loaded.append((path, rows))

    by_run: dict[str, dict[str, Any]] = {}
    for run_path in run_paths:
        matching_rows: list[dict[str, Any]] = []
        matching_sources: list[str] = []
        for path, rows in loaded:
            rows_for_run = matching_operational_rows(path, rows, run_path)
            if rows_for_run:
                matching_rows.extend(rows_for_run)
                matching_sources.append(str(path))
        if matching_rows:
            by_run[run_path.name] = best_operational_row(matching_rows, ", ".join(sorted(matching_sources)))
    return by_run


def unique_candidate_paths(baseline_path: Path, candidate_paths: list[Path]) -> list[Path]:
    unique_paths = [baseline_path]
    seen = {baseline_path.resolve()}
    for candidate_path in candidate_paths:
        resolved = candidate_path.resolve()
        if resolved in seen:
            continue
        unique_paths.append(candidate_path)
        seen.add(resolved)
    return unique_paths


def metric(row: dict[str, Any] | None, name: str) -> float | None:
    if row is None or name not in row or row[name] is None:
        return None
    return parse_float(row[name], name)


def improved(value: float | None, baseline: float | None) -> bool:
    return value is not None and baseline is not None and value > baseline + EPSILON


def rose(value: float | None, baseline: float | None) -> bool:
    return value is not None and baseline is not None and value > baseline + EPSILON


def equal_or_better(value: float, baseline: float) -> bool:
    return value + EPSILON >= baseline


def recommendation(
    run_path: Path,
    baseline_path: Path,
    training: TrainingMetrics,
    baseline_training: TrainingMetrics,
    operational: dict[str, Any] | None,
    baseline_operational: dict[str, Any],
) -> str:
    if run_path.resolve() == baseline_path.resolve():
        return "baseline_reference"
    if operational is None:
        return "reject_missing_operational_report"

    wo_rate = metric(operational, "wo_as_di_rate")
    baseline_wo_rate = metric(baseline_operational, "wo_as_di_rate")
    fp_rate = metric(operational, "FP_di_per_1000_frames")
    baseline_fp_rate = metric(baseline_operational, "FP_di_per_1000_frames")
    duplicate_box_rate = metric(operational, "duplicate_box_rate")
    baseline_duplicate_box_rate = metric(baseline_operational, "duplicate_box_rate")
    di_recall = metric(operational, "di_recall")
    baseline_di_recall = metric(baseline_operational, "di_recall")
    small_recall = metric(operational, "small_di_recall")
    baseline_small_recall = metric(baseline_operational, "small_di_recall")

    hard_slice_improved = improved(di_recall, baseline_di_recall) or improved(small_recall, baseline_small_recall)
    if training.map5095 + EPSILON < baseline_training.map5095 and not hard_slice_improved:
        return "reject_lower_map_no_slice_gain"
    if rose(wo_rate, baseline_wo_rate):
        return "reject_wo_as_di_rate_rises"
    if rose(fp_rate, baseline_fp_rate):
        return "reject_fp_rate_rises"
    if rose(duplicate_box_rate, baseline_duplicate_box_rate):
        return "reject_duplicate_box_rate_rises"

    stable_error_rates = (
        not rose(wo_rate, baseline_wo_rate)
        and not rose(fp_rate, baseline_fp_rate)
        and not rose(duplicate_box_rate, baseline_duplicate_box_rate)
    )
    if stable_error_rates and hard_slice_improved and equal_or_better(training.map5095, baseline_training.map5095):
        return "prefer"
    return "review"


def format_cell(value: Any) -> str:
    if value is None:
        return "NA"
    if isinstance(value, float):
        return f"{value:.6g}"
    return str(value)


def make_markdown(candidates: list[Candidate]) -> str:
    columns = [
        "candidate",
        "best_epoch",
        "mAP50",
        "mAP50-95",
        "di_recall",
        "small_di_recall",
        "wo_as_di_rate",
        "FP_di_per_1000_frames",
        "duplicate_box_rate",
        "conf_di",
        "conf_wo",
        "iou_nms",
        "recommendation",
    ]
    lines = [
        "# APEX Candidate Comparison",
        "",
        "Note: recommendation is based on APEX val only.",
        "",
        "| " + " | ".join(columns) + " |",
        "| " + " | ".join("---" for _ in columns) + " |",
    ]
    for candidate in candidates:
        op = candidate.operational
        row = [
            candidate.name,
            candidate.training.best_epoch,
            candidate.training.map50,
            candidate.training.map5095,
            metric(op, "di_recall"),
            metric(op, "small_di_recall"),
            metric(op, "wo_as_di_rate"),
            metric(op, "FP_di_per_1000_frames"),
            metric(op, "duplicate_box_rate"),
            metric(op, "conf_di"),
            metric(op, "conf_wo"),
            metric(op, "iou_nms"),
            candidate.recommendation,
        ]
        lines.append("| " + " | ".join(format_cell(value) for value in row) + " |")
    lines.append("")
    return "\n".join(lines)


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline-run")
    parser.add_argument("--candidate-runs", nargs="+")
    parser.add_argument("--reports", nargs="+")
    parser.add_argument("--out")
    parser.add_argument("--self-check", action="store_true", help="Run lightweight matching/recommendation checks and exit.")
    args = parser.parse_args(argv)
    if not args.self_check:
        missing = [
            flag
            for flag, value in (
                ("--baseline-run", args.baseline_run),
                ("--candidate-runs", args.candidate_runs),
                ("--reports", args.reports),
                ("--out", args.out),
            )
            if not value
        ]
        if missing:
            parser.error("the following arguments are required: " + ", ".join(missing))
    return args


def run_self_check() -> None:
    baseline_path = Path("apex_baseline_640")
    polish_path = Path("apex_baseline_640_low_lr_polish")
    baseline_row = {"model": "runs/apex_baseline_640/weights/best.pt"}
    polish_row = {"model": "runs/apex_baseline_640_low_lr_polish/weights/best.pt"}

    if not row_matches_run(baseline_row, baseline_path):
        raise BlockedError("BLOCKED: self-check failed: exact run component did not match")
    if row_matches_run(polish_row, baseline_path):
        raise BlockedError("BLOCKED: self-check failed: baseline matched longer run component")
    if not row_matches_run(polish_row, polish_path):
        raise BlockedError("BLOCKED: self-check failed: longer run component did not match itself")
    if report_stem_matches_run(Path("apex_baseline_640_low_lr_polish_operational_val.json"), baseline_path):
        raise BlockedError("BLOCKED: self-check failed: baseline matched longer report stem")
    if not report_stem_matches_run(Path("apex_baseline_640_operational_val.json"), baseline_path):
        raise BlockedError("BLOCKED: self-check failed: baseline report stem did not match")

    training = TrainingMetrics(best_epoch=1, map50=0.9, map5095=0.8)
    baseline_operational = {
        "di_recall": 0.5,
        "small_di_recall": 0.5,
        "wo_as_di_rate": 0.01,
        "FP_di_per_1000_frames": 1,
        "duplicate_box_rate": 0.1,
    }
    operational = {
        "di_recall": 0.6,
        "small_di_recall": 0.5,
        "wo_as_di_rate": 0.01,
        "FP_di_per_1000_frames": 1,
        "duplicate_box_rate": 0.2,
    }
    actual = recommendation(Path("candidate"), Path("baseline"), training, training, operational, baseline_operational)
    if actual != "reject_duplicate_box_rate_rises":
        raise BlockedError(f"BLOCKED: self-check failed: duplicate rate recommendation was {actual!r}")
    try:
        parse_float("inf", "self_check")
    except BlockedError:
        pass
    else:
        raise BlockedError("BLOCKED: self-check failed: infinite float was accepted")


def main(argv: list[str] | None = None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else argv)
    if args.self_check:
        try:
            run_self_check()
        except BlockedError as exc:
            print(str(exc), file=sys.stderr)
            return 2
        print("Self-check passed")
        return 0

    baseline_path = Path(args.baseline_run)
    candidate_paths = [Path(path) for path in args.candidate_runs]
    run_paths = unique_candidate_paths(baseline_path, candidate_paths)

    try:
        baseline_training = read_training_metrics(baseline_path)
        reports = load_operational_reports(args.reports, run_paths)
        baseline_operational = reports.get(baseline_path.name)
        if baseline_operational is None:
            raise BlockedError(f"BLOCKED: missing operational report for baseline {baseline_path.name}")

        candidates: list[Candidate] = []
        for run_path in run_paths:
            training = read_training_metrics(run_path)
            operational = reports.get(run_path.name)
            candidates.append(
                Candidate(
                    name=run_path.name,
                    run_path=run_path,
                    training=training,
                    operational=operational,
                    recommendation=recommendation(
                        run_path,
                        baseline_path,
                        training,
                        baseline_training,
                        operational,
                        baseline_operational,
                    ),
                )
            )

        out_path = Path(args.out)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(make_markdown(candidates), encoding="utf-8")
    except BlockedError as exc:
        print(str(exc), file=sys.stderr)
        return 2

    print(f"Wrote {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

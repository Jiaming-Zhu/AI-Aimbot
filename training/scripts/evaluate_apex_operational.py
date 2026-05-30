import argparse
import csv
import itertools
import json
import struct
from collections import defaultdict
from pathlib import Path

import yaml

DI_CLASS = 0
WO_CLASS = 1


def box_iou_xyxy(a, b):
    ax1, ay1, ax2, ay2 = a
    bx1, by1, bx2, by2 = b

    inter_x1 = max(ax1, bx1)
    inter_y1 = max(ay1, by1)
    inter_x2 = min(ax2, bx2)
    inter_y2 = min(ay2, by2)

    inter_w = max(0.0, inter_x2 - inter_x1)
    inter_h = max(0.0, inter_y2 - inter_y1)
    intersection = inter_w * inter_h

    area_a = max(0.0, ax2 - ax1) * max(0.0, ay2 - ay1)
    area_b = max(0.0, bx2 - bx1) * max(0.0, by2 - by1)
    union = area_a + area_b - intersection

    if union <= 0.0:
        return 0.0
    return intersection / union


def bucket_by_height(xyxy):
    height = max(0.0, xyxy[3] - xyxy[1])
    if height < 16:
        return "tiny"
    if height < 32:
        return "small"
    if height < 96:
        return "medium"
    return "large"


def compute_frame_metrics(labels, preds, match_iou, duplicate_iou):
    metrics = {
        "frames": 1,
        "labels": len(labels),
        "preds": len(preds),
        "tp": 0,
        "fp": 0,
        "fn": 0,
        "di_labels": 0,
        "wo_labels": 0,
        "di_tp": 0,
        "wo_tp": 0,
        "di_fp": 0,
        "wo_fp": 0,
        "di_fn": 0,
        "wo_fn": 0,
        "wo_as_di": 0,
        "di_as_wo": 0,
        "duplicate_boxes": 0,
        "tiny_di_labels": 0,
        "small_di_labels": 0,
        "tiny_di_tp": 0,
        "small_di_tp": 0,
    }

    for label in labels:
        label_cls = label["cls"]
        if label_cls == DI_CLASS:
            metrics["di_labels"] += 1
            bucket = bucket_by_height(label["xyxy"])
            if bucket == "tiny":
                metrics["tiny_di_labels"] += 1
            elif bucket == "small":
                metrics["small_di_labels"] += 1
        elif label_cls == WO_CLASS:
            metrics["wo_labels"] += 1

    for left_index, left_pred in enumerate(preds):
        for right_pred in preds[left_index + 1:]:
            if box_iou_xyxy(left_pred["xyxy"], right_pred["xyxy"]) >= duplicate_iou:
                metrics["duplicate_boxes"] += 1

    candidates = []
    for label_index, label in enumerate(labels):
        for pred_index, pred in enumerate(preds):
            iou = box_iou_xyxy(label["xyxy"], pred["xyxy"])
            if iou >= match_iou:
                candidates.append((iou, label_index, pred_index))

    matched_labels = set()
    matched_preds = set()
    matches = []
    for iou, label_index, pred_index in sorted(candidates, reverse=True):
        if label_index in matched_labels or pred_index in matched_preds:
            continue
        matched_labels.add(label_index)
        matched_preds.add(pred_index)
        matches.append((label_index, pred_index, iou))

    for label_index, pred_index, _iou in matches:
        label = labels[label_index]
        pred = preds[pred_index]
        label_cls = label["cls"]
        pred_cls = pred["cls"]

        if label_cls == pred_cls:
            if label_cls == DI_CLASS:
                metrics["di_tp"] += 1
                bucket = bucket_by_height(label["xyxy"])
                if bucket == "tiny":
                    metrics["tiny_di_tp"] += 1
                elif bucket == "small":
                    metrics["small_di_tp"] += 1
            elif label_cls == WO_CLASS:
                metrics["wo_tp"] += 1
        else:
            if label_cls == WO_CLASS and pred_cls == DI_CLASS:
                metrics["wo_fn"] += 1
                metrics["di_fp"] += 1
                metrics["wo_as_di"] += 1
            elif label_cls == DI_CLASS and pred_cls == WO_CLASS:
                metrics["di_fn"] += 1
                metrics["wo_fp"] += 1
                metrics["di_as_wo"] += 1

    for label_index, label in enumerate(labels):
        if label_index in matched_labels:
            continue
        if label["cls"] == DI_CLASS:
            metrics["di_fn"] += 1
        elif label["cls"] == WO_CLASS:
            metrics["wo_fn"] += 1

    for pred_index, pred in enumerate(preds):
        if pred_index in matched_preds:
            continue
        if pred["cls"] == DI_CLASS:
            metrics["di_fp"] += 1
        elif pred["cls"] == WO_CLASS:
            metrics["wo_fp"] += 1

    metrics["tp"] = metrics["di_tp"] + metrics["wo_tp"]
    metrics["fp"] = metrics["di_fp"] + metrics["wo_fp"]
    metrics["fn"] = metrics["di_fn"] + metrics["wo_fn"]
    return metrics


def safe_div(numerator, denominator):
    if denominator == 0:
        return 0.0
    return numerator / denominator


def resolve_split_source(data_yaml_path, split):
    data_yaml_path = Path(data_yaml_path)
    with data_yaml_path.open("r", encoding="utf-8") as handle:
        data = yaml.safe_load(handle)

    if split not in data:
        raise KeyError(f"Split '{split}' is not defined in {data_yaml_path}")

    split_value = data[split]
    yaml_dir = data_yaml_path.parent
    base_path = Path(data.get("path", yaml_dir))
    if not base_path.is_absolute():
        base_path = yaml_dir / base_path

    def resolve_one(value):
        value_path = Path(value)
        if not value_path.is_absolute():
            value_path = base_path / value_path
        return value_path.resolve()

    if isinstance(split_value, list):
        return [resolve_one(value) for value in split_value]
    return resolve_one(split_value)


def collect_image_paths(split_source):
    if isinstance(split_source, list):
        image_paths = []
        for source in split_source:
            if source.suffix.lower() == ".txt":
                image_paths.extend(read_split_txt(source))
            elif source.is_dir():
                image_paths.extend(read_image_dir(source))
            else:
                image_paths.append(str(source))
        return image_paths

    if split_source.suffix.lower() == ".txt":
        return read_split_txt(split_source)
    if split_source.is_dir():
        return read_image_dir(split_source)
    return [str(split_source)]


def read_split_txt(split_txt):
    split_txt = Path(split_txt)
    image_paths = []
    with split_txt.open("r", encoding="utf-8") as handle:
        for line in handle:
            path = line.strip()
            if not path:
                continue
            image_path = Path(path)
            if not image_path.is_absolute():
                image_path = split_txt.parent / image_path
            image_paths.append(str(image_path.resolve()))
    return image_paths


def read_image_dir(image_dir):
    image_dir = Path(image_dir)
    suffixes = {".bmp", ".jpg", ".jpeg", ".png", ".tif", ".tiff", ".webp"}
    return [str(path) for path in sorted(image_dir.rglob("*")) if path.suffix.lower() in suffixes]


def label_path_for_image(image_path):
    image_path = Path(image_path)
    parts = list(image_path.parts)
    for index, part in enumerate(parts):
        if part == "images":
            parts[index] = "labels"
            return Path(*parts).with_suffix(".txt")
    return image_path.parent.parent / "labels" / image_path.parent.name / f"{image_path.stem}.txt"


def image_size(path):
    path = Path(path)
    with path.open("rb") as handle:
        header = handle.read(32)
        if header.startswith(b"\x89PNG\r\n\x1a\n") and header[12:16] == b"IHDR":
            width, height = struct.unpack(">II", header[16:24])
            return width, height

        handle.seek(0)
        if handle.read(2) == b"\xff\xd8":
            while True:
                marker_prefix = handle.read(1)
                if not marker_prefix:
                    break
                if marker_prefix != b"\xff":
                    continue
                marker = handle.read(1)
                while marker == b"\xff":
                    marker = handle.read(1)
                if marker in {b"\xc0", b"\xc1", b"\xc2", b"\xc3"}:
                    handle.read(3)
                    height, width = struct.unpack(">HH", handle.read(4))
                    return width, height
                segment_length = struct.unpack(">H", handle.read(2))[0]
                handle.seek(segment_length - 2, 1)

    try:
        from PIL import Image

        with Image.open(path) as image:
            return image.size
    except ImportError:
        pass

    try:
        import cv2

        image = cv2.imread(str(path))
        if image is not None:
            height, width = image.shape[:2]
            return width, height
    except ImportError:
        pass

    raise ValueError(f"Could not determine image size for {path}")


def load_yolo_labels(image_path):
    label_path = label_path_for_image(image_path)
    if not label_path.exists():
        return []

    width, height = image_size(image_path)
    labels = []
    with label_path.open("r", encoding="utf-8") as handle:
        for line_number, line in enumerate(handle, start=1):
            stripped = line.strip()
            if not stripped:
                continue
            parts = stripped.split()
            if len(parts) < 5:
                raise ValueError(f"Invalid YOLO label at {label_path}:{line_number}: {stripped}")
            cls, cx, cy, box_width, box_height = parts[:5]
            cls = int(float(cls))
            cx = float(cx) * width
            cy = float(cy) * height
            box_width = float(box_width) * width
            box_height = float(box_height) * height
            labels.append(
                {
                    "cls": cls,
                    "xyxy": [
                        cx - box_width / 2.0,
                        cy - box_height / 2.0,
                        cx + box_width / 2.0,
                        cy + box_height / 2.0,
                    ],
                }
            )
    return labels


def load_dataset_labels(data_yaml_path, split):
    split_source = resolve_split_source(data_yaml_path, split)
    image_paths = collect_image_paths(split_source)
    labels_by_image = [load_yolo_labels(image_path) for image_path in image_paths]
    return image_paths, labels_by_image


def load_threshold_grid(path):
    with Path(path).open("r", encoding="utf-8") as handle:
        grid = yaml.safe_load(handle)
    return {
        "conf_di": grid.get("conf_di", [0.25]),
        "conf_wo": grid.get("conf_wo", [0.25]),
        "iou_nms": grid.get("iou_nms", [0.7]),
        "match_iou": grid.get("match_iou", 0.5),
        "duplicate_iou": grid.get("duplicate_iou", 0.85),
    }


def aggregate_counts(frame_metrics):
    counts = defaultdict(int)
    for metrics in frame_metrics:
        for key, value in metrics.items():
            counts[key] += value
    return dict(counts)


def summarize_counts(counts, conf_di, conf_wo, iou_nms, model, split):
    summary = dict(counts)
    frames = counts.get("frames", 0)
    di_tp = counts.get("di_tp", 0)
    di_fp = counts.get("di_fp", 0)
    di_labels = counts.get("di_labels", 0)
    wo_tp = counts.get("wo_tp", 0)
    wo_fp = counts.get("wo_fp", 0)
    wo_labels = counts.get("wo_labels", 0)

    summary.update(
        {
            "frames": frames,
            "di_precision": safe_div(di_tp, di_tp + di_fp),
            "di_recall": safe_div(di_tp, di_labels),
            "wo_precision": safe_div(wo_tp, wo_tp + wo_fp),
            "wo_recall": safe_div(wo_tp, wo_labels),
            "FP_di_per_1000_frames": safe_div(di_fp, frames) * 1000.0,
            "wo_as_di_rate": safe_div(counts.get("wo_as_di", 0), wo_labels),
            "di_as_wo_rate": safe_div(counts.get("di_as_wo", 0), di_labels),
            "tiny_di_recall": safe_div(counts.get("tiny_di_tp", 0), counts.get("tiny_di_labels", 0)),
            "small_di_recall": safe_div(counts.get("small_di_tp", 0), counts.get("small_di_labels", 0)),
            "duplicate_box_rate": safe_div(counts.get("duplicate_boxes", 0), frames),
            "conf_di": conf_di,
            "conf_wo": conf_wo,
            "iou_nms": iou_nms,
            "model": model,
            "split": split,
        }
    )
    return summary


def predictions_by_image(results):
    all_predictions = []
    for result in results:
        predictions = []
        boxes = getattr(result, "boxes", None)
        if boxes is None:
            all_predictions.append(predictions)
            continue
        for box in boxes:
            xyxy = box.xyxy[0].tolist()
            predictions.append(
                {
                    "cls": int(box.cls[0].item()),
                    "conf": float(box.conf[0].item()),
                    "xyxy": [float(value) for value in xyxy],
                }
            )
        all_predictions.append(predictions)
    return all_predictions


def filter_predictions(preds, conf_di, conf_wo):
    filtered = []
    for pred in preds:
        if pred["cls"] == DI_CLASS and pred["conf"] >= conf_di:
            filtered.append(pred)
        elif pred["cls"] == WO_CLASS and pred["conf"] >= conf_wo:
            filtered.append(pred)
    return filtered


def iter_chunks(items, chunk_size):
    if chunk_size <= 0:
        raise ValueError("chunk_size must be positive")
    for start in range(0, len(items), chunk_size):
        yield items[start : start + chunk_size]


def predict_all_images(model, image_paths, args, min_conf, iou_nms):
    predictions = []
    for chunk in iter_chunks(image_paths, args.batch):
        results = model.predict(
            source=chunk,
            imgsz=args.imgsz,
            conf=min_conf,
            iou=iou_nms,
            device=args.device,
            batch=args.batch,
            verbose=False,
            stream=True,
        )
        predictions.extend(predictions_by_image(results))
    return predictions


def evaluate_thresholds(args):
    from ultralytics import YOLO

    grid = load_threshold_grid(args.threshold_grid)
    image_paths, labels_by_image = load_dataset_labels(args.data, args.split)
    min_conf = min(min(grid["conf_di"]), min(grid["conf_wo"]))
    rows = []
    model = YOLO(args.model)

    for iou_nms in grid["iou_nms"]:
        predictions = predict_all_images(model, image_paths, args, min_conf, iou_nms)
        if len(predictions) != len(image_paths):
            raise ValueError(
                f"Prediction count mismatch for iou_nms={iou_nms}: "
                f"got {len(predictions)} predictions for {len(image_paths)} images"
            )

        for conf_di, conf_wo in itertools.product(grid["conf_di"], grid["conf_wo"]):
            frame_metrics = []
            for labels, preds in zip(labels_by_image, predictions):
                filtered_preds = filter_predictions(preds, conf_di, conf_wo)
                frame_metrics.append(
                    compute_frame_metrics(
                        labels,
                        filtered_preds,
                        match_iou=grid["match_iou"],
                        duplicate_iou=grid["duplicate_iou"],
                    )
                )
            counts = aggregate_counts(frame_metrics)
            rows.append(
                summarize_counts(
                    counts,
                    conf_di=conf_di,
                    conf_wo=conf_wo,
                    iou_nms=iou_nms,
                    model=args.model,
                    split=args.split,
                )
            )
    return rows


def write_json(rows, path):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as handle:
        json.dump(rows, handle, indent=2)
        handle.write("\n")


def write_csv(rows, path):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    fieldnames = sorted({key for row in rows for key in row})
    preferred = [
        "frames",
        "di_precision",
        "di_recall",
        "wo_precision",
        "wo_recall",
        "FP_di_per_1000_frames",
        "wo_as_di_rate",
        "di_as_wo_rate",
        "tiny_di_recall",
        "small_di_recall",
        "duplicate_box_rate",
        "conf_di",
        "conf_wo",
        "iou_nms",
        "model",
        "split",
    ]
    fieldnames = preferred + [field for field in fieldnames if field not in preferred]
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=fieldnames)
        writer.writeheader()
        writer.writerows(rows)


def parse_args(argv=None):
    parser = argparse.ArgumentParser(description="Evaluate Apex operational DI/WO metrics.")
    parser.add_argument("--model", required=True)
    parser.add_argument("--data", required=True)
    parser.add_argument("--split", choices=["val", "test"], default="val")
    parser.add_argument("--threshold-grid", default="training/config/apex_threshold_grid.yaml")
    parser.add_argument("--imgsz", type=int, default=640)
    parser.add_argument("--device", default="0")
    parser.add_argument("--batch", type=int, default=32)
    parser.add_argument("--out-json", required=True)
    parser.add_argument("--out-csv", required=True)
    parser.add_argument("--save-pred-samples", action="store_true")
    args = parser.parse_args(argv)
    if args.save_pred_samples:
        parser.error("--save-pred-samples is not implemented yet; visual sample export is not implemented yet.")
    return args


def main(argv=None):
    args = parse_args(argv)
    rows = evaluate_thresholds(args)
    write_json(rows, args.out_json)
    write_csv(rows, args.out_csv)
    if rows:
        print(f"Wrote {len(rows)} threshold rows for {rows[0]['frames']} frames")
    else:
        print("Wrote 0 threshold rows")


if __name__ == "__main__":
    main()

import tempfile
import unittest
from argparse import Namespace
from pathlib import Path
from unittest.mock import patch

from training.scripts.evaluate_apex_operational import (
    box_iou_xyxy,
    bucket_by_height,
    compute_frame_metrics,
    evaluate_thresholds,
    load_dataset_labels,
    parse_args,
    read_split_txt,
)


class OperationalMetricTests(unittest.TestCase):
    def test_iou_identical_boxes(self):
        self.assertAlmostEqual(box_iou_xyxy([0, 0, 10, 10], [0, 0, 10, 10]), 1.0)

    def test_iou_disjoint_boxes(self):
        self.assertEqual(box_iou_xyxy([0, 0, 10, 10], [20, 20, 30, 30]), 0.0)

    def test_small_bucket_by_height(self):
        self.assertEqual(bucket_by_height([0, 12, 10, 0]), "tiny")
        self.assertEqual(bucket_by_height([0, 0, 10, 12]), "tiny")
        self.assertEqual(bucket_by_height([0, 0, 10, 24]), "small")
        self.assertEqual(bucket_by_height([0, 0, 10, 64]), "medium")
        self.assertEqual(bucket_by_height([0, 0, 10, 128]), "large")

    def test_wo_as_di_confusion(self):
        labels = [{"cls": 1, "xyxy": [0, 0, 10, 10]}]
        preds = [{"cls": 0, "conf": 0.9, "xyxy": [0, 0, 10, 10]}]
        metrics = compute_frame_metrics(labels, preds, match_iou=0.5, duplicate_iou=0.85)
        self.assertEqual(metrics["wo_as_di"], 1)
        self.assertEqual(metrics["di_as_wo"], 0)

    def test_duplicate_box_rate_counts_same_target_overlap(self):
        labels = [{"cls": 0, "xyxy": [0, 0, 20, 20]}]
        preds = [
            {"cls": 0, "conf": 0.9, "xyxy": [0, 0, 20, 20]},
            {"cls": 1, "conf": 0.8, "xyxy": [0.5, 0.5, 20.5, 20.5]},
        ]
        metrics = compute_frame_metrics(labels, preds, match_iou=0.5, duplicate_iou=0.85)
        self.assertEqual(metrics["duplicate_boxes"], 1)

    def test_duplicate_box_rate_respects_pair_iou_threshold(self):
        labels = [{"cls": 0, "xyxy": [0, 0, 20, 20]}]
        preds = [
            {"cls": 0, "conf": 0.9, "xyxy": [0, 0, 20, 20]},
            {"cls": 1, "conf": 0.8, "xyxy": [1, 1, 21, 21]},
        ]
        metrics = compute_frame_metrics(labels, preds, match_iou=0.5, duplicate_iou=0.85)
        self.assertEqual(metrics["duplicate_boxes"], 0)

    def test_class_specific_accounting(self):
        labels = [
            {"cls": 0, "xyxy": [0, 0, 10, 10]},
            {"cls": 1, "xyxy": [20, 20, 30, 30]},
            {"cls": 0, "xyxy": [40, 40, 50, 50]},
        ]
        preds = [
            {"cls": 0, "conf": 0.9, "xyxy": [0, 0, 10, 10]},
            {"cls": 0, "conf": 0.8, "xyxy": [20, 20, 30, 30]},
            {"cls": 0, "conf": 0.7, "xyxy": [60, 60, 70, 70]},
        ]
        metrics = compute_frame_metrics(labels, preds, match_iou=0.5, duplicate_iou=0.85)

        self.assertEqual(metrics["di_labels"], 2)
        self.assertEqual(metrics["wo_labels"], 1)
        self.assertEqual(metrics["di_tp"], 1)
        self.assertEqual(metrics["wo_tp"], 0)
        self.assertEqual(metrics["di_fp"], 2)
        self.assertEqual(metrics["wo_fp"], 0)
        self.assertEqual(metrics["di_fn"], 1)
        self.assertEqual(metrics["wo_fn"], 1)
        self.assertEqual(metrics["wo_as_di"], 1)
        self.assertEqual(metrics["di_as_wo"], 0)

    def test_save_pred_samples_fails_fast_during_arg_parse(self):
        with self.assertRaises(SystemExit):
            parse_args(
                [
                    "--save-pred-samples",
                    "--model",
                    "model.pt",
                    "--data",
                    "data.yaml",
                    "--out-json",
                    "out.json",
                    "--out-csv",
                    "out.csv",
                ]
            )

    def test_read_split_txt_resolves_relative_entries_against_split_parent(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            split_dir = Path(tmpdir) / "splits"
            split_dir.mkdir()
            split_path = split_dir / "val.txt"
            absolute_image = Path(tmpdir) / "absolute.png"
            split_path.write_text(f"../images/relative.png\n{absolute_image}\n", encoding="utf-8")

            image_paths = read_split_txt(split_path)

        self.assertEqual(image_paths[0], str((split_dir / "../images/relative.png").resolve()))
        self.assertEqual(image_paths[1], str(absolute_image))

    def test_load_dataset_labels_resolves_relative_dataset_path_against_yaml_parent(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            root = Path(tmpdir)
            config_dir = root / "config"
            dataset_dir = root / "dataset"
            image_dir = dataset_dir / "images" / "val"
            split_dir = dataset_dir / "splits"
            image_dir.mkdir(parents=True)
            split_dir.mkdir(parents=True)

            image_path = image_dir / "empty.png"
            image_path.write_bytes(
                b"\x89PNG\r\n\x1a\n"
                b"\x00\x00\x00\rIHDR"
                b"\x00\x00\x00\x01\x00\x00\x00\x01\x08\x02\x00\x00\x00"
                b"\x00\x00\x00\x00"
                b"\x00\x00\x00\x00IEND\xaeB`\x82"
            )
            (split_dir / "val.txt").write_text("../images/val/empty.png\n", encoding="utf-8")
            config_dir.mkdir()
            data_yaml = config_dir / "data.yaml"
            data_yaml.write_text("path: ../dataset\nval: splits/val.txt\nnames:\n  0: di\n", encoding="utf-8")

            image_paths, labels = load_dataset_labels(data_yaml, "val")

        self.assertEqual(image_paths, [str(image_path.resolve())])
        self.assertEqual(labels, [[]])

    def test_evaluate_thresholds_rejects_prediction_count_mismatch(self):
        args = Namespace(
            threshold_grid="grid.yaml",
            data="data.yaml",
            split="val",
            model="model.pt",
            batch=32,
            imgsz=640,
            device="0",
        )
        grid = {
            "conf_di": [0.1],
            "conf_wo": [0.1],
            "iou_nms": [0.45],
            "match_iou": 0.5,
            "duplicate_iou": 0.85,
        }
        with patch("training.scripts.evaluate_apex_operational.load_threshold_grid", return_value=grid), patch(
            "training.scripts.evaluate_apex_operational.load_dataset_labels",
            return_value=(["one.png", "two.png"], [[], []]),
        ), patch("training.scripts.evaluate_apex_operational.predict_all_images", return_value=[[]]), patch(
            "ultralytics.YOLO", return_value=object()
        ):
            with self.assertRaises(ValueError):
                evaluate_thresholds(args)


if __name__ == "__main__":
    unittest.main()

import unittest

from training.scripts.evaluate_apex_operational import (
    box_iou_xyxy,
    bucket_by_height,
    compute_frame_metrics,
)


class OperationalMetricTests(unittest.TestCase):
    def test_iou_identical_boxes(self):
        self.assertAlmostEqual(box_iou_xyxy([0, 0, 10, 10], [0, 0, 10, 10]), 1.0)

    def test_iou_disjoint_boxes(self):
        self.assertEqual(box_iou_xyxy([0, 0, 10, 10], [20, 20, 30, 30]), 0.0)

    def test_small_bucket_by_height(self):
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


if __name__ == "__main__":
    unittest.main()

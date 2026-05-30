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

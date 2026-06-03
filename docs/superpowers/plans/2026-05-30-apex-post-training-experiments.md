# APEX Post-Training Experiments Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a reproducible post-training workflow that decides the current best APEX `di`/`wo` candidate from existing APEX val data, while keeping the later generalization benchmark as a separate follow-up.

**Architecture:** Keep final APEX training separate from external humanoid data: external `person` data is only an initialization source, never mixed into the final `di`/`wo` dataset. Add a dedicated experiment runner for frozen warmup, full low-LR fine-tune, COCO/APEX controls, and baseline polish; add evaluation scripts that report enemy recall, teammate-as-enemy errors, false positives, small-target recall, duplicate boxes, and TensorRT export readiness.

**Tech Stack:** PowerShell, Python 3.11 `aimbot-train` conda env, Ultralytics YOLO11, PyTorch CUDA, TensorBoard, existing `training/config/*.yaml`, existing C++ TensorRT runtime at `E:\Programming\AI-Aimbot\cVersion`.

---

## Current State

- APEX dataset config: `E:\Programming\AI-Aimbot\training\config\apex_diwo.yaml`
  - `0 = di`
  - `1 = wo`
  - Train/val/test split files already exist under `E:\Programming\AI-Aimbot\training\splits`.
- Humanoid dataset config: `E:\Programming\AI-Aimbot\training\config\humanoid_person.yaml`
  - `0 = person`
  - Do not mix these labels into final APEX training.
- APEX-only baseline run: `E:\Programming\AI-Aimbot\training\runs\apex_baseline_640`
  - Finished 60 epochs.
  - Final visible metrics: `precision=0.94884`, `recall=0.93811`, `mAP50=0.96884`, `mAP50-95=0.71423`.
  - Candidate weight: `E:\Programming\AI-Aimbot\training\runs\apex_baseline_640\weights\best.pt`
- Humanoid pretrain run: `E:\Programming\AI-Aimbot\training\runs\humanoid_pretrain_640`
  - Early stopped at epoch 116; best epoch was 101.
  - Best visible metrics: `precision=0.86047`, `recall=0.72964`, `mAP50=0.83049`, `mAP50-95=0.53096`.
  - Candidate weight: `E:\Programming\AI-Aimbot\training\runs\humanoid_pretrain_640\weights\best.pt`
- Accidental unreviewed APEX fine-tune was stopped and archived:
  - `E:\Programming\AI-Aimbot\training\runs\apex_from_humanoid_640_aborted_unreviewed_20260530_120118`
  - Do not use it for conclusions.

## Non-Negotiable Rules

1. Do not directly mix `training/humanoid/yolo` into `apex_diwo.yaml`.
2. Do not treat external `person` labels as `di`.
3. Do not start long training runs until this plan's runner, dry-run checks, and evaluation criteria are in place.
4. Compare humanoid-pretrained candidates against both the old APEX baseline and at least one schedule-controlled APEX/COCO candidate.
5. Deployment decision must use operational metrics, not only TensorBoard `mAP`.

## Current Selection Scope

There is no separate real-game generalization benchmark yet. For this phase, select the best candidate using the existing APEX val split plus APEX-derived operational metrics. Treat that result as the **current APEX-val winner**, not proof that the model is fully generalized to live gameplay.

Later, when real-game screenshots or recorded frame sequences exist, add a separate Generalization/OOD Benchmark and re-rank the same candidate models before calling one of them the true deployment winner.

## File Structure

- Create `E:\Programming\AI-Aimbot\training\scripts\run_apex_finetune_experiments.ps1`
  - One entrypoint for controlled post-training experiments.
  - Supports `-Experiment hpre_two_stage`, `coco_two_stage`, `hpre_direct`, `baseline_polish`, and `all`.
  - Supports `-Stage stage1`, `stage2`, `direct`, `polish`, `all`.
  - Supports `-DryRun` so commands can be reviewed without starting training.
  - Uses fixed `batch`, explicit `optimizer=SGD`, explicit LR, controlled augmentation, and stable run names.
- Create `E:\Programming\AI-Aimbot\training\scripts\evaluate_apex_operational.py`
  - Runs model predictions over an APEX split and calculates deployment-oriented metrics.
  - Reports per-class precision/recall, `FP_di_per_1000_frames`, `wo_as_di_rate`, `di_as_wo_rate`, `small_di_recall`, `duplicate_box_rate`.
  - Saves JSON and CSV summaries under `E:\Programming\AI-Aimbot\training\reports`.
- Create `E:\Programming\AI-Aimbot\training\scripts\compare_apex_candidates.py`
  - Reads Ultralytics `results.csv` plus operational JSON reports.
  - Produces a ranked comparison table and a short keep/reject recommendation.
- Create `E:\Programming\AI-Aimbot\training\tests\test_evaluate_apex_operational.py`
  - Unit tests for IoU, matching, class-confusion metrics, duplicate detection, and small-target buckets.
- Create `E:\Programming\AI-Aimbot\training\config\apex_threshold_grid.yaml`
  - Defines deployment threshold sweeps: confidence, NMS IoU, small-target buckets, and pass/fail guardrails.
- Modify `E:\Programming\AI-Aimbot\training\README.md`
  - Add the approved post-training flow, TensorBoard notes, experiment commands, and model selection rules.
- Do not modify `E:\Programming\AI-Aimbot\cVersion` in this plan.
  - Runtime integration and TensorRT deployment should be a follow-up plan after a winning `.pt` is selected.

## Experiment Matrix

Run these in order, stopping early if a candidate clearly fails operational guardrails.

| ID | Name | Init Weight | Purpose | Expected Runtime |
| --- | --- | --- | --- | --- |
| A | `hpre_two_stage` | `humanoid_pretrain_640\weights\best.pt` | Main test: external humanoid pretrain then APEX short-freeze + full fine-tune | About 3 hours |
| B | `coco_two_stage` | `E:\Programming\Cheat\PIDaimbotDev\model\yolo11s.pt` | Schedule control: same two-stage flow without humanoid pretrain | About 3 hours |
| C | `hpre_direct` | `humanoid_pretrain_640\weights\best.pt` | Ablation: check if freeze is actually needed | About 3 hours max, often stoppable earlier |
| D | `baseline_polish` | `apex_baseline_640\weights\best.pt` | Conservative production candidate | About 1 hour |

If time is tight, run A and D first, then B. Do not claim humanoid pretrain helps unless A beats B or wins meaningful hard-slice metrics.

## Current APEX-Val Winning Criteria

Keep a candidate only if it satisfies all guardrails on the same APEX val split:

- `mAP50-95` is not lower than `apex_baseline_640`.
- `di_recall` at deployment confidence improves, or tiny/small `di_recall` improves materially.
- `wo_as_di_rate` does not increase.
- `FP_di_per_1000_frames` does not increase.
- Duplicate `di`/`wo` boxes on the same target do not increase.
- Visual prediction samples do not show more flicker-prone false positives.
- Later TensorRT FP16 export does not introduce a visible metric drop.

If two models are close, prefer the one with lower `wo_as_di_rate` and lower `FP_di_per_1000_frames` over the one with slightly higher mAP. In this project, false enemy detections are more harmful than a tiny mAP gain.

Initial operational threshold grid:

```yaml
conf_di: [0.10, 0.15, 0.20, 0.25, 0.30]
conf_wo: [0.10, 0.15, 0.20, 0.25, 0.30]
iou_nms: [0.45, 0.55, 0.65, 0.70]
match_iou: 0.50
small_buckets:
  tiny:
    max_height_px: 16
  small:
    min_height_px: 16
    max_height_px: 32
  medium:
    min_height_px: 32
    max_height_px: 96
  large:
    min_height_px: 96
guardrails:
  max_wo_as_di_delta: 0.0
  max_fp_di_per_1000_delta: 0.0
  min_di_recall_gain: 0.005
  min_small_di_recall_gain: 0.015
```

## Task 1: Freeze The Training Decision And Record Current Baselines

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\reports\post_training_state.md`

- [ ] **Step 1: Verify no accidental fine-tune is running**

Run:

```powershell
Get-Process -Name yolo,python,tensorboard -ErrorAction SilentlyContinue |
  Select-Object Id,ProcessName,CPU,StartTime,Path
```

Expected:
- TensorBoard may be running.
- No active `yolo detect train` process for APEX fine-tune.

- [ ] **Step 2: Record current model artifacts**

Create `training/reports/post_training_state.md`:

```markdown
# APEX Post-Training State

## Baseline

- Run: `training/runs/apex_baseline_640`
- Weight: `training/runs/apex_baseline_640/weights/best.pt`
- Epochs: 60
- Last visible metrics:
  - precision: 0.94884
  - recall: 0.93811
  - mAP50: 0.96884
  - mAP50-95: 0.71423

## Humanoid Pretrain

- Run: `training/runs/humanoid_pretrain_640`
- Weight: `training/runs/humanoid_pretrain_640/weights/best.pt`
- Early stopped: epoch 116
- Best visible metrics:
  - precision: 0.86047
  - recall: 0.72964
  - mAP50: 0.83049
  - mAP50-95: 0.53096

## Aborted Runs

- `training/runs/apex_from_humanoid_640_aborted_unreviewed_20260530_120118`
- Reason: started before the fine-tune strategy and evaluation criteria were agreed.

## Decision Rule

No final model is selected until the experiment matrix and operational evaluation reports are complete.
```

- [ ] **Step 3: Commit the state note**

Run:

```powershell
git add training/reports/post_training_state.md
git commit -m "docs: record apex post-training baseline state"
```

Expected: one docs commit, no training starts.

## Task 2: Add Threshold Grid Config

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\config\apex_threshold_grid.yaml`

- [ ] **Step 1: Create the config**

Create `training/config/apex_threshold_grid.yaml`:

```yaml
conf_di: [0.10, 0.15, 0.20, 0.25, 0.30]
conf_wo: [0.10, 0.15, 0.20, 0.25, 0.30]
iou_nms: [0.45, 0.55, 0.65, 0.70]
match_iou: 0.50
duplicate_iou: 0.85
class_names:
  0: di
  1: wo
small_buckets:
  tiny:
    max_height_px: 16
  small:
    min_height_px: 16
    max_height_px: 32
  medium:
    min_height_px: 32
    max_height_px: 96
  large:
    min_height_px: 96
guardrails:
  max_wo_as_di_delta: 0.0
  max_fp_di_per_1000_delta: 0.0
  min_di_recall_gain: 0.005
  min_small_di_recall_gain: 0.015
```

- [ ] **Step 2: Sanity-read YAML**

Run:

```powershell
& C:\Users\Administrator\miniconda3\envs\aimbot-train\python.exe -c "from pathlib import Path; import yaml; p=Path('training/config/apex_threshold_grid.yaml'); cfg=yaml.safe_load(p.read_text(encoding='utf-8')); assert cfg['match_iou']==0.50; assert 0.20 in cfg['conf_di']; print('ok')"
```

Expected:

```text
ok
```

- [ ] **Step 3: Commit**

Run:

```powershell
git add training/config/apex_threshold_grid.yaml
git commit -m "config: add apex operational threshold grid"
```

## Task 3: Build A Dry-Run First Experiment Runner

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\scripts\run_apex_finetune_experiments.ps1`

- [ ] **Step 1: Create the runner skeleton**

Implement:

```powershell
param(
  [ValidateSet("hpre_two_stage", "coco_two_stage", "hpre_direct", "baseline_polish", "all")]
  [string]$Experiment = "hpre_two_stage",

  [ValidateSet("stage1", "stage2", "direct", "polish", "all")]
  [string]$Stage = "all",

  [int]$ImgSize = 640,
  [int]$Batch = 32,
  [int]$Workers = 8,
  [int]$Device = 0,
  [int]$Seed = 0,
  [switch]$DryRun
)

$ErrorActionPreference = "Stop"
$Root = "E:\Programming\AI-Aimbot"
$Project = "$Root\training\runs\apex_ft"
$ApexData = "$Root\training\config\apex_diwo.yaml"
$BaseYolo11s = "E:\Programming\Cheat\PIDaimbotDev\model\yolo11s.pt"
$HumanoidBest = "$Root\training\runs\humanoid_pretrain_$ImgSize\weights\best.pt"
$ApexBaselineBest = "$Root\training\runs\apex_baseline_$ImgSize\weights\best.pt"
$env:PYTHONIOENCODING = "utf-8"
$OutputEncoding = [System.Text.UTF8Encoding]::new()

function Assert-Exists($Path, $Description) {
  if (-not (Test-Path -LiteralPath $Path)) {
    throw "$Description not found: $Path"
  }
}

function Resolve-YoloExe() {
  if ($env:AIMBOT_TRAIN_YOLO -and (Test-Path -LiteralPath $env:AIMBOT_TRAIN_YOLO)) {
    return $env:AIMBOT_TRAIN_YOLO
  }
  $candidates = @(
    "$env:USERPROFILE\miniconda3\envs\aimbot-train\Scripts\yolo.exe",
    "C:\Users\Administrator\miniconda3\envs\aimbot-train\Scripts\yolo.exe"
  )
  foreach ($candidate in $candidates) {
    if (Test-Path -LiteralPath $candidate) {
      return $candidate
    }
  }
  throw "yolo.exe for aimbot-train was not found. Set AIMBOT_TRAIN_YOLO."
}

function Invoke-YoloTrain($RunName, $ModelPath, $Epochs, $Patience, $ExtraArgs) {
  if (-not $DryRun -or (Test-Path -LiteralPath $ModelPath)) {
    Assert-Exists $ModelPath "Model"
  } else {
    Write-Host "DryRun planned model path may be produced by an earlier stage: $ModelPath"
  }
  Assert-Exists $ApexData "APEX data config"
  New-Item -ItemType Directory -Force -Path $Project | Out-Null
  $YoloExe = Resolve-YoloExe
  $args = @(
    "detect", "train",
    "model=$ModelPath",
    "data=$ApexData",
    "imgsz=$ImgSize",
    "epochs=$Epochs",
    "patience=$Patience",
    "batch=$Batch",
    "device=$Device",
    "workers=$Workers",
    "project=$Project",
    "name=$RunName",
    "exist_ok=False",
    "seed=$Seed",
    "deterministic=True",
    "optimizer=SGD",
    "momentum=0.937",
    "weight_decay=0.0005",
    "cos_lr=True",
    "amp=True",
    "cache=disk"
  ) + $ExtraArgs

  $commandText = "$YoloExe $($args -join ' ')"
  Write-Host $commandText
  if ($DryRun) {
    return
  }
  & $YoloExe @args
  if ($LASTEXITCODE -ne 0) {
    throw "YOLO train failed with exit code $LASTEXITCODE"
  }
}
```

- [ ] **Step 2: Add shared argument sets**

Append:

```powershell
$Stage1Args = @(
  "lr0=0.004",
  "lrf=0.10",
  "warmup_epochs=2.0",
  "freeze=10",
  "mosaic=0.30",
  "close_mosaic=4",
  "mixup=0.0",
  "cutmix=0.0",
  "degrees=0.0",
  "translate=0.05",
  "scale=0.30",
  "shear=0.0",
  "perspective=0.0",
  "fliplr=0.5",
  "hsv_h=0.005",
  "hsv_s=0.25",
  "hsv_v=0.20"
)

$Stage2Args = @(
  "lr0=0.0012",
  "lrf=0.05",
  "warmup_epochs=1.0",
  "mosaic=0.20",
  "close_mosaic=15",
  "mixup=0.0",
  "cutmix=0.0",
  "degrees=0.0",
  "translate=0.04",
  "scale=0.25",
  "shear=0.0",
  "perspective=0.0",
  "fliplr=0.5",
  "hsv_h=0.005",
  "hsv_s=0.25",
  "hsv_v=0.20"
)

$DirectArgs = @(
  "lr0=0.0015",
  "lrf=0.05",
  "warmup_epochs=2.0",
  "mosaic=0.20",
  "close_mosaic=15",
  "mixup=0.0",
  "cutmix=0.0",
  "degrees=0.0",
  "translate=0.04",
  "scale=0.25",
  "shear=0.0",
  "perspective=0.0",
  "fliplr=0.5",
  "hsv_h=0.005",
  "hsv_s=0.25",
  "hsv_v=0.20"
)

$PolishArgs = @(
  "lr0=0.0006",
  "lrf=0.10",
  "warmup_epochs=1.0",
  "mosaic=0.10",
  "close_mosaic=10",
  "mixup=0.0",
  "cutmix=0.0",
  "degrees=0.0",
  "translate=0.03",
  "scale=0.20",
  "shear=0.0",
  "perspective=0.0",
  "fliplr=0.5",
  "hsv_h=0.003",
  "hsv_s=0.20",
  "hsv_v=0.15"
)
```

- [ ] **Step 3: Add experiment dispatch**

Append:

```powershell
function Run-HpreTwoStage() {
  if ($Stage -eq "stage1" -or $Stage -eq "all") {
    Invoke-YoloTrain "hpre_yolo11s_${ImgSize}_stage1" $HumanoidBest 12 8 $Stage1Args
  }
  if ($Stage -eq "stage2" -or $Stage -eq "all") {
    $Stage1Best = "$Project\hpre_yolo11s_${ImgSize}_stage1\weights\best.pt"
    Invoke-YoloTrain "hpre_yolo11s_${ImgSize}_stage2" $Stage1Best 70 18 $Stage2Args
  }
}

function Run-CocoTwoStage() {
  if ($Stage -eq "stage1" -or $Stage -eq "all") {
    Invoke-YoloTrain "coco_yolo11s_${ImgSize}_stage1" $BaseYolo11s 12 8 $Stage1Args
  }
  if ($Stage -eq "stage2" -or $Stage -eq "all") {
    $Stage1Best = "$Project\coco_yolo11s_${ImgSize}_stage1\weights\best.pt"
    Invoke-YoloTrain "coco_yolo11s_${ImgSize}_stage2" $Stage1Best 70 18 $Stage2Args
  }
}

function Run-HpreDirect() {
  if ($Stage -eq "direct" -or $Stage -eq "all") {
    Invoke-YoloTrain "hpre_yolo11s_${ImgSize}_direct" $HumanoidBest 80 20 $DirectArgs
  }
}

function Run-BaselinePolish() {
  if ($Stage -eq "polish" -or $Stage -eq "all") {
    Invoke-YoloTrain "apex_baseline_${ImgSize}_low_lr_polish" $ApexBaselineBest 30 10 $PolishArgs
  }
}

switch ($Experiment) {
  "hpre_two_stage" { Run-HpreTwoStage }
  "coco_two_stage" { Run-CocoTwoStage }
  "hpre_direct" { Run-HpreDirect }
  "baseline_polish" { Run-BaselinePolish }
  "all" {
    Run-HpreTwoStage
    Run-CocoTwoStage
    Run-HpreDirect
    Run-BaselinePolish
  }
}
```

- [ ] **Step 4: Dry-run the main candidate**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File training/scripts/run_apex_finetune_experiments.ps1 -Experiment hpre_two_stage -Stage stage1 -DryRun
```

Expected:
- Prints exactly one `yolo detect train` command.
- Contains `model=E:\Programming\AI-Aimbot\training\runs\humanoid_pretrain_640\weights\best.pt`.
- Contains `freeze=10`, `lr0=0.004`, `mosaic=0.30`.
- Does not create a training run.

- [ ] **Step 5: Dry-run all experiments**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File training/scripts/run_apex_finetune_experiments.ps1 -Experiment all -DryRun
```

Expected:
- Prints six commands:
  - HPre stage1
  - HPre stage2
  - COCO stage1
  - COCO stage2
  - HPre direct
  - baseline polish
- No GPU training starts.

- [ ] **Step 6: Commit**

Run:

```powershell
git add training/scripts/run_apex_finetune_experiments.ps1
git commit -m "train: add apex fine-tune experiment runner"
```

## Task 4: Unit-Test Operational Metric Primitives

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\scripts\evaluate_apex_operational.py`
- Create: `E:\Programming\AI-Aimbot\training\tests\test_evaluate_apex_operational.py`

- [ ] **Step 1: Write tests first**

Create `training/tests/test_evaluate_apex_operational.py`:

```python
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
            {"cls": 1, "conf": 0.8, "xyxy": [1, 1, 21, 21]},
        ]
        metrics = compute_frame_metrics(labels, preds, match_iou=0.5, duplicate_iou=0.85)
        self.assertEqual(metrics["duplicate_boxes"], 1)


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Step 2: Run tests and confirm failure**

Run:

```powershell
& C:\Users\Administrator\miniconda3\envs\aimbot-train\python.exe -m unittest training.tests.test_evaluate_apex_operational -v
```

Expected: FAIL because `training.scripts.evaluate_apex_operational` does not exist yet.

- [ ] **Step 3: Implement pure metric functions**

Create `training/scripts/evaluate_apex_operational.py` with these functions first:

```python
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Iterable


def box_iou_xyxy(a: list[float], b: list[float]) -> float:
    ax1, ay1, ax2, ay2 = a
    bx1, by1, bx2, by2 = b
    ix1 = max(ax1, bx1)
    iy1 = max(ay1, by1)
    ix2 = min(ax2, bx2)
    iy2 = min(ay2, by2)
    iw = max(0.0, ix2 - ix1)
    ih = max(0.0, iy2 - iy1)
    inter = iw * ih
    area_a = max(0.0, ax2 - ax1) * max(0.0, ay2 - ay1)
    area_b = max(0.0, bx2 - bx1) * max(0.0, by2 - by1)
    union = area_a + area_b - inter
    return 0.0 if union <= 0.0 else inter / union


def bucket_by_height(xyxy: list[float]) -> str:
    height = max(0.0, xyxy[3] - xyxy[1])
    if height < 16:
        return "tiny"
    if height < 32:
        return "small"
    if height < 96:
        return "medium"
    return "large"


def compute_frame_metrics(
    labels: list[dict],
    preds: list[dict],
    match_iou: float,
    duplicate_iou: float,
) -> dict[str, int]:
    matched_label_ids: set[int] = set()
    matched_pred_ids: set[int] = set()
    out = {
        "frames": 1,
        "di_labels": sum(1 for item in labels if item["cls"] == 0),
        "wo_labels": sum(1 for item in labels if item["cls"] == 1),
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
        if label["cls"] == 0:
            bucket = bucket_by_height(label["xyxy"])
            if bucket == "tiny":
                out["tiny_di_labels"] += 1
            elif bucket == "small":
                out["small_di_labels"] += 1

    pairs: list[tuple[float, int, int]] = []
    for li, label in enumerate(labels):
        for pi, pred in enumerate(preds):
            iou = box_iou_xyxy(label["xyxy"], pred["xyxy"])
            if iou >= match_iou:
                pairs.append((iou, li, pi))
    pairs.sort(reverse=True)

    for _, li, pi in pairs:
        if li in matched_label_ids or pi in matched_pred_ids:
            continue
        label = labels[li]
        pred = preds[pi]
        matched_label_ids.add(li)
        matched_pred_ids.add(pi)
        if label["cls"] == pred["cls"] == 0:
            out["di_tp"] += 1
            bucket = bucket_by_height(label["xyxy"])
            if bucket == "tiny":
                out["tiny_di_tp"] += 1
            elif bucket == "small":
                out["small_di_tp"] += 1
        elif label["cls"] == pred["cls"] == 1:
            out["wo_tp"] += 1
        elif label["cls"] == 1 and pred["cls"] == 0:
            out["wo_as_di"] += 1
        elif label["cls"] == 0 and pred["cls"] == 1:
            out["di_as_wo"] += 1

    for li, label in enumerate(labels):
        if li in matched_label_ids:
            continue
        if label["cls"] == 0:
            out["di_fn"] += 1
        elif label["cls"] == 1:
            out["wo_fn"] += 1

    for pi, pred in enumerate(preds):
        if pi in matched_pred_ids:
            continue
        if pred["cls"] == 0:
            out["di_fp"] += 1
        elif pred["cls"] == 1:
            out["wo_fp"] += 1

    for i, left in enumerate(preds):
        for right in preds[i + 1 :]:
            if box_iou_xyxy(left["xyxy"], right["xyxy"]) >= duplicate_iou:
                out["duplicate_boxes"] += 1

    return out
```

- [ ] **Step 4: Run tests and confirm pass**

Run:

```powershell
& C:\Users\Administrator\miniconda3\envs\aimbot-train\python.exe -m unittest training.tests.test_evaluate_apex_operational -v
```

Expected: all tests pass.

- [ ] **Step 5: Commit**

Run:

```powershell
git add training/scripts/evaluate_apex_operational.py training/tests/test_evaluate_apex_operational.py
git commit -m "test: add apex operational metric primitives"
```

## Task 5: Add Full Operational Evaluation CLI

**Files:**
- Modify: `E:\Programming\AI-Aimbot\training\scripts\evaluate_apex_operational.py`

- [ ] **Step 1: Add CLI arguments**

Add `argparse` support for:

```text
--model
--data
--split val|test
--threshold-grid training/config/apex_threshold_grid.yaml
--imgsz 640
--device 0
--batch 32
--out-json training/reports/<name>.json
--out-csv training/reports/<name>.csv
--save-pred-samples
```

- [ ] **Step 2: Implement label loading**

Use the YOLO data YAML to resolve `val` or `test`.

Required behavior:
- If the split value is a `.txt` file, read image paths from it.
- For each image path, locate label path by replacing `/images/` with `/labels/` and changing suffix to `.txt`.
- Convert YOLO normalized `cls cx cy w h` labels to original image `xyxy`.
- Preserve empty-label images because they are essential for FP/frame.

- [ ] **Step 3: Implement prediction**

Use Ultralytics:

```python
from ultralytics import YOLO

model = YOLO(args.model)
results = model.predict(
    source=image_paths,
    imgsz=args.imgsz,
    conf=min_conf,
    iou=max_iou,
    device=args.device,
    batch=args.batch,
    verbose=False,
)
```

For each threshold combination:
- Filter predictions by class-specific confidence.
- Run the same matching logic.
- Aggregate counts.

- [ ] **Step 4: Compute summary metrics**

Output at least:

```text
frames
di_precision
di_recall
wo_precision
wo_recall
FP_di_per_1000_frames
wo_as_di_rate
di_as_wo_rate
tiny_di_recall
small_di_recall
duplicate_box_rate
conf_di
conf_wo
iou_nms
model
split
```

- [ ] **Step 5: Run a tiny smoke evaluation**

Run on the baseline with a quick single threshold first:

```powershell
& C:\Users\Administrator\miniconda3\envs\aimbot-train\python.exe training/scripts/evaluate_apex_operational.py `
  --model training/runs/apex_baseline_640/weights/best.pt `
  --data training/config/apex_diwo.yaml `
  --split val `
  --imgsz 640 `
  --device 0 `
  --batch 32 `
  --out-json training/reports/apex_baseline_640_operational_val.json `
  --out-csv training/reports/apex_baseline_640_operational_val.csv
```

Expected:
- JSON and CSV are created.
- `frames` equals the number of val images.
- No crash on empty-label images.

- [ ] **Step 6: Commit**

Run:

```powershell
git add training/scripts/evaluate_apex_operational.py training/reports/apex_baseline_640_operational_val.json training/reports/apex_baseline_640_operational_val.csv
git commit -m "eval: add apex operational metrics"
```

## Task 6: Add Candidate Comparison Script

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\scripts\compare_apex_candidates.py`

- [ ] **Step 1: Implement CSV/JSON loader**

Inputs:

```text
--baseline-run training/runs/apex_baseline_640
--candidate-runs training/runs/apex_ft/hpre_yolo11s_640_stage2 training/runs/apex_ft/coco_yolo11s_640_stage2 training/runs/apex_ft/apex_baseline_640_low_lr_polish
--reports training/reports/*.json
--out training/reports/apex_candidate_comparison.md
```

Read:
- `results.csv` from each run.
- Operational JSON from each evaluated candidate.

- [ ] **Step 2: Implement recommendation logic**

Reject a candidate if:
- `mAP50-95` is lower than baseline and no hard-slice metric improves.
- `wo_as_di_rate` rises.
- `FP_di_per_1000_frames` rises.
- It lacks an operational report.

Prefer a candidate if:
- It keeps `wo_as_di_rate` and FP stable.
- It improves `di_recall` or small `di_recall`.
- It has equal or better `mAP50-95`.

- [ ] **Step 3: Generate Markdown table**

Output columns:

```text
candidate
best_epoch
mAP50
mAP50-95
di_recall
small_di_recall
wo_as_di_rate
FP_di_per_1000_frames
duplicate_box_rate
recommendation
```

- [ ] **Step 4: Smoke-run with only baseline**

Run:

```powershell
& C:\Users\Administrator\miniconda3\envs\aimbot-train\python.exe training/scripts/compare_apex_candidates.py `
  --baseline-run training/runs/apex_baseline_640 `
  --candidate-runs training/runs/apex_baseline_640 `
  --reports training/reports/apex_baseline_640_operational_val.json `
  --out training/reports/apex_candidate_comparison.md
```

Expected:
- Markdown file is created.
- Baseline row is present.
- Recommendation is `baseline_reference`.

- [ ] **Step 5: Commit**

Run:

```powershell
git add training/scripts/compare_apex_candidates.py training/reports/apex_candidate_comparison.md
git commit -m "eval: add apex candidate comparison report"
```

## Task 7: Update Documentation

**Files:**
- Modify: `E:\Programming\AI-Aimbot\training\README.md`

- [ ] **Step 1: Add post-training section**

Append:

```markdown
## APEX post-training experiments

External humanoid/person data is only used as intermediate initialization. It must not be mixed into the final APEX `di`/`wo` dataset because external class `0=person` would be interpreted as `0=di`.

Recommended order:

1. Evaluate `apex_baseline_640`.
2. Run `hpre_two_stage`.
3. Run `baseline_polish`.
4. Run `coco_two_stage` as the schedule control.
5. Run `hpre_direct` only if the first runs leave the freeze question unclear.

Dry-run commands:

```powershell
powershell -ExecutionPolicy Bypass -File training/scripts/run_apex_finetune_experiments.ps1 -Experiment hpre_two_stage -DryRun
powershell -ExecutionPolicy Bypass -File training/scripts/run_apex_finetune_experiments.ps1 -Experiment baseline_polish -DryRun
```

Training commands:

```powershell
powershell -ExecutionPolicy Bypass -File training/scripts/run_apex_finetune_experiments.ps1 -Experiment hpre_two_stage
powershell -ExecutionPolicy Bypass -File training/scripts/run_apex_finetune_experiments.ps1 -Experiment baseline_polish
powershell -ExecutionPolicy Bypass -File training/scripts/run_apex_finetune_experiments.ps1 -Experiment coco_two_stage
```

TensorBoard:

```powershell
tensorboard --logdir E:\Programming\AI-Aimbot\training\runs --host 127.0.0.1 --port 6006
```

Open: http://127.0.0.1:6006

Use Scalars/Time Series for `train/*`, `val/*`, `metrics/mAP50-95(B)`, `metrics/precision(B)`, `metrics/recall(B)`. The Graphs tab only shows the network structure and is not useful for training progress.
```

- [ ] **Step 2: Document model selection**

Append:

```markdown
## Model selection rule

Do not deploy a model just because mAP is slightly higher. Deploy only if:

- `di` recall at the real deployment threshold improves.
- `wo -> di` does not get worse.
- FP per frame does not get worse.
- small-target recall improves or remains stable.
- exported TensorRT FP16 behavior matches PyTorch validation closely.

Most likely production winners:

1. `apex_baseline_640_low_lr_polish`
2. `coco_yolo11s_640_stage2`
3. `hpre_yolo11s_640_stage2`, only if it wins hard slices
```

- [ ] **Step 3: Commit**

Run:

```powershell
git add training/README.md
git commit -m "docs: document apex post-training workflow"
```

## Task 8: Execute Experiments With APEX-Val Checkpoints

**Files:**
- Creates run outputs under: `E:\Programming\AI-Aimbot\training\runs\apex_ft`
- Creates reports under: `E:\Programming\AI-Aimbot\training\reports`

- [ ] **Step 1: Run baseline operational evaluation first**

Run:

```powershell
& C:\Users\Administrator\miniconda3\envs\aimbot-train\python.exe training/scripts/evaluate_apex_operational.py `
  --model training/runs/apex_baseline_640/weights/best.pt `
  --data training/config/apex_diwo.yaml `
  --split val `
  --imgsz 640 `
  --device 0 `
  --batch 32 `
  --out-json training/reports/apex_baseline_640_operational_val.json `
  --out-csv training/reports/apex_baseline_640_operational_val.csv
```

Expected: baseline operational metrics exist before any new candidate is judged.

- [ ] **Step 2: Run main humanoid two-stage candidate**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File training/scripts/run_apex_finetune_experiments.ps1 -Experiment hpre_two_stage
```

Expected:
- `training/runs/apex_ft/hpre_yolo11s_640_stage1/weights/best.pt`
- `training/runs/apex_ft/hpre_yolo11s_640_stage2/weights/best.pt`

- [ ] **Step 3: Evaluate HPre stage2**

Run:

```powershell
& C:\Users\Administrator\miniconda3\envs\aimbot-train\python.exe training/scripts/evaluate_apex_operational.py `
  --model training/runs/apex_ft/hpre_yolo11s_640_stage2/weights/best.pt `
  --data training/config/apex_diwo.yaml `
  --split val `
  --imgsz 640 `
  --device 0 `
  --batch 32 `
  --out-json training/reports/hpre_yolo11s_640_stage2_operational_val.json `
  --out-csv training/reports/hpre_yolo11s_640_stage2_operational_val.csv
```

Expected: report exists. If `wo_as_di_rate` or FP is worse than baseline, mark HPre as risky before running more HPre variants.

- [ ] **Step 4: Run baseline polish**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File training/scripts/run_apex_finetune_experiments.ps1 -Experiment baseline_polish
```

Expected:
- `training/runs/apex_ft/apex_baseline_640_low_lr_polish/weights/best.pt`

- [ ] **Step 5: Evaluate baseline polish**

Run the same evaluator with:

```text
--model training/runs/apex_ft/apex_baseline_640_low_lr_polish/weights/best.pt
--out-json training/reports/apex_baseline_640_low_lr_polish_operational_val.json
--out-csv training/reports/apex_baseline_640_low_lr_polish_operational_val.csv
```

- [ ] **Step 6: Run COCO schedule control**

Run:

```powershell
powershell -ExecutionPolicy Bypass -File training/scripts/run_apex_finetune_experiments.ps1 -Experiment coco_two_stage
```

Expected:
- `training/runs/apex_ft/coco_yolo11s_640_stage2/weights/best.pt`

- [ ] **Step 7: Evaluate COCO stage2**

Run the evaluator with:

```text
--model training/runs/apex_ft/coco_yolo11s_640_stage2/weights/best.pt
--out-json training/reports/coco_yolo11s_640_stage2_operational_val.json
--out-csv training/reports/coco_yolo11s_640_stage2_operational_val.csv
```

- [ ] **Step 8: Compare candidates**

Run:

```powershell
& C:\Users\Administrator\miniconda3\envs\aimbot-train\python.exe training/scripts/compare_apex_candidates.py `
  --baseline-run training/runs/apex_baseline_640 `
  --candidate-runs `
    training/runs/apex_ft/hpre_yolo11s_640_stage2 `
    training/runs/apex_ft/apex_baseline_640_low_lr_polish `
    training/runs/apex_ft/coco_yolo11s_640_stage2 `
  --reports `
    training/reports/apex_baseline_640_operational_val.json `
    training/reports/hpre_yolo11s_640_stage2_operational_val.json `
    training/reports/apex_baseline_640_low_lr_polish_operational_val.json `
    training/reports/coco_yolo11s_640_stage2_operational_val.json `
  --out training/reports/apex_candidate_comparison.md
```

Expected:
- `training/reports/apex_candidate_comparison.md` names one APEX-val recommended candidate or says no candidate beats baseline.
- The report states that this recommendation is based on APEX val only and should be rechecked later on real-game OOD data.

- [ ] **Step 9: Decide whether to run HPre direct**

Run `hpre_direct` only if:
- HPre two-stage is close but unstable, or
- COCO control beats HPre and the freeze strategy may be hurting domain adaptation.

Command:

```powershell
powershell -ExecutionPolicy Bypass -File training/scripts/run_apex_finetune_experiments.ps1 -Experiment hpre_direct
```

- [ ] **Step 10: Commit reports**

Run:

```powershell
git add training/reports/*.json training/reports/*.csv training/reports/*.md
git commit -m "eval: compare apex post-training candidates"
```

## Task 9: Prepare Follow-Up Deployment Candidate Note

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\reports\deployment_candidate.md`

- [ ] **Step 1: Record current APEX-val winning model**

Create:

```markdown
# Current APEX-Val Candidate

## Selected Weight

`training/runs/apex_ft/<winning-run>/weights/best.pt`

## Scope

This model is selected from the current APEX val split and APEX-derived operational metrics. It is a candidate for export and live testing, not a final proof of real-game generalization.

## Reason

- mAP50-95:
- di recall:
- small di recall:
- wo_as_di_rate:
- FP_di_per_1000_frames:
- duplicate_box_rate:

## Export Plan

Use fixed 640, batch 1, no NMS in ONNX if C++ runtime handles decode/NMS:

```powershell
yolo export model=training/runs/apex_ft/<winning-run>/weights/best.pt format=onnx imgsz=640 batch=1 dynamic=False simplify=True opset=13 nms=False
```

Build TensorRT FP16:

```powershell
trtexec --onnx=<winning>.onnx --saveEngine=<winning>_fp16.engine --fp16 --shapes=images:1x3x640x640
```

Runtime validation still required in `cVersion`.
```

- [ ] **Step 2: Commit**

Run:

```powershell
git add training/reports/deployment_candidate.md
git commit -m "docs: record apex deployment candidate"
```

## Risk Notes

- APEX val is the current proxy selection set because no separate generalization benchmark exists yet.
- If APEX splits are random frames from the same videos, val metrics may be optimistic. A future improvement is grouped split by video/session/map if source metadata exists.
- Still-image evaluation cannot fully measure real flicker. Temporal metrics like `miss_burst_len_di`, `class_flip_rate`, and `box_jitter` require sequential frame captures or recorded gameplay clips. Add those after the APEX-val candidate ranking is stable.
- YOLO11s 768 and YOLO11m 640 are intentionally not first in this plan. Try them only after YOLO11s 640 proves the bottleneck is model capacity or tiny-target recall.
- If `batch=32` causes CUDA OOM, lower to `batch=16`, but keep the same batch across A/B/C/D comparisons.

## Execution Handoff

Plan implementation should happen before any new long training run. After Task 1-7 pass, run Task 8 experiments with checkpoints and report after each candidate. Do not auto-deploy a model until `training/reports/apex_candidate_comparison.md` and `training/reports/deployment_candidate.md` exist. For now, choose the best APEX-val candidate first; build a real-game generalization benchmark later.

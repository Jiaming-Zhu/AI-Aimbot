# Humanoid Pretrain Apex Finetune Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a repeatable YOLO11 training and deployment pipeline that uses broad humanoid data for intermediate pretraining, then fine-tunes on the local APEX `di`/`wo` dataset to reduce false detections and box flicker.

**Architecture:** Keep all new training assets under `E:\Programming\AI-Aimbot\training` so the original dataset stays read-only. Use manifest files and converter scripts to normalize external humanoid datasets into YOLO format, then run a staged Ultralytics YOLO11 workflow: baseline APEX-only, humanoid intermediate pretrain, APEX fine-tune, hard-negative refine, ONNX export, TensorRT engine build, and C++ smoke test.

**Tech Stack:** PowerShell, Python 3.11 conda env, PyTorch CUDA 12.8+, Ultralytics YOLO11, OpenCV, TensorRT 10.14, existing `cVersion` runtime.

---

## File Structure

- Create `training/README.md`
  - Human-readable workflow, dataset source links, expected disk use, and exact train/export/deploy commands.
- Create `training/config/datasets.yaml`
  - Central path config for APEX and external humanoid datasets.
- Create `training/config/apex_diwo.yaml`
  - YOLO data config for the final two-class APEX task: class `0=di`, class `1=wo`.
- Create `training/config/humanoid_person.yaml`
  - YOLO data config for the intermediate one-class humanoid/person pretraining task.
- Create `training/scripts/audit_yolo_dataset.py`
  - Audits image/label counts, bad rows, empty labels, class distribution, and image sizes.
- Create `training/scripts/prepare_apex_split.py`
  - Builds deterministic train/val/test list files from `E:\Programming\Cheat\dataset\...\images` without copying source images.
- Create `training/scripts/prepare_humanoid_dataset.py`
  - Normalizes selected external datasets into a local YOLO tree with one class: `person`.
- Create `training/scripts/train_yolo11_stages.ps1`
  - Runs baseline, intermediate pretrain, APEX fine-tune, and hard-negative refine with reproducible run names.
- Create `training/scripts/export_yolo11_to_trt.ps1`
  - Exports ONNX at the chosen image size and builds a TensorRT engine for the RTX 5090.
- Modify `cVersion/src/Config.h`
  - Set default `target_class_filter` to `0` so the runtime aims only at `di` by default.
- Modify generated runtime config files if present:
  - `cVersion/build/aimbot_config.ini`
  - `cVersion/build_codex/aimbot_config.ini`

## Data Source Decision

Use these datasets in this order:

1. SynPlay: game-like synthetic humans. Best match for silhouettes, occlusion, and rendered characters.
2. CrowdHuman: dense real human boxes. Good for occlusion and partial bodies.
3. WiderPerson: broad pedestrian/human boxes. Good for scale variation and small targets.
4. Open Images V7 person subset: optional 50k image cap only. Do not download full Open Images.
5. Local APEX dataset: final source of truth for `di` versus `wo`.

Important rule: external humanoid data must train only a generic `person` detector. Do not label all generic people as `di`; that would teach the model that teammates are enemies. The APEX fine-tune stage is where `di` and `wo` are learned.

## Task 1: Record Dataset Paths And Audit Current APEX Data

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\config\datasets.yaml`
- Create: `E:\Programming\AI-Aimbot\training\scripts\audit_yolo_dataset.py`
- Create output: `E:\Programming\AI-Aimbot\training\reports\apex_audit.json`

- [ ] **Step 1: Create config directories**

Run:

```powershell
New-Item -ItemType Directory -Force `
  E:\Programming\AI-Aimbot\training\config,`
  E:\Programming\AI-Aimbot\training\scripts,`
  E:\Programming\AI-Aimbot\training\reports,`
  E:\Programming\AI-Aimbot\training\splits,`
  E:\Programming\AI-Aimbot\training\runs
```

Expected: directories exist.

- [ ] **Step 2: Add dataset path config**

Create `training/config/datasets.yaml`:

```yaml
apex:
  root: "E:/Programming/Cheat/dataset/APEX 精标等3个文件/APEX 精标/apex 3万敬大师精标 敌我"
  images: "E:/Programming/Cheat/dataset/APEX 精标等3个文件/APEX 精标/apex 3万敬大师精标 敌我/images"
  labels: "E:/Programming/Cheat/dataset/APEX 精标等3个文件/APEX 精标/apex 3万敬大师精标 敌我/labels"
  classes: ["di", "wo"]

humanoid:
  root: "E:/Programming/AI-Aimbot/training/humanoid"
  raw: "E:/Programming/AI-Aimbot/training/humanoid/raw"
  yolo: "E:/Programming/AI-Aimbot/training/humanoid/yolo"
  classes: ["person"]

runs:
  root: "E:/Programming/AI-Aimbot/training/runs"
```

- [ ] **Step 3: Write the audit script**

Create `training/scripts/audit_yolo_dataset.py`:

```python
from __future__ import annotations

import argparse
import json
from collections import Counter
from pathlib import Path

import cv2

IMAGE_EXTS = {".jpg", ".jpeg", ".png", ".bmp", ".webp"}


def read_label(path: Path) -> tuple[Counter, int, list[str]]:
    counts: Counter = Counter()
    bad_rows = 0
    errors: list[str] = []
    if not path.exists():
        return counts, bad_rows, [f"missing label: {path}"]
    for line_no, raw in enumerate(path.read_text(encoding="utf-8", errors="ignore").splitlines(), 1):
        line = raw.strip()
        if not line:
            continue
        parts = line.split()
        if len(parts) != 5:
            bad_rows += 1
            errors.append(f"{path}:{line_no}: expected 5 columns, got {len(parts)}")
            continue
        try:
            cls = int(float(parts[0]))
            vals = [float(v) for v in parts[1:]]
        except ValueError:
            bad_rows += 1
            errors.append(f"{path}:{line_no}: non-numeric row")
            continue
        if not all(0.0 <= v <= 1.0 for v in vals):
            bad_rows += 1
            errors.append(f"{path}:{line_no}: bbox values outside 0..1")
            continue
        counts[cls] += 1
    return counts, bad_rows, errors


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--images", required=True)
    parser.add_argument("--labels", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--sample-images", type=int, default=2000)
    args = parser.parse_args()

    image_dir = Path(args.images)
    label_dir = Path(args.labels)
    images = sorted(p for p in image_dir.rglob("*") if p.suffix.lower() in IMAGE_EXTS)
    labels = sorted(label_dir.rglob("*.txt"))
    label_stems = {p.stem for p in labels}

    class_counts: Counter = Counter()
    missing_labels: list[str] = []
    empty_labels = 0
    bad_rows = 0
    errors: list[str] = []
    image_sizes: Counter = Counter()

    for idx, image_path in enumerate(images):
        label_path = label_dir / f"{image_path.stem}.txt"
        if not label_path.exists():
            missing_labels.append(str(image_path))
            continue
        if label_path.stat().st_size == 0:
            empty_labels += 1
        counts, label_bad_rows, label_errors = read_label(label_path)
        class_counts.update(counts)
        bad_rows += label_bad_rows
        errors.extend(label_errors[:20])
        if idx < args.sample_images:
            image = cv2.imread(str(image_path))
            if image is not None:
                h, w = image.shape[:2]
                image_sizes[f"{w}x{h}"] += 1

    orphan_labels = [str(p) for p in labels if p.stem not in {img.stem for img in images}]
    report = {
        "images": len(images),
        "labels": len(labels),
        "missing_labels": len(missing_labels),
        "orphan_labels": len(orphan_labels),
        "empty_label_files": empty_labels,
        "bad_rows": bad_rows,
        "class_counts": dict(sorted(class_counts.items())),
        "sample_image_sizes": dict(image_sizes.most_common(20)),
        "examples": {
            "missing_labels": missing_labels[:20],
            "orphan_labels": orphan_labels[:20],
            "errors": errors[:20],
        },
    }
    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf-8")
    print(json.dumps(report, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
```

- [ ] **Step 4: Run audit**

Run:

```powershell
conda run -n py10 python E:\Programming\AI-Aimbot\training\scripts\audit_yolo_dataset.py `
  --images "E:\Programming\Cheat\dataset\APEX 精标等3个文件\APEX 精标\apex 3万敬大师精标 敌我\images" `
  --labels "E:\Programming\Cheat\dataset\APEX 精标等3个文件\APEX 精标\apex 3万敬大师精标 敌我\labels" `
  --out E:\Programming\AI-Aimbot\training\reports\apex_audit.json
```

Expected: report roughly matches the known local scan: about 29k images, class `0=di`, class `1=wo`, no bad rows.

- [ ] **Step 5: Commit**

```powershell
git add training/config/datasets.yaml training/scripts/audit_yolo_dataset.py training/reports/apex_audit.json
git commit -m "chore: add apex dataset audit"
```

## Task 2: Prepare Deterministic APEX Train/Val/Test Splits

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\scripts\prepare_apex_split.py`
- Create: `E:\Programming\AI-Aimbot\training\splits\apex_train.txt`
- Create: `E:\Programming\AI-Aimbot\training\splits\apex_val.txt`
- Create: `E:\Programming\AI-Aimbot\training\splits\apex_test.txt`
- Create: `E:\Programming\AI-Aimbot\training\config\apex_diwo.yaml`

- [ ] **Step 1: Write split script**

Create `training/scripts/prepare_apex_split.py`:

```python
from __future__ import annotations

import argparse
import random
from pathlib import Path

IMAGE_EXTS = {".jpg", ".jpeg", ".png", ".bmp", ".webp"}


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--images", required=True)
    parser.add_argument("--labels", required=True)
    parser.add_argument("--out-dir", required=True)
    parser.add_argument("--seed", type=int, default=20260529)
    parser.add_argument("--val", type=float, default=0.10)
    parser.add_argument("--test", type=float, default=0.05)
    args = parser.parse_args()

    image_dir = Path(args.images)
    label_dir = Path(args.labels)
    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    pairs = []
    for image_path in sorted(p for p in image_dir.rglob("*") if p.suffix.lower() in IMAGE_EXTS):
        label_path = label_dir / f"{image_path.stem}.txt"
        if label_path.exists():
            pairs.append(image_path.resolve())

    rng = random.Random(args.seed)
    rng.shuffle(pairs)
    test_n = int(len(pairs) * args.test)
    val_n = int(len(pairs) * args.val)
    test = pairs[:test_n]
    val = pairs[test_n : test_n + val_n]
    train = pairs[test_n + val_n :]

    for name, rows in [("train", train), ("val", val), ("test", test)]:
        (out_dir / f"apex_{name}.txt").write_text(
            "\n".join(p.as_posix() for p in rows) + "\n",
            encoding="utf-8",
        )
        print(f"{name}: {len(rows)}")


if __name__ == "__main__":
    main()
```

- [ ] **Step 2: Generate split files**

Run:

```powershell
conda run -n py10 python E:\Programming\AI-Aimbot\training\scripts\prepare_apex_split.py `
  --images "E:\Programming\Cheat\dataset\APEX 精标等3个文件\APEX 精标\apex 3万敬大师精标 敌我\images" `
  --labels "E:\Programming\Cheat\dataset\APEX 精标等3个文件\APEX 精标\apex 3万敬大师精标 敌我\labels" `
  --out-dir E:\Programming\AI-Aimbot\training\splits
```

Expected: `train + val + test` equals number of images with labels.

- [ ] **Step 3: Create YOLO config**

Create `training/config/apex_diwo.yaml`:

```yaml
path: E:/Programming/AI-Aimbot/training
train: E:/Programming/AI-Aimbot/training/splits/apex_train.txt
val: E:/Programming/AI-Aimbot/training/splits/apex_val.txt
test: E:/Programming/AI-Aimbot/training/splits/apex_test.txt
names:
  0: di
  1: wo
```

- [ ] **Step 4: Commit**

```powershell
git add training/scripts/prepare_apex_split.py training/splits training/config/apex_diwo.yaml
git commit -m "chore: prepare apex training splits"
```

## Task 3: Create RTX 5090 Training Environment

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\README.md`
- No source modification required.

- [ ] **Step 1: Create isolated conda environment**

Run with approval because it writes to the conda install outside the workspace:

```powershell
conda create -n aimbot-train python=3.11 -y
```

Expected: environment `aimbot-train` exists.

- [ ] **Step 2: Install PyTorch with CUDA 12.8 support**

Run:

```powershell
conda run -n aimbot-train python -m pip install --upgrade pip
conda run -n aimbot-train python -m pip install torch torchvision torchaudio --index-url https://download.pytorch.org/whl/cu128
```

Expected: install succeeds.

- [ ] **Step 3: Install training tools**

Run:

```powershell
conda run -n aimbot-train python -m pip install ultralytics opencv-python pyyaml tqdm fiftyone
```

Expected: install succeeds.

- [ ] **Step 4: Verify GPU support**

Run:

```powershell
conda run -n aimbot-train python -c "import torch; print(torch.__version__); print(torch.cuda.is_available()); print(torch.cuda.get_device_name(0)); print(torch.cuda.get_device_capability(0))"
```

Expected: CUDA available is `True`; device is RTX 5090; capability is `(12, 0)`.

- [ ] **Step 5: Document environment**

Add to `training/README.md`:

```markdown
# Training Workflow

Use `aimbot-train` for all model training. The older `py10` environment can run utility scripts, but its PyTorch build does not support RTX 5090 compute capability 12.0.

Primary image size: 640. Keep training `imgsz`, ONNX export size, TensorRT engine input, and C++ capture region aligned unless intentionally benchmarking 768 or 960.
```

- [ ] **Step 6: Commit**

```powershell
git add training/README.md
git commit -m "docs: document training environment"
```

## Task 4: Download Or Stage External Humanoid Datasets

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\humanoid\sources.md`
- Raw archives under: `E:\Programming\AI-Aimbot\training\humanoid\raw`

- [ ] **Step 1: Create source manifest**

Create `training/humanoid/sources.md`:

```markdown
# Humanoid Dataset Sources

Use the datasets in this priority order:

1. SynPlay: https://synplaydataset.github.io/
2. CrowdHuman: https://www.crowdhuman.org/
3. WiderPerson: https://fmi-data-index.github.io/wider_person.html
4. Open Images V7 subset only: https://storage.googleapis.com/openimages/web/download_v7.html

Do not download full Open Images. Cap the first Open Images experiment at 50k person/human images.
External datasets are converted to a single `person` class for intermediate pretraining only.
```

- [ ] **Step 2: Download manageable first wave**

Download these first:

```text
CrowdHuman train + val
WiderPerson train + val
SynPlay smallest available image/annotation pack first
```

Expected: raw data exists under `training/humanoid/raw`.

- [ ] **Step 3: Defer Open Images until after first benchmark**

Only use Open Images if baseline + CrowdHuman + WiderPerson + SynPlay is still unstable. This avoids spending time and disk on a noisy broad web dataset before proving benefit.

- [ ] **Step 4: Commit manifest only**

```powershell
git add training/humanoid/sources.md
git commit -m "docs: record humanoid dataset sources"
```

## Task 5: Normalize Humanoid Datasets To YOLO Person Format

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\scripts\prepare_humanoid_dataset.py`
- Create: `E:\Programming\AI-Aimbot\training\config\humanoid_person.yaml`
- Create output dirs:
  - `E:\Programming\AI-Aimbot\training\humanoid\yolo\images\train`
  - `E:\Programming\AI-Aimbot\training\humanoid\yolo\images\val`
  - `E:\Programming\AI-Aimbot\training\humanoid\yolo\labels\train`
  - `E:\Programming\AI-Aimbot\training\humanoid\yolo\labels\val`

- [ ] **Step 1: Write converter skeleton**

Create `training/scripts/prepare_humanoid_dataset.py` with these interfaces first:

```python
from __future__ import annotations

import argparse
import json
import shutil
from dataclasses import dataclass
from pathlib import Path

import cv2


@dataclass(frozen=True)
class Box:
    image_path: Path
    x1: float
    y1: float
    x2: float
    y2: float


def xyxy_to_yolo(box: Box, width: int, height: int) -> str | None:
    x1 = max(0.0, min(float(width), box.x1))
    y1 = max(0.0, min(float(height), box.y1))
    x2 = max(0.0, min(float(width), box.x2))
    y2 = max(0.0, min(float(height), box.y2))
    if x2 <= x1 or y2 <= y1:
        return None
    cx = ((x1 + x2) / 2.0) / width
    cy = ((y1 + y2) / 2.0) / height
    bw = (x2 - x1) / width
    bh = (y2 - y1) / height
    return f"0 {cx:.6f} {cy:.6f} {bw:.6f} {bh:.6f}"


def load_boxes(dataset: str, root: Path) -> list[Box]:
    if dataset == "crowdhuman":
        return load_crowdhuman(root)
    if dataset == "widerperson":
        return load_widerperson(root)
    if dataset == "synplay":
        return load_synplay(root)
    raise ValueError(f"unknown dataset: {dataset}")


def load_crowdhuman(root: Path) -> list[Box]:
    raise NotImplementedError("Inspect downloaded annotation format, then implement CrowdHuman adapter.")


def load_widerperson(root: Path) -> list[Box]:
    raise NotImplementedError("Inspect downloaded annotation format, then implement WiderPerson adapter.")


def load_synplay(root: Path) -> list[Box]:
    raise NotImplementedError("Inspect downloaded annotation format, then implement SynPlay adapter.")


def write_yolo_dataset(boxes: list[Box], out_root: Path, split: str) -> None:
    image_out = out_root / "images" / split
    label_out = out_root / "labels" / split
    image_out.mkdir(parents=True, exist_ok=True)
    label_out.mkdir(parents=True, exist_ok=True)

    by_image: dict[Path, list[Box]] = {}
    for box in boxes:
        by_image.setdefault(box.image_path, []).append(box)

    for index, (image_path, image_boxes) in enumerate(sorted(by_image.items())):
        image = cv2.imread(str(image_path))
        if image is None:
            continue
        height, width = image.shape[:2]
        stem = f"{image_path.stem}_{index:08d}"
        copied_image = image_out / f"{stem}{image_path.suffix.lower()}"
        shutil.copy2(image_path, copied_image)
        rows = []
        for box in image_boxes:
            row = xyxy_to_yolo(box, width, height)
            if row:
                rows.append(row)
        (label_out / f"{stem}.txt").write_text("\n".join(rows) + "\n", encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--dataset", choices=["crowdhuman", "widerperson", "synplay"], required=True)
    parser.add_argument("--root", required=True)
    parser.add_argument("--out-root", required=True)
    parser.add_argument("--split", choices=["train", "val"], required=True)
    args = parser.parse_args()

    boxes = load_boxes(args.dataset, Path(args.root))
    write_yolo_dataset(boxes, Path(args.out_root), args.split)
    print(json.dumps({"dataset": args.dataset, "split": args.split, "boxes": len(boxes)}, indent=2))


if __name__ == "__main__":
    main()
```

- [ ] **Step 2: Implement one adapter at a time after inspecting raw annotation files**

Run:

```powershell
Get-ChildItem -Recurse E:\Programming\AI-Aimbot\training\humanoid\raw | Select-Object -First 80 FullName
```

Expected: identify exact annotation formats before filling `load_crowdhuman`, `load_widerperson`, and `load_synplay`.

- [ ] **Step 3: Convert each dataset and audit output**

Run once adapters are implemented:

```powershell
conda run -n aimbot-train python E:\Programming\AI-Aimbot\training\scripts\prepare_humanoid_dataset.py --dataset crowdhuman --root E:\Programming\AI-Aimbot\training\humanoid\raw\CrowdHuman --out-root E:\Programming\AI-Aimbot\training\humanoid\yolo --split train
conda run -n aimbot-train python E:\Programming\AI-Aimbot\training\scripts\audit_yolo_dataset.py --images E:\Programming\AI-Aimbot\training\humanoid\yolo\images\train --labels E:\Programming\AI-Aimbot\training\humanoid\yolo\labels\train --out E:\Programming\AI-Aimbot\training\reports\humanoid_train_audit.json
```

Expected: one-class labels only, no malformed rows.

- [ ] **Step 4: Create YOLO config**

Create `training/config/humanoid_person.yaml`:

```yaml
path: E:/Programming/AI-Aimbot/training/humanoid/yolo
train: images/train
val: images/val
names:
  0: person
```

- [ ] **Step 5: Commit scripts and configs**

```powershell
git add training/scripts/prepare_humanoid_dataset.py training/config/humanoid_person.yaml training/reports/humanoid_train_audit.json
git commit -m "chore: normalize humanoid datasets"
```

## Task 6: Train Baseline APEX-Only Model

**Files:**
- Create/modify: `E:\Programming\AI-Aimbot\training\scripts\train_yolo11_stages.ps1`
- Output: `E:\Programming\AI-Aimbot\training\runs\apex_baseline_*`

- [ ] **Step 1: Add baseline command**

Create `training/scripts/train_yolo11_stages.ps1`:

```powershell
param(
  [int]$ImgSize = 640,
  [int]$Workers = 4
)

$ErrorActionPreference = "Stop"
$Root = "E:\Programming\AI-Aimbot"
$Model = "E:\Programming\Cheat\PIDaimbotDev\model\yolo11s.pt"
$Project = "$Root\training\runs"
$ApexData = "$Root\training\config\apex_diwo.yaml"
$HumanoidData = "$Root\training\config\humanoid_person.yaml"

conda run -n aimbot-train yolo detect train `
  model="$Model" `
  data="$ApexData" `
  imgsz=$ImgSize `
  epochs=5 `
  batch=-1 `
  device=0 `
  workers=$Workers `
  project="$Project" `
  name="apex_baseline_sanity_${ImgSize}" `
  exist_ok=True
```

- [ ] **Step 2: Run 5-epoch sanity baseline**

Run:

```powershell
E:\Programming\AI-Aimbot\training\scripts\train_yolo11_stages.ps1 -ImgSize 640
```

Expected: training starts, GPU is used, no dataloader path errors.

- [ ] **Step 3: Run full baseline only after sanity succeeds**

Change baseline epochs to `60` and run again with name `apex_baseline_640`.

Expected: finished run with `weights\best.pt`, metrics, PR curves, and validation predictions.

- [ ] **Step 4: Commit script**

```powershell
git add training/scripts/train_yolo11_stages.ps1
git commit -m "chore: add yolo11 staged training script"
```

## Task 7: Train Humanoid Intermediate Pretrain Then APEX Fine-Tune

**Files:**
- Modify: `E:\Programming\AI-Aimbot\training\scripts\train_yolo11_stages.ps1`
- Output:
  - `E:\Programming\AI-Aimbot\training\runs\humanoid_pretrain_640`
  - `E:\Programming\AI-Aimbot\training\runs\apex_from_humanoid_640`

- [ ] **Step 1: Add humanoid pretrain stage**

Append:

```powershell
conda run -n aimbot-train yolo detect train `
  model="$Model" `
  data="$HumanoidData" `
  imgsz=$ImgSize `
  epochs=40 `
  batch=-1 `
  device=0 `
  workers=$Workers `
  project="$Project" `
  name="humanoid_pretrain_${ImgSize}" `
  exist_ok=True
```

- [ ] **Step 2: Add APEX fine-tune from humanoid weights**

Append:

```powershell
$HumanoidBest = "$Project\humanoid_pretrain_${ImgSize}\weights\best.pt"

conda run -n aimbot-train yolo detect train `
  model="$HumanoidBest" `
  data="$ApexData" `
  imgsz=$ImgSize `
  epochs=80 `
  batch=-1 `
  device=0 `
  workers=$Workers `
  project="$Project" `
  name="apex_from_humanoid_${ImgSize}" `
  exist_ok=True
```

- [ ] **Step 3: Run staged training**

Run:

```powershell
E:\Programming\AI-Aimbot\training\scripts\train_yolo11_stages.ps1 -ImgSize 640
```

Expected: `apex_from_humanoid_640\weights\best.pt` exists.

- [ ] **Step 4: Compare baseline versus staged model**

Run:

```powershell
conda run -n aimbot-train yolo detect val model=E:\Programming\AI-Aimbot\training\runs\apex_baseline_640\weights\best.pt data=E:\Programming\AI-Aimbot\training\config\apex_diwo.yaml imgsz=640 device=0 project=E:\Programming\AI-Aimbot\training\runs name=val_apex_baseline_640 exist_ok=True
conda run -n aimbot-train yolo detect val model=E:\Programming\AI-Aimbot\training\runs\apex_from_humanoid_640\weights\best.pt data=E:\Programming\AI-Aimbot\training\config\apex_diwo.yaml imgsz=640 device=0 project=E:\Programming\AI-Aimbot\training\runs name=val_apex_from_humanoid_640 exist_ok=True
```

Expected: staged model has better recall/precision balance or visibly fewer missed/unstable boxes on validation predictions.

- [ ] **Step 5: Commit**

```powershell
git add training/scripts/train_yolo11_stages.ps1
git commit -m "chore: add humanoid pretrain stage"
```

## Task 8: Add Hard-Negative Refinement

**Files:**
- Create folder: `E:\Programming\AI-Aimbot\training\hard_negatives`
- Modify: `E:\Programming\AI-Aimbot\training\scripts\train_yolo11_stages.ps1`

- [ ] **Step 1: Collect failure images**

From validation predictions and live screenshots, collect examples of:

```text
false enemy boxes on teammates
weapon/skill UI mistaken as body
death boxes, menus, banners, damage numbers
empty frames with no target
partially hidden teammates
```

Place images and corrected labels under:

```text
training/hard_negatives/images/train
training/hard_negatives/labels/train
training/hard_negatives/images/val
training/hard_negatives/labels/val
```

Use empty `.txt` label files for true negative images.

- [ ] **Step 2: Add hard-negative data config**

Create `training/config/apex_hard_refine.yaml` after either copying or list-merging APEX plus hard-negative images:

```yaml
path: E:/Programming/AI-Aimbot/training
train:
  - E:/Programming/AI-Aimbot/training/splits/apex_train.txt
  - E:/Programming/AI-Aimbot/training/hard_negatives/images/train
val:
  - E:/Programming/AI-Aimbot/training/splits/apex_val.txt
  - E:/Programming/AI-Aimbot/training/hard_negatives/images/val
names:
  0: di
  1: wo
```

- [ ] **Step 3: Fine-tune low learning-rate hard-negative model**

Run:

```powershell
conda run -n aimbot-train yolo detect train `
  model=E:\Programming\AI-Aimbot\training\runs\apex_from_humanoid_640\weights\best.pt `
  data=E:\Programming\AI-Aimbot\training\config\apex_hard_refine.yaml `
  imgsz=640 `
  epochs=20 `
  lr0=0.001 `
  batch=-1 `
  device=0 `
  workers=4 `
  project=E:\Programming\AI-Aimbot\training\runs `
  name=apex_hard_refine_640 `
  exist_ok=True
```

Expected: fewer false positives in hard-negative validation images without large recall loss on `di`.

- [ ] **Step 4: Commit config**

```powershell
git add training/config/apex_hard_refine.yaml
git commit -m "chore: add hard-negative refinement config"
```

## Task 9: Export ONNX And Build TensorRT Engine

**Files:**
- Create: `E:\Programming\AI-Aimbot\training\scripts\export_yolo11_to_trt.ps1`
- Output:
  - `E:\Programming\AI-Aimbot\training\exports\apex_yolo11s_640.onnx`
  - `E:\Programming\AI-Aimbot\models\yolo11s.engine`

- [ ] **Step 1: Create export script**

Create `training/scripts/export_yolo11_to_trt.ps1`:

```powershell
param(
  [string]$Weights = "E:\Programming\AI-Aimbot\training\runs\apex_hard_refine_640\weights\best.pt",
  [int]$ImgSize = 640,
  [string]$EngineOut = "E:\Programming\AI-Aimbot\models\yolo11s.engine"
)

$ErrorActionPreference = "Stop"
$ExportDir = "E:\Programming\AI-Aimbot\training\exports"
New-Item -ItemType Directory -Force $ExportDir | Out-Null

conda run -n aimbot-train yolo export `
  model="$Weights" `
  format=onnx `
  imgsz=$ImgSize `
  opset=17 `
  simplify=True `
  dynamic=False

$Onnx = [System.IO.Path]::ChangeExtension($Weights, ".onnx")
$NamedOnnx = "$ExportDir\apex_yolo11s_${ImgSize}.onnx"
Copy-Item -Force $Onnx $NamedOnnx

& "D:\TensorRT-10.14.1.48.Windows.win10.cuda-13.0\TensorRT-10.14.1.48\bin\trtexec.exe" `
  --onnx="$NamedOnnx" `
  --saveEngine="$EngineOut" `
  --fp16 `
  --skipInference
```

- [ ] **Step 2: Export at runtime image size**

Run:

```powershell
E:\Programming\AI-Aimbot\training\scripts\export_yolo11_to_trt.ps1 -ImgSize 640
```

Expected: TensorRT engine builds on RTX 5090 and `models\yolo11s.engine` is replaced.

- [ ] **Step 3: Verify output layout**

Run C++ smoke test and confirm log:

```text
[TRT] Output: output0 type=FP32 dims=3 [1,6,8400]
```

Expected: channels are `4 + 2 classes = 6`, matching the current detector postprocess.

- [ ] **Step 4: Commit export script**

```powershell
git add training/scripts/export_yolo11_to_trt.ps1
git commit -m "chore: add yolo11 tensorRT export script"
```

## Task 10: Runtime Defaults And Smoke Test

**Files:**
- Modify: `E:\Programming\AI-Aimbot\cVersion\src\Config.h`
- Modify if present: `E:\Programming\AI-Aimbot\cVersion\build\aimbot_config.ini`
- Modify if present: `E:\Programming\AI-Aimbot\cVersion\build_codex\aimbot_config.ini`

- [ ] **Step 1: Set enemy-only default**

Change:

```cpp
int target_class_filter = -1;
```

to:

```cpp
int target_class_filter = 0;
```

Expected: fresh configs aim only at `di`.

- [ ] **Step 2: Update existing local config files**

Set:

```ini
target_class_filter=0
```

Expected: current runtime also uses enemy-only filtering.

- [ ] **Step 3: Build and test C++**

Run:

```powershell
cd E:\Programming\AI-Aimbot\cVersion
cmake --build build --config Release
.\build\ControlAlgorithmTests.exe
```

Expected: build succeeds and tests print `ControlAlgorithmTests passed`.

- [ ] **Step 4: Smoke test executable**

Run:

```powershell
E:\Programming\AI-Aimbot\cVersion\run.bat
```

Expected:

```text
Model: ../../models/yolo11s.engine
[TRT] Input : images ... [1,3,640,640]
[TRT] Output: output0 ... [1,6,8400]
Initialization Complete.
```

- [ ] **Step 5: Commit runtime default**

```powershell
git add cVersion/src/Config.h cVersion/build/aimbot_config.ini cVersion/build_codex/aimbot_config.ini
git commit -m "fix: target enemy class by default"
```

## Task 11: Acceptance Criteria

- [ ] APEX audit report shows valid labels and expected `di`/`wo` distribution.
- [ ] `aimbot-train` environment uses RTX 5090 with CUDA available.
- [ ] APEX-only baseline trains successfully.
- [ ] Humanoid-pretrained model trains successfully.
- [ ] Validation comparison is recorded under `training/runs`.
- [ ] Final model exports to ONNX with fixed `imgsz=640`.
- [ ] TensorRT engine builds successfully on RTX 5090.
- [ ] C++ app logs TensorRT output `[1,6,8400]`.
- [ ] Runtime `target_class_filter=0`.
- [ ] `ControlAlgorithmTests.exe` passes.
- [ ] Live smoke test launches without TensorRT engine compatibility errors.

## Notes

- Keep `imgsz=640` for the first full run because the C++ capture region and current runtime are already aligned to 640.
- Benchmark `imgsz=768` only after the 640 pipeline is stable. If using 768, export ONNX at 768 and rebuild the TensorRT engine at 768.
- Generic human pretraining is an experiment, not a guarantee. The baseline APEX-only run is required so we can prove whether the extra data actually improves the specific game task.
- False positives should be fixed with hard negatives and enemy/team class separation, not by raising confidence so high that true `di` targets disappear.

# Training Workflow

This folder contains the repeatable training pipeline for the C++ TensorRT runtime.

Use the `aimbot-train` conda environment for model training. The older `py10` environment can run simple utility scripts, but its PyTorch build does not support RTX 5090 compute capability 12.0.

Primary image size: `640`. Keep training `imgsz`, ONNX export size, TensorRT engine input, and the C++ capture region aligned unless intentionally benchmarking a larger model input such as `768`.

Recommended first pass:

```powershell
conda run -n aimbot-train python training/scripts/audit_yolo_dataset.py --images "E:\Programming\AI-Aimbot\training\apex_source\images" --labels "E:\Programming\AI-Aimbot\training\apex_source\labels" --out training/reports/apex_audit.json
conda run -n aimbot-train python training/scripts/prepare_apex_split.py --images "E:\Programming\AI-Aimbot\training\apex_source\images" --labels "E:\Programming\AI-Aimbot\training\apex_source\labels" --out-dir training/splits
powershell -ExecutionPolicy Bypass -File training/scripts/train_yolo11_stages.ps1 -Stage sanity -ImgSize 640
```

Class mapping:

```text
0 = di, enemy
1 = wo, self or teammate
```

External humanoid datasets are for intermediate one-class `person` pretraining only. Do not relabel generic people as `di`.

## APEX post-training experiments

External humanoid/person data is only used as intermediate initialization. It must not be mixed into the final APEX `di`/`wo` dataset because external class `0=person` would be interpreted as `0=di`.

Recommended order:

1. Evaluate `apex_baseline_640`.
2. Run `hpre_two_stage`.
3. Run `baseline_polish`.
4. Run `coco_two_stage` as the schedule control.
5. Run `hpre_direct` only if the first runs leave the freeze question unclear.

Prerequisites:

- `hpre_two_stage` requires `training/runs/humanoid_pretrain_640/weights/best.pt`.
- `baseline_polish` requires `training/runs/apex_baseline_640/weights/best.pt`.
- If these files do not exist, run or finish the baseline and humanoid pretrain stages first.

Operational baseline evaluation:

```powershell
conda run -n aimbot-train python training/scripts/evaluate_apex_operational.py --model training/runs/apex_baseline_640/weights/best.pt --data training/config/apex_diwo.yaml --out-json training/reports/apex_baseline_640_operational_val.json --out-csv training/reports/apex_baseline_640_operational_val.csv
conda run -n aimbot-train python training/scripts/compare_apex_candidates.py --baseline-run training/runs/apex_baseline_640 --candidate-runs training/runs/apex_baseline_640 --reports training/reports/apex_baseline_640_operational_val.json --out training/reports/apex_baseline_640_comparison.md
```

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

Candidate operational evaluation:

```powershell
conda run -n aimbot-train python training/scripts/evaluate_apex_operational.py --model training/runs/apex_ft/hpre_yolo11s_640_stage2/weights/best.pt --data training/config/apex_diwo.yaml --out-json training/reports/hpre_yolo11s_640_stage2_operational_val.json --out-csv training/reports/hpre_yolo11s_640_stage2_operational_val.csv
conda run -n aimbot-train python training/scripts/evaluate_apex_operational.py --model training/runs/apex_ft/apex_baseline_640_low_lr_polish/weights/best.pt --data training/config/apex_diwo.yaml --out-json training/reports/apex_baseline_640_low_lr_polish_operational_val.json --out-csv training/reports/apex_baseline_640_low_lr_polish_operational_val.csv
conda run -n aimbot-train python training/scripts/evaluate_apex_operational.py --model training/runs/apex_ft/coco_yolo11s_640_stage2/weights/best.pt --data training/config/apex_diwo.yaml --out-json training/reports/coco_yolo11s_640_stage2_operational_val.json --out-csv training/reports/coco_yolo11s_640_stage2_operational_val.csv
conda run -n aimbot-train python training/scripts/compare_apex_candidates.py `
  --baseline-run training/runs/apex_baseline_640 `
  --candidate-runs training/runs/apex_ft/apex_baseline_640_low_lr_polish training/runs/apex_ft/coco_yolo11s_640_stage2 training/runs/apex_ft/hpre_yolo11s_640_stage2 `
  --reports training/reports/apex_baseline_640_operational_val.json training/reports/apex_baseline_640_low_lr_polish_operational_val.json training/reports/coco_yolo11s_640_stage2_operational_val.json training/reports/hpre_yolo11s_640_stage2_operational_val.json `
  --out training/reports/apex_candidate_comparison.md
```

TensorBoard:

```powershell
tensorboard --logdir E:\Programming\AI-Aimbot\training\runs --host 127.0.0.1 --port 6006
```

Open: http://127.0.0.1:6006

Use Scalars/Time Series for `train/*`, `val/*`, `metrics/mAP50-95(B)`, `metrics/precision(B)`, `metrics/recall(B)`. The Graphs tab only shows the network structure and is not useful for training progress.

## Model selection rule

Current model selection is APEX-val only until a real-game generalization benchmark exists.

Do not deploy a model just because mAP is slightly higher. Deploy only if:

- `di` recall at the real deployment threshold improves.
- `wo -> di` does not get worse.
- FP per frame does not get worse.
- small-target recall improves or remains stable.
- exported TensorRT FP16 behavior matches PyTorch validation closely.

Current APEX-val candidates to test first:

1. `apex_baseline_640_low_lr_polish`
2. `coco_yolo11s_640_stage2`
3. `hpre_yolo11s_640_stage2`, only if it wins hard slices

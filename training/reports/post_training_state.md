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

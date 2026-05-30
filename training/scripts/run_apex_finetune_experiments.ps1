param(
  [ValidateSet("hpre_two_stage", "coco_two_stage", "hpre_direct", "baseline_polish", "all")]
  [string]$Experiment = "hpre_two_stage",

  [ValidateSet("stage1", "stage2", "direct", "polish", "all")]
  [string]$Stage = "all",

  [int]$ImgSize = 640,
  [int]$Batch = 32,
  [int]$Workers = 0,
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
$PlannedCommands = @()

function Assert-Exists($Path, $Description) {
  if (-not (Test-Path -LiteralPath $Path)) {
    throw "$Description not found: $Path"
  }
}

function Resolve-YoloExe() {
  if ($env:AIMBOT_TRAIN_YOLO -and (Test-Path -LiteralPath $env:AIMBOT_TRAIN_YOLO -PathType Leaf)) {
    return $env:AIMBOT_TRAIN_YOLO
  }

  $candidates = @(
    "$env:USERPROFILE\miniconda3\envs\aimbot-train\Scripts\yolo.exe",
    "C:\Users\Administrator\miniconda3\envs\aimbot-train\Scripts\yolo.exe"
  )

  foreach ($candidate in $candidates) {
    if (Test-Path -LiteralPath $candidate -PathType Leaf) {
      return $candidate
    }
  }

  throw "yolo.exe for aimbot-train was not found. Set AIMBOT_TRAIN_YOLO to the full yolo.exe path."
}

function Add-YoloTrainPlan($RunName, $ModelPath, $Epochs, $Patience, $ExtraArgs) {
  $YoloExe = Resolve-YoloExe
  $RunDir = "$Project\$RunName"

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
    "cache=False",
    "plots=False",
    "max_det=100"
  ) + $ExtraArgs

  $script:PlannedCommands += [pscustomobject]@{
    RunName = $RunName
    RunDir = $RunDir
    ModelPath = $ModelPath
    Epochs = $Epochs
    Patience = $Patience
    Args = $args
    CommandText = "$YoloExe $($args -join ' ')"
    YoloExe = $YoloExe
  }
}

function Invoke-PlannedCommands() {
  if ($PlannedCommands.Count -eq 0) {
    throw "No training commands were selected for Experiment '$Experiment' and Stage '$Stage'. Choose a valid experiment/stage combination before retrying."
  }

  Assert-Exists $ApexData "APEX data config"

  if ($DryRun) {
    foreach ($command in $PlannedCommands) {
      if (-not (Test-Path -LiteralPath $command.ModelPath)) {
        Write-Host "DryRun planned model path may be produced by an earlier stage: $($command.ModelPath)"
      }
      Write-Host $command.CommandText
    }
    return
  }

  foreach ($command in $PlannedCommands) {
    if (Test-Path -LiteralPath $command.RunDir -PathType Container) {
      throw "Run directory already exists: $($command.RunDir). Archive/delete it or choose a different run name before retrying."
    }
  }

  New-Item -ItemType Directory -Force -Path $Project | Out-Null

  foreach ($command in $PlannedCommands) {
    Assert-Exists $command.ModelPath "Model"
    Write-Host $command.CommandText
    & $command.YoloExe @($command.Args)
    if ($LASTEXITCODE -ne 0) {
      throw "YOLO train failed with exit code $LASTEXITCODE"
    }
  }
}

$Stage1Args = @(
  "val=False",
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

function Run-HpreTwoStage() {
  if ($Stage -eq "stage1" -or $Stage -eq "all") {
    Add-YoloTrainPlan "hpre_yolo11s_${ImgSize}_stage1" $HumanoidBest 12 8 $Stage1Args
  }

  if ($Stage -eq "stage2" -or $Stage -eq "all") {
    $Stage1Last = "$Project\hpre_yolo11s_${ImgSize}_stage1\weights\last.pt"
    Add-YoloTrainPlan "hpre_yolo11s_${ImgSize}_stage2" $Stage1Last 70 18 $Stage2Args
  }
}

function Run-CocoTwoStage() {
  if ($Stage -eq "stage1" -or $Stage -eq "all") {
    Add-YoloTrainPlan "coco_yolo11s_${ImgSize}_stage1" $BaseYolo11s 12 8 $Stage1Args
  }

  if ($Stage -eq "stage2" -or $Stage -eq "all") {
    $Stage1Last = "$Project\coco_yolo11s_${ImgSize}_stage1\weights\last.pt"
    Add-YoloTrainPlan "coco_yolo11s_${ImgSize}_stage2" $Stage1Last 70 18 $Stage2Args
  }
}

function Run-HpreDirect() {
  if ($Stage -eq "direct" -or $Stage -eq "all") {
    Add-YoloTrainPlan "hpre_yolo11s_${ImgSize}_direct" $HumanoidBest 80 20 $DirectArgs
  }
}

function Run-BaselinePolish() {
  if ($Stage -eq "polish" -or $Stage -eq "all") {
    Add-YoloTrainPlan "apex_baseline_${ImgSize}_low_lr_polish" $ApexBaselineBest 30 10 $PolishArgs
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

Invoke-PlannedCommands

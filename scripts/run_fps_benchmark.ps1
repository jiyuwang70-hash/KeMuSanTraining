[CmdletBinding()]
param(
    [string]$UnrealEditor,
    [string]$ProjectFile,
    [string]$Scenario = 'full_mix',
    [int]$Seed = 20260823,
    [int]$CsvFrames = 2400,
    [double]$WarmupSeconds = 20.0,
    [double]$MinSampleSeconds = 12.0,
    [int]$TimeoutSeconds = 300
)

$ErrorActionPreference = 'Stop'
$ScriptProjectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if (-not $ProjectFile) { $ProjectFile = Join-Path $ScriptProjectRoot 'KeMuSanTraining.uproject' }
$ProjectFile = (Resolve-Path -LiteralPath $ProjectFile).Path
$ProjectRoot = Split-Path -Parent $ProjectFile

if (-not $UnrealEditor) {
    if ($env:UE_ROOT -and (Test-Path -LiteralPath (Join-Path $env:UE_ROOT 'Engine\Binaries\Win64\UnrealEditor.exe'))) {
        $UnrealEditor = Join-Path $env:UE_ROOT 'Engine\Binaries\Win64\UnrealEditor.exe'
    } elseif (Test-Path -LiteralPath 'D:\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe') {
        $UnrealEditor = 'D:\UE_5.7\Engine\Binaries\Win64\UnrealEditor.exe'
    } else {
        throw 'UnrealEditor.exe not found. Set UE_ROOT or pass -UnrealEditor.'
    }
}

$runId = [guid]::NewGuid().ToString('N')
$outDir = Join-Path $ProjectRoot "Saved\Automation\FpsBenchmark-$runId"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$csvName = "KeMuSanFps_$runId.csv"
$csvDir = Join-Path $ProjectRoot 'Saved\Profiling\CSV'
New-Item -ItemType Directory -Force -Path $csvDir | Out-Null
$logPath = Join-Path $outDir 'fps.log'
$dllPath = Join-Path $ProjectRoot 'Binaries\Win64\UnrealEditor-KeMuSanTraining.dll'
$dllHash = (Get-FileHash -LiteralPath $dllPath -Algorithm SHA256).Hash

# 在游戏 Tick 阶段通过 ExecCmds 启动 CSVProfile，避开极早期 Init 路径
$execCmds = "viewmode lit,showflag.Game 1,showflag.Materials 1,showflag.Lighting 1,csv.ForceExit 0,CSVProfile STARTFILE=$csvName,CSVProfile FRAMES=$CsvFrames"
$arguments = @(
    ('"' + $ProjectFile + '"'),
    '/Engine/Maps/Entry',
    '-game',
    '-autotest',
    '-no-auto-shot',
    '-Unattended',
    '-NoSplash',
    '-WINDOWED',
    '-ResX=1280',
    '-ResY=720',
    "-traffic-scenario=$Scenario",
    "-traffic-seed=$Seed",
    '-ExitAfterCsvProfiling',
    ('-AbsLog="' + $logPath + '"'),
    ('-ExecCmds="' + $execCmds + '"')
)

Write-Host "[FPS] Starting benchmark (scenario=$Scenario seed=$Seed frames=$CsvFrames warmup=${WarmupSeconds}s)..."
$proc = $null
try {
    $proc = Start-Process -FilePath $UnrealEditor -ArgumentList $arguments -WorkingDirectory $ProjectRoot -WindowStyle Hidden -PassThru
    $null = $proc.Handle
    if (-not $proc.WaitForExit($TimeoutSeconds * 1000)) {
        throw "FPS benchmark timed out after $TimeoutSeconds s; inspect $logPath"
    }
    $proc.WaitForExit()
    Start-Sleep -Milliseconds 500

    $csvFile = Get-ChildItem -Path $csvDir -Filter "*$runId*.csv" -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $csvFile) {
        $csvFile = Get-ChildItem -Path (Join-Path $ProjectRoot 'Saved') -Recurse -Filter "*$runId*.csv" -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    }
    if (-not $csvFile) {
        throw "No CSV output produced for run $runId; inspect $logPath"
    }

    $lines = Get-Content -LiteralPath $csvFile.FullName -Encoding UTF8
    if ($lines.Count -lt 50) { throw "CSV too short ($($lines.Count) lines): $($csvFile.FullName)" }
    $header = $lines[0] -split ','
    $frameTimeIdx = [Array]::IndexOf($header, 'FrameTime')
    if ($frameTimeIdx -lt 0) {
        throw "FrameTime column not found in CSV header: $($lines[0])"
    }

    # 丢弃首帧初始化数据，并按墙钟预热 WarmupSeconds 秒
    $warmupAccumSec = 0.0
    $samplesMs = New-Object System.Collections.Generic.List[double]
    $sampleWallSec = 0.0
    $skippedInit = $false
    for ($i = 1; $i -lt $lines.Count; $i++) {
        $line = $lines[$i].Trim()
        if (-not $line) { continue }
        $cols = $line -split ','
        if ($cols.Count -le $frameTimeIdx) { continue }
        $ms = 0.0
        if (-not [double]::TryParse($cols[$frameTimeIdx], [System.Globalization.NumberStyles]::Float, [System.Globalization.CultureInfo]::InvariantCulture, [ref]$ms)) {
            continue
        }
        if ($ms -le 0.0 -or $ms -gt 10000.0) { continue }
        if (-not $skippedInit) { $skippedInit = $true; continue }
        if ($warmupAccumSec -lt $WarmupSeconds) {
            $warmupAccumSec += ($ms / 1000.0)
            continue
        }
        $samplesMs.Add($ms)
        $sampleWallSec += ($ms / 1000.0)
    }

    if ($samplesMs.Count -lt 60 -or $sampleWallSec -lt $MinSampleSeconds) {
        throw "Insufficient post-warmup sample: frames=$($samplesMs.Count), wall=${sampleWallSec}s (need >= $MinSampleSeconds s). CSV: $($csvFile.FullName)"
    }

    $sorted = $samplesMs.ToArray()
    [Array]::Sort($sorted)
    $avgFps = $samplesMs.Count / $sampleWallSec
    $avgMs = ($sampleWallSec * 1000.0) / $samplesMs.Count
    $p50Ms = $sorted[[int]([math]::Floor($sorted.Length * 0.50))]
    $p95Ms = $sorted[[int]([math]::Min($sorted.Length - 1, [math]::Floor($sorted.Length * 0.95)))]

    $result = [ordered]@{
        status              = 'PASS'
        scenario            = $Scenario
        seed                = $Seed
        resolution          = '1280x720'
        auto_screenshots    = $false
        mirrors             = 3
        dll_sha256          = $dllHash
        csv_path            = $csvFile.FullName
        log_path            = $logPath
        warmup_wall_seconds = [math]::Round($warmupAccumSec, 3)
        sample_frames       = $samplesMs.Count
        sample_wall_seconds = [math]::Round($sampleWallSec, 3)
        average_fps         = [math]::Round($avgFps, 3)
        average_frame_ms    = [math]::Round($avgMs, 3)
        p50_frame_ms        = [math]::Round($p50Ms, 3)
        p95_frame_ms        = [math]::Round($p95Ms, 3)
        captured_at_utc     = (Get-Date).ToUniversalTime().ToString('o')
    }
    $jsonOut = Join-Path $outDir 'fps_result.json'
    $result | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $jsonOut -Encoding UTF8
    $result | ConvertTo-Json -Depth 4 | Write-Host
    Write-Host "[FPS] Saved: $jsonOut"
    exit 0
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
} finally {
    if ($proc -and -not $proc.HasExited) {
        Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    }
}

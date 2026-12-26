[CmdletBinding()]
param(
    [string]$UnrealEditor,
    [string]$ProjectFile,
    [ValidateRange(1, 600)][int]$TimeoutSeconds = 180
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
$outDir = Join-Path $ProjectRoot "Saved\Automation\DummyInjury-$runId"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$logPath = Join-Path $outDir 'dummy-injury-test.log'

$arguments = @(
    ('"' + $ProjectFile + '"'),
    '/Engine/Maps/Entry',
    '-game',
    '-test-dummy-injury',
    '-traffic-scenario=empty',
    ('-dummy-injury-dir="' + $outDir + '"'),
    '-Unattended',
    '-NoSplash',
    '-WINDOWED',
    '-ResX=1280',
    '-ResY=720',
    ('-AbsLog="' + $logPath + '"'),
    '-ExecCmds="viewmode lit,showflag.Game 1,showflag.Materials 1,showflag.Lighting 1"'
)

Write-Host "[DummyInjury] Starting; out=$outDir"
$proc = $null
try {
    $proc = Start-Process -FilePath $UnrealEditor -ArgumentList $arguments -WorkingDirectory $ProjectRoot -PassThru
    $null = $proc.Handle
    if (-not $proc.WaitForExit($TimeoutSeconds * 1000)) {
        throw "Timed out after $TimeoutSeconds s; inspect $logPath"
    }
    $proc.WaitForExit()
    $exitCode = $proc.ExitCode
    $logText = if (Test-Path -LiteralPath $logPath) { Get-Content -LiteralPath $logPath -Raw -Encoding UTF8 } else { '' }
    Select-String -LiteralPath $logPath -Pattern 'KeMuSanDummyTest|KeMuSanInjury' | ForEach-Object { Write-Host $_.Line }
    if ($exitCode -ne 0) { throw "Process exited with code $exitCode; inspect $logPath" }

    $requiredMarkers = @(
        '\[KeMuSanDummyTest\] i_key_hud_cycle PASS',
        '\[KeMuSanDummyTest\] unbelted_hard_brake_whiplash PASS',
        '\[KeMuSanDummyTest\] belted_crash_baseline PASS',
        '\[KeMuSanDummyTest\] f1_resets_all_sensors PASS',
        '\[KeMuSanDummyTest\] unbelted_crash_severity PASS',
        '\[KeMuSanDummyTest\] pedestrian_sensor_impact PASS',
        '\[KeMuSanDummyTest\] a1_bus_dummy_and_cockpit_hide PASS',
        '\[KeMuSanDummyTest\] complete PASS failures=0'
    )
    foreach ($m in $requiredMarkers) {
        if ($logText -notmatch $m) { throw "Required PASS marker missing ($m); inspect $logPath" }
    }
    if ($logText -match '\[KeMuSanDummyTest\].*\bFAIL\b') { throw "Found FAIL marker in log; inspect $logPath" }

    $expectedShots = @(
        'injury-unbelted-brake.png',
        'injury-unbelted-crash-panel.png',
        'injury-pedestrian-hit.png',
        'injury-a1-bus-dummy.png'
    )
    foreach ($s in $expectedShots) {
        $p = Join-Path $outDir $s
        if (-not (Test-Path -LiteralPath $p -PathType Leaf)) { throw "Missing screenshot: $p" }
        $len = (Get-Item -LiteralPath $p).Length
        if ($len -lt 10240) { throw "Screenshot too small ($len bytes): $p" }
        Write-Host "[DummyInjury] Shot: $p ($len bytes)"
    }
    Write-Host "[DummyInjury] PASS: $outDir"
    exit 0
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
} finally {
    if ($proc -and -not $proc.HasExited) {
        Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    }
}

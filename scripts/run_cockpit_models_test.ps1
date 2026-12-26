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
$outDir = Join-Path $ProjectRoot "Saved\Automation\CockpitModels-$runId"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$logPath = Join-Path $outDir 'cockpit-test.log'

$arguments = @(
    ('"' + $ProjectFile + '"'),
    '/Engine/Maps/Entry',
    '-game',
    '-verify-cockpit-models',
    '-traffic-scenario=empty',
    ('-cockpit-screenshot-dir="' + $outDir + '"'),
    '-Unattended',
    '-NoSplash',
    '-WINDOWED',
    '-ResX=1280',
    '-ResY=720',
    ('-AbsLog="' + $logPath + '"'),
    '-ExecCmds="viewmode lit,showflag.Game 1,showflag.Materials 1,showflag.Lighting 1"'
)

Write-Host "[CockpitModels] Starting; out=$outDir"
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
    Select-String -LiteralPath $logPath -Pattern 'KeMuSanCockpitTest|KeMuSanModel' | ForEach-Object { Write-Host $_.Line }
    if ($exitCode -ne 0) { throw "Process exited with code $exitCode; inspect $logPath" }
    if ($logText -notmatch '\[KeMuSanCockpitTest\] complete PASS failures=0') { throw "Required PASS marker missing; inspect $logPath" }

    $expectedShots = @(
        'cockpit-vw-jetta.png', 'cockpit-kia-forte.png', 'light-test-vw-knob.png', 'light-test-kia-stalk.png',
        'light-test-a1-rocker.png', 'light-test-mil-blackout.png',
        'cockpit-b2-truck.png', 'exterior-b2-truck.png',
        'cockpit-a1-bus.png', 'exterior-a1-bus.png',
        'cockpit-mil-mengshi.png', 'exterior-mil-mengshi.png', 'exterior-mil-tactruck.png'
    )
    foreach ($s in $expectedShots) {
        $p = Join-Path $outDir $s
        if (-not (Test-Path -LiteralPath $p -PathType Leaf)) { throw "Missing screenshot: $p" }
        Write-Host "[CockpitModels] Shot: $p ($((Get-Item -LiteralPath $p).Length) bytes)"
    }
    Write-Host "[CockpitModels] PASS: $outDir"
    exit 0
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
} finally {
    if ($proc -and -not $proc.HasExited) {
        Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    }
}

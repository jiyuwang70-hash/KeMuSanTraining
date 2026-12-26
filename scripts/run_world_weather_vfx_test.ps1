[CmdletBinding()]
param(
    [string]$UnrealEditor,
    [string]$ProjectFile,
    [ValidateRange(1, 600)][int]$TimeoutSeconds = 120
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
$outDir = Join-Path $ProjectRoot "Saved\Automation\WorldWeatherVfx-$runId"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$logPath = Join-Path $outDir 'world-test.log'

$arguments = @(
    ('"' + $ProjectFile + '"'),
    '/Engine/Maps/Entry',
    '-game',
    '-verify-world-weather-vfx',
    '-traffic-scenario=empty',
    ('-world-screenshot-dir="' + $outDir + '"'),
    '-Unattended',
    '-NoSplash',
    '-WINDOWED',
    '-ResX=1280',
    '-ResY=720',
    ('-AbsLog="' + $logPath + '"'),
    '-ExecCmds="viewmode lit,showflag.Game 1,showflag.Materials 1,showflag.Lighting 1"'
)

Write-Host "[WorldWeatherVfx] Starting; out=$outDir"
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
    Select-String -LiteralPath $logPath -Pattern 'KeMuSanWorldTest|KeMuSanWeather|KeMuSanVfx' | ForEach-Object { Write-Host $_.Line }
    if ($exitCode -ne 0) { throw "Process exited with code $exitCode; inspect $logPath" }
    if ($logText -notmatch '\[KeMuSanWorldTest\] complete PASS failures=0') { throw "Required PASS marker missing; inspect $logPath" }

    $expectedShots = @('world-panorama.png', 'realistic-actors.png', 'weather-rainy.png', 'weather-snowy.png', 'weather-foggy.png', 'explosion-impact.png')
    foreach ($s in $expectedShots) {
        $p = Join-Path $outDir $s
        if (-not (Test-Path -LiteralPath $p -PathType Leaf)) { throw "Missing screenshot: $p" }
        Write-Host "[WorldWeatherVfx] Shot: $p ($((Get-Item -LiteralPath $p).Length) bytes)"
    }
    Write-Host "[WorldWeatherVfx] PASS: $outDir"
    exit 0
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
} finally {
    if ($proc -and -not $proc.HasExited) {
        Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    }
}

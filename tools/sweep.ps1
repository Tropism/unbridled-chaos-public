# Opens every scene the program has (each kind of fractal's places, and the scenes its notes
# show) in a window, one after another, for a few seconds each, and says which did not stay up.
#
# It is for trying the program on graphics other than the ones it is written on, above all the
# slow ones built into a processor. Windows stops a graphics driver that one lot of drawing keeps
# busy for two seconds, and the program with it: a picture that is too heavy for the graphics it
# finds itself on shows here, and nowhere in the tests, which draw to files on whatever graphics
# the PC is best at. Run it before a release, on every graphics adapter the PC has:
#
#   powershell -ExecutionPolicy Bypass -File tools\sweep.ps1 -Adapter AMD
#
# -Adapter is part of an adapter's name, as for the program's own --adapter (none: the one the
# program would pick). -Seconds is how long each scene is left open (8). -Only keeps the scenes
# whose path has that text in it ("buddhabrot", say). -Exe and -Out say which copy of the program
# and where the logs go (build\Release\UnbridledChaos.exe, and build\sweep).
#
# The program is started with --time-frames, which has it wait for the graphics after every
# frame: that is how the log comes to say how long the heaviest frame kept them busy, for kinds
# of picture that draw a whole frame at once. -Untimed leaves that out, and the program then
# runs exactly as it does for anybody (run it both ways before a release).
#
# The windows open behind whatever is in front and never take the keyboard. With 350 scenes it
# takes most of an hour. A fault is: a window that closed with an error or crashed, one whose
# graphics driver stopped, anything the program logged as a warning or an error, and any lot of
# drawing that kept the graphics busy for more than a second (half of what Windows allows).
# Those times count whatever else was using the graphics just then: run it on a quiet PC.
param(
    [string]$Adapter = '',
    [double]$Seconds = 8,
    [string]$Only = '',
    [string]$Exe = '',
    [string]$Out = '',
    [switch]$Untimed
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root 'build\Release\UnbridledChaos.exe' }
if (-not $Out) { $Out = Join-Path $root 'build\sweep' }
if (-not (Test-Path $Exe)) { throw "There is no program at $Exe. Build it first." }
$Exe = (Resolve-Path $Exe).Path
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
# (What these three were is put back at the end: a terminal this was run in must not be left
# building and testing on another adapter.)
$were = @{}
foreach ($name in 'UC_PRETEND', 'UC_TESTS', 'UC_ADAPTER') { $were[$name] = [Environment]::GetEnvironmentVariable($name) }
foreach ($name in 'UC_PRETEND', 'UC_TESTS') { Remove-Item "Env:$name" -ErrorAction SilentlyContinue }
if ($Adapter) { $env:UC_ADAPTER = $Adapter } else { Remove-Item Env:UC_ADAPTER -ErrorAction SilentlyContinue }

# The scenes lie beside the program in a packed copy, and in the project's own folders otherwise.
$beside = Join-Path (Split-Path -Parent $Exe) 'shaders\modules'
$modules = if (Test-Path $beside) { $beside } else { Join-Path $root 'src\modules' }
$scenes = @(Get-ChildItem $modules -Recurse -Filter *.json |
    Where-Object { $_.Directory.Name -in 'places', 'notes' -and $_.Directory.Parent.Name -notlike '_*' } |
    Where-Object { -not $Only -or $_.FullName -like "*$Only*" } | Sort-Object FullName)
if (-not $scenes) { throw "No scenes were found under $modules." }

$faults = @(); $kept = 0; $busiest = 0.0; $busiestScene = ''; $graphics = ''
$clock = [Diagnostics.Stopwatch]::StartNew()
$n = 0
try {
foreach ($scene in $scenes) {
    $n++
    $what = $scene.FullName.Substring($modules.Length + 1)
    $log = Join-Path $Out ('scene-{0:D4}.log' -f $n)
    Remove-Item $log -ErrorAction SilentlyContinue
    $arguments = @('--background', '--run-seconds', "$Seconds", '--scene', "`"$($scene.FullName)`"", '--data', "`"$(Join-Path $Out 'data')`"",
        '--log', "`"$log`"")
    if (-not $Untimed) { $arguments += '--time-frames' }
    $process = Start-Process -FilePath $Exe -ArgumentList $arguments -PassThru
    $null = $process.Handle
    try { $process.PriorityClass = 'BelowNormal' } catch {}
    $hung = -not $process.WaitForExit([int](1000 * ($Seconds + 60)))
    if ($hung) { $process.Kill(); $process.WaitForExit() }
    $lines = if (Test-Path $log) { @(Get-Content $log) } else { @() }
    # (A program whose graphics driver stopped starts itself again, and that copy runs on for what
    # was left of its time, writing to the same log: it is waited for, and stopped if it stays.)
    if ($lines -match 'starting again from') {
        $again = @(Get-CimInstance Win32_Process -Filter "ParentProcessId = $($process.Id)" -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -eq (Split-Path -Leaf $Exe) })
        foreach ($copy in $again) {
            $running = Get-Process -Id $copy.ProcessId -ErrorAction SilentlyContinue
            if ($running -and -not $running.WaitForExit([int](1000 * ($Seconds + 30)))) { $running.Kill(); $running.WaitForExit() }
        }
        if (-not $again) { Start-Sleep -Seconds 2 }
        $lines = @(Get-Content $log)
    }
    if (-not $graphics) { $graphics = ($lines | Where-Object { $_ -match 'graphics: .*feature level' } | Select-Object -First 1) -replace '^\[[^\]]*\]\s+\w+\s+', '' }
    $said = @($lines | Where-Object { $_ -match '^\[[\s\d.]+\] (warn|ERROR)\b' })
    $busy = 0.0
    foreach ($line in $lines) { if ($line -match 'kept the graphics busy (?:was|for) ([\d.]+) s') { $busy = [Math]::Max($busy, [double]$Matches[1]) } }
    if ($busy -gt $busiest) { $busiest = $busy; $busiestScene = $what }
    $wrong = @()
    if ($hung) { $wrong += 'did not close when its time was up' }
    elseif ($process.ExitCode -ne 0) { $wrong += ('closed with exit code {0} (0x{0:X8})' -f $process.ExitCode) }
    if (-not $lines) { $wrong += 'wrote no log' }
    elseif (-not ($lines -match '\bexit \d')) { $wrong += 'ended without closing (a crash)' }
    if ($lines -match 'graphics driver (has )?stopped') { $wrong += 'the graphics driver stopped' }
    if ($busy -gt 1.0) { $wrong += "one lot of drawing kept the graphics busy for $busy s" }
    if ($said) { $wrong += (($said | Select-Object -First 2 | ForEach-Object { ($_ -replace '^\[[^\]]*\]\s+', '') }) -join ' | ') }
    if ($wrong) { $faults += "${what}: " + ($wrong -join '; ') } else { $kept++ }
    if ($n % 25 -eq 0) { "  $n of $($scenes.Count) scenes, $($faults.Count) faults so far ($([int]$clock.Elapsed.TotalMinutes) min)" }
}
} finally {
    foreach ($name in $were.Keys) { [Environment]::SetEnvironmentVariable($name, $were[$name]) }
}
"$graphics"
"opened $($scenes.Count) scenes for $Seconds s each in $([int]$clock.Elapsed.TotalMinutes) min: $kept stayed up without a fault"
if ($busiest -gt 0.0) { "the longest that one lot of drawing kept the graphics busy: $busiest s ($busiestScene)" }
if ($faults) {
    "FAULTS ($($faults.Count)):"
    $faults
    exit 1
}
'no faults'

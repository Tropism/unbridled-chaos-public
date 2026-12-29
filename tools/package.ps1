# Makes the zip that is given to people: the program and everything it reads while it runs, in
# one folder that works wherever it is put. Then tries it, by unpacking the zip into a
# folder with no source tree anywhere above it, drawing every one of the program's places
# from there and opening its window. (That finds a file the program reads and the zip
# lacks, so long as some place or the opening window reads it. It cannot find what another
# PC lacks: it runs on this one.)
#
# Run through the build script, which builds first:   .\build.ps1 -Package
#
# With UC_TESTS=quick in the environment (the machines that build the program on GitHub, which
# have no graphics card) the trial is a lighter one: scenes are drawn as many at a time as there
# are processors, a minute each at most, taking each kind of fractal's in turn, for about five
# minutes. A scene still being drawn at a minute, with no complaint in its log, is no fault
# there (the Buddhabrot takes longer than that on any processor); a kind whose first two
# were like that is not tried further.
#
#   <Out>\UnbridledChaos-<version>\        the folder as it will be unpacked
#   <Out>\UnbridledChaos-<version>.zip     the zip
#
# The version is read from src\core\include\core\Version.h.
param(
    [Parameter(Mandatory)][string]$Root,   # the project folder
    [Parameter(Mandatory)][string]$Exe,    # the built UnbridledChaos.exe
    [Parameter(Mandatory)][string]$Out     # where the folder and the zip go
)
$ErrorActionPreference = 'Stop'

$versionFile = Join-Path $Root 'src\core\include\core\Version.h'
if ((Get-Content $versionFile -Raw) -notmatch '#define\s+UC_VERSION\s+"([^"]+)"') { throw "No UC_VERSION in $versionFile." }
$version = $Matches[1]
$name = "UnbridledChaos-$version"
$folder = Join-Path $Out $name
$zip = Join-Path $Out "$name.zip"

New-Item -ItemType Directory -Force $Out | Out-Null
if (Test-Path $folder) { Remove-Item -Recurse -Force $folder }
if (Test-Path $zip) { Remove-Item -Force $zip }
New-Item -ItemType Directory -Force $folder | Out-Null

Copy-Item $Exe (Join-Path $folder 'UnbridledChaos.exe')

# What the program reads while it runs, under the names it has in src: every shader, each
# module's places (with their small pictures) and notes, and the shell's notes. The program
# looks for all of it in a folder called "shaders" beside itself (core/Paths.cpp).
# Modules whose folder begins with "_" are not in the program, so their files are left out.
$src = Join-Path $Root 'src'
$files = Get-ChildItem $src -Recurse -File | Where-Object {
    $relative = $_.FullName.Substring($src.Length + 1)
    if ($relative -match '^modules\\_') { return $false }
    # (Named kinds only, so that a stray file left in one of those folders is not given out.)
    ($_.Extension -in '.hlsl', '.hlsli') -or
    (($_.Extension -in '.json', '.png', '.md') -and
        (($relative -match '^modules\\[^\\]+\\(places|notes)\\') -or ($relative -match '^shell\\notes\\')))
}
foreach ($file in $files) {
    $to = Join-Path (Join-Path $folder 'shaders') $file.FullName.Substring($src.Length + 1)
    New-Item -ItemType Directory -Force (Split-Path $to) | Out-Null
    Copy-Item $file.FullName $to
}

# The page a newcomer reads first, and the licences when the project has them.
$readme = (Get-Content (Join-Path $Root 'tools\package-readme.txt') -Raw).Replace('{VERSION}', $version).Replace('{UNDERLINE}', '=' * "Unbridled Chaos $version".Length)
[IO.File]::WriteAllText((Join-Path $folder 'Read me first.txt'), $readme.Replace("`r`n", "`n").Replace("`n", "`r`n"))
$lacking = @()
foreach ($extra in 'LICENSE', 'THIRD-PARTY-NOTICES.md') {
    $from = Join-Path $Root $extra
    if (Test-Path $from) { Copy-Item $from (Join-Path $folder $extra) } else { $lacking += $extra }
}

# (The files themselves, not the folder: Windows' "Extract All" makes a folder named after the
# zip, and a folder inside the zip as well would put the program two folders down.)
Compress-Archive -Path (Join-Path $folder '*') -DestinationPath $zip -CompressionLevel Optimal
$count = (Get-ChildItem $folder -Recurse -File).Count
Write-Host ("Packed {0} files into {1} ({2:N1} MB)" -f $count, $zip, ((Get-Item $zip).Length / 1MB))

# ---- The trial: the zip, unpacked where there is no source tree, must run by itself. ----
$trial = Join-Path ([IO.Path]::GetTempPath()) ("uc-package-check-" + [Guid]::NewGuid().ToString('N').Substring(0, 8))
$started = @()
try {
    $unpacked = Join-Path $trial $name
    Expand-Archive -Path $zip -DestinationPath $unpacked
    $program = Join-Path $unpacked 'UnbridledChaos.exe'
    for ($above = $trial; $above; $above = Split-Path $above) {
        if (Test-Path (Join-Path $above 'src\kit')) { throw "The trial folder $trial has a source tree above it ($above): the check would prove nothing." }
    }
    $faults = @()
    # What a run left behind: its exit code, and any line of its log that is a warning or an error.
    $judge = {
        param($what, $process, [string]$log, [string]$made)
        $said = if (Test-Path $log) { @(Get-Content $log | Where-Object { $_ -match '^\[[\s\d.]+\] (warn|ERROR)\b' }) } else { @('no log was written') }
        if ($process.ExitCode -ne 0 -or -not (Test-Path $made) -or $said) {
            "${what}: exit code $($process.ExitCode)" + $(if (-not (Test-Path $made)) { ', no picture' }) + $(if ($said) { '; ' + (($said | Select-Object -First 3) -join ' | ') })
        }
    }
    # Every scene the program was packed with (each kind of fractal's places, and the scenes its
    # notes show), drawn small, eight at a time, each given three minutes at most.
    # (Quick, where there is no graphics card: UC_TESTS=quick with UC_ADAPTER=software, as for the tests.)
    $quick = $env:UC_TESTS -eq 'quick' -and $env:UC_ADAPTER -eq 'software'
    $atOnce = if ($quick) { [Math]::Min(8, [Math]::Max(1, [int]$env:NUMBER_OF_PROCESSORS)) } else { 8 }
    # The kinds that two processor cores cannot draw in a minute without a graphics card (tried:
    # these five on this PC held to two cores, the sandpiles alone on GitHub's machine). For
    # these, and only these, the quick way lets "still being drawn" stand in for "drawn".
    $slowKinds = 'bifurcation', 'buddhabrot', 'frost', 'reaction', 'sandpiles'
    $longest = if ($quick) { 60 } else { 180 }
    $scenes = @(Get-ChildItem (Join-Path $unpacked 'shaders\modules') -Recurse -Filter *.json | Where-Object { $_.Directory.Name -in 'places', 'notes' })
    if ($quick) {
        # Each kind's first, then each kind's second, and so on: whenever the time is up, every
        # kind has had as many turns as any other.
        $turn = @{}
        $scenes = @($scenes | Sort-Object { $_.Directory.Parent.Name }, { $_.Directory.Name -ne 'places' }, Name | ForEach-Object {
                $kind = $_.Directory.Parent.Name
                $turn[$kind] = 1 + [int]$turn[$kind]
                [pscustomobject]@{ Scene = $_; Turn = $turn[$kind] }
            } | Sort-Object Turn, { $_.Scene.Directory.Parent.Name } | ForEach-Object Scene)
    }
    $drawn = @{}       # kind of fractal -> how many of its scenes were drawn
    $slow = @{}        # kind of fractal -> how many were still being drawn at a minute, and stopped
    $tooSlow = 0
    $notTried = 0
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $modules = @(Get-ChildItem (Join-Path $unpacked 'shaders\modules') -Directory)
    foreach ($module in $modules) {
        if (-not (Test-Path (Join-Path $module.FullName 'places\*.json'))) { $faults += "$($module.Name): no places were packed" }
    }
    $waiting = [Collections.Generic.Queue[object]]::new()
    $number = 0
    foreach ($scene in $scenes) { $number++; $waiting.Enqueue([pscustomobject]@{ Scene = $scene; Stem = Join-Path $trial ("scene-{0:D4}" -f $number) }) }
    $going = @()
    while ($waiting.Count -gt 0 -or $going.Count -gt 0) {
        while ($going.Count -lt $atOnce -and $waiting.Count -gt 0) {
            $job = $waiting.Dequeue()
            # (Quick, and the five minutes are up: only a kind with nothing drawn yet still gets a turn.)
            $kind = $job.Scene.Directory.Parent.Name
            if ($quick -and $clock.Elapsed.TotalSeconds -gt 300 -and ($drawn[$kind] -or $slow[$kind])) { $notTried++; continue }
            # (And a kind that is plainly too slow for this machine is not given a third minute.)
            if ($quick -and -not $drawn[$kind] -and [int]$slow[$kind] -ge 2) { $notTried++; continue }
            $arguments = @('--render', "`"$($job.Scene.FullName)`"", '--out', "`"$($job.Stem).png`"", '--size', '320x180', '--log', "`"$($job.Stem).log`"")
            $process = Start-Process -FilePath $program -ArgumentList $arguments -PassThru -WindowStyle Hidden
            $null = $process.Handle   # (without this Windows PowerShell forgets the exit code)
            $started += $process
            $going += [pscustomobject]@{ Job = $job; Process = $process; Began = Get-Date }
        }
        Start-Sleep -Milliseconds 40
        $still = @()
        foreach ($run in $going) {
            $what = $run.Job.Scene.FullName.Substring($unpacked.Length + 1)
            if ($run.Process.HasExited) {
                $fault = & $judge $what $run.Process "$($run.Job.Stem).log" "$($run.Job.Stem).png"
                if ($fault) { $faults += $fault } else { $drawn[$run.Job.Scene.Directory.Parent.Name] = 1 + [int]$drawn[$run.Job.Scene.Directory.Parent.Name] }
            } elseif (((Get-Date) - $run.Began).TotalSeconds -gt $longest) {
                $run.Process.Kill()
                if (-not $quick) {
                    $faults += "${what}: still not drawn after three minutes"
                } else {
                    # Slow is no fault here, but a complaint in its log is.
                    $said = if (Test-Path "$($run.Job.Stem).log") { @(Get-Content "$($run.Job.Stem).log" | Where-Object { $_ -match '^\[[\s\d.]+\] (warn|ERROR)\b' }) } else { @('no log was written') }
                    if ($said) { $faults += "${what}: stopped at a minute; " + (($said | Select-Object -First 3) -join ' | ') }
                    $tooSlow++
                    $slow[$run.Job.Scene.Directory.Parent.Name] = 1 + [int]$slow[$run.Job.Scene.Directory.Parent.Name]
                }
            } else {
                $still += $run
            }
        }
        $going = $still
    }
    if ($quick) {
        foreach ($module in $modules) {
            if (-not $drawn[$module.Name] -and -not $slow[$module.Name]) { $faults += "$($module.Name): not one of its scenes was tried" }
            elseif (-not $drawn[$module.Name] -and $module.Name -notin $slowKinds) { $faults += "$($module.Name): not one of its scenes was drawn in a minute, and it is not a kind known to be that slow (it hangs, or it is to be added to the slow kinds in package.ps1)" }
        }
    }
    # The window itself, behind everything else and for a few seconds, with its notes and places read.
    $shot = Join-Path $trial 'window.png'
    $windowLog = Join-Path $trial 'window.log'
    $arguments = @('--background', '--run-seconds', '4', '--panels', 'always', '--data', "`"$(Join-Path $trial 'data')`"", '--screenshot', "`"$shot`"", '--log', "`"$windowLog`"")
    $process = Start-Process -FilePath $program -ArgumentList $arguments -PassThru -WindowStyle Hidden
    $null = $process.Handle
    $started += $process
    if (-not $process.WaitForExit(120000)) {
        $process.Kill()
        $faults += 'the window: still open after two minutes'
    } else {
        $fault = & $judge 'the window' $process $windowLog $shot
        if ($fault) { $faults += $fault }
        # Every notes page that was packed must have been read.
        $pages = @(Get-ChildItem (Join-Path $unpacked 'shaders') -Recurse -Filter *.md | Where-Object { $_.Directory.Name -eq 'notes' }).Count
        $read = Select-String -Path $windowLog -Pattern 'notes: (\d+) pages' | Select-Object -First 1
        if (-not $read) { $faults += 'the window: its log does not say how many notes pages it read' }
        elseif ([int]$read.Matches[0].Groups[1].Value -ne $pages) { $faults += "the window: read $($read.Matches[0].Groups[1].Value) notes pages where $pages were packed" }
    }
    if ($faults) { throw ("The packed program does not stand alone:`n  " + ($faults -join "`n  ")) }
    if ($quick) {
        $all = [int]($drawn.Values | Measure-Object -Sum).Sum
        $never = @($modules | Where-Object { -not $drawn[$_.Name] } | ForEach-Object Name)
        $each = if ($never) { "at least one of each kind of fractal but " + ($never -join ', ') + ", which this machine is too slow for" } else { "at least one of each of its $($modules.Count) kinds of fractal" }
        Write-Host ("Checked, the quick way (UC_TESTS=quick, UC_ADAPTER=software), in {0:N0} s: unpacked into $trial, the program drew $all of its $($scenes.Count) scenes, $each ($tooSlow were still being drawn at a minute and stopped, $notTried were not tried), read its $pages notes pages and opened its window." -f $clock.Elapsed.TotalSeconds)
    } else {
        Write-Host "Checked: unpacked into $trial, the program drew all $($scenes.Count) of its scenes ($($modules.Count) kinds of fractal), read its $pages notes pages and opened its window."
    }
} finally {
    foreach ($process in $started) { if (-not $process.HasExited) { try { $process.Kill() } catch {} } }
    if (Test-Path $trial) { Remove-Item -Recurse -Force $trial -ErrorAction SilentlyContinue }
}
if ($lacking) {
    Write-Host ''
    Write-Warning ("THIS ZIP IS NOT FOR GIVING OUT: the project has no " + ($lacking -join ' and no ') + ", so the zip does not carry all its licences.")
}

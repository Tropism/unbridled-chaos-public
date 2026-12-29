# Makes the zip that is given to people: the program and everything it reads while it runs, in
# one folder that works wherever it is put. Then tries it, by unpacking the zip into a
# folder with no source tree anywhere above it, drawing every one of the program's places
# from there and opening its window. (That finds a file the program reads and the zip
# lacks, so long as some place or the opening window reads it. It cannot find what another
# PC lacks: it runs on this one.)
#
# Run through the build script, which builds first:   .\build.ps1 -Package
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
    $scenes = Get-ChildItem (Join-Path $unpacked 'shaders\modules') -Recurse -Filter *.json | Where-Object { $_.Directory.Name -in 'places', 'notes' }
    $modules = @(Get-ChildItem (Join-Path $unpacked 'shaders\modules') -Directory)
    foreach ($module in $modules) {
        if (-not (Test-Path (Join-Path $module.FullName 'places\*.json'))) { $faults += "$($module.Name): no places were packed" }
    }
    $waiting = [Collections.Generic.Queue[object]]::new()
    $number = 0
    foreach ($scene in $scenes) { $number++; $waiting.Enqueue([pscustomobject]@{ Scene = $scene; Stem = Join-Path $trial ("scene-{0:D4}" -f $number) }) }
    $going = @()
    while ($waiting.Count -gt 0 -or $going.Count -gt 0) {
        while ($going.Count -lt 8 -and $waiting.Count -gt 0) {
            $job = $waiting.Dequeue()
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
                if ($fault) { $faults += $fault }
            } elseif (((Get-Date) - $run.Began).TotalSeconds -gt 180) {
                $run.Process.Kill()
                $faults += "${what}: still not drawn after three minutes"
            } else {
                $still += $run
            }
        }
        $going = $still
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
    Write-Host "Checked: unpacked into $trial, the program drew all $($scenes.Count) of its scenes ($($modules.Count) kinds of fractal), read its $pages notes pages and opened its window."
} finally {
    foreach ($process in $started) { if (-not $process.HasExited) { try { $process.Kill() } catch {} } }
    if (Test-Path $trial) { Remove-Item -Recurse -Force $trial -ErrorAction SilentlyContinue }
}
if ($lacking) {
    Write-Host ''
    Write-Warning ("THIS ZIP IS NOT FOR GIVING OUT: the project has no " + ($lacking -join ' and no ') + ", so the zip does not carry all its licences.")
}

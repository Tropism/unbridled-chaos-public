# Builds UnbridledChaos.exe with the installed Visual Studio (Build Tools) and CMake.
#   .\build.ps1                 Release build -> build\Release\UnbridledChaos.exe
#   .\build.ps1 -Config Debug   Debug build
#   .\build.ps1 -Test           build, then run the tests
#   .\build.ps1 -Run            build, then start the app
#   .\build.ps1 -Format         tidy the layout of src\ and tests\ with clang-format first
#   .\build.ps1 -UpdateReference  build, then replace the saved pictures in tests\reference with new ones
#   .\build.ps1 -Clean          delete the build folder first
#   .\build.ps1 -AppOnly        build the program alone, without the tests (what "Build and run.cmd" does)
#   .\build.ps1 -Package        build, then make the zip that is given to people, and check that it runs
#                               by itself (tools\package.ps1) -> build\package\UnbridledChaos-<version>.zip
#   .\build.ps1 -Dir build-dev  build into another folder (say, while the app runs from build\)
# The build uses at most 8 threads at below-normal priority, so other work on the PC comes first.
param(
    [ValidateSet('Release', 'Debug')][string]$Config = 'Release',
    [switch]$Test,
    [switch]$Run,
    [switch]$Format,
    [switch]$UpdateReference,
    [switch]$Clean,
    [switch]$AppOnly,
    [switch]$Package,
    [string]$Dir = 'build'
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
# Whatever stops the script is said in a line a newcomer can read (and act on: BUILDING.md goes
# by these words), with where it happened for whoever needs that.
trap {
    Write-Host ''
    Write-Host $_.Exception.Message -ForegroundColor Red
    Write-Host ("({0}, line {1})" -f (Split-Path -Leaf $_.InvocationInfo.ScriptName), $_.InvocationInfo.ScriptLineNumber) -ForegroundColor DarkGray
    exit 1
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) { throw 'vswhere.exe not found: install Visual Studio Build Tools with the C++ workload.' }
# A Visual Studio (or its Build Tools) with the C++ tools: 2022 preferred, then 2019, then 2026.
$vs = $null
foreach ($v in @(@{ Major = 17; Generator = 'Visual Studio 17 2022' }, @{ Major = 16; Generator = 'Visual Studio 16 2019' }, @{ Major = 18; Generator = 'Visual Studio 18 2026' })) {
    $range = "[$($v.Major).0,$($v.Major + 1).0)"
    $vs = & $vswhere -latest -products * -version $range -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vs) {
        $generator = $v.Generator
        $name = & $vswhere -latest -products * -version $range -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property displayName
        Write-Host "Using $name ($generator)"
        break
    }
}
if (-not $vs) { throw 'No Visual Studio 2019, 2022 or 2026 with the C++ tools was found: install the Build Tools.' }

$cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
if (-not (Test-Path $cmake)) {
    $found = Get-Command cmake -ErrorAction SilentlyContinue
    if (-not $found) { throw 'CMake not found (neither bundled with Visual Studio nor on PATH).' }
    $cmake = $found.Source
}
$ctest = Join-Path (Split-Path $cmake) 'ctest.exe'

if ($Format) {
    $clangFormat = Get-Command clang-format -ErrorAction SilentlyContinue
    $clangFormat = if ($clangFormat) { $clangFormat.Source } else { Join-Path $env:ProgramFiles 'LLVM\bin\clang-format.exe' }
    if (-not (Test-Path $clangFormat)) { throw 'clang-format not found: install LLVM (winget install LLVM.LLVM).' }
    $files = Get-ChildItem (Join-Path $root 'src'), (Join-Path $root 'tests') -Recurse -File -Include *.cpp, *.h | ForEach-Object FullName
    & $clangFormat -i --style=file $files
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    Write-Host "Formatted $($files.Count) files"
}

if ($AppOnly -and ($Test -or $UpdateReference -or $Package)) { throw '-AppOnly builds the program alone: it does not go with -Test, -UpdateReference or -Package.' }
$build = Join-Path $root $Dir
if ($Clean -and (Test-Path $build)) {
    # Only a folder CMake has built into is deleted, so a mistyped -Dir cannot take the sources with it.
    if (-not (Test-Path (Join-Path $build 'CMakeCache.txt'))) { throw "-Clean: $build is not a build folder (it has no CMakeCache.txt), so it was left alone." }
    Remove-Item -Recurse -Force $build
}

# Below-normal priority is inherited by the compilers this script starts; it is put back afterwards.
$me = Get-Process -Id $PID
$priorityBefore = $me.PriorityClass
$me.PriorityClass = 'BelowNormal'
try {
    # A build folder made when the project was somewhere else (it was moved, or renamed) remembers
    # the old place and cannot be built in: what CMake wrote there is set aside, and it starts afresh.
    $cache = Join-Path $build 'CMakeCache.txt'
    if (Test-Path -LiteralPath $cache) {
        $madeFor = (Select-String -LiteralPath $cache -Pattern '^CMAKE_HOME_DIRECTORY:INTERNAL=(.*)$' | Select-Object -First 1).Matches.Groups[1].Value
        if ($madeFor -and ([IO.Path]::GetFullPath($madeFor).TrimEnd('\') -ne [IO.Path]::GetFullPath($root).TrimEnd('\'))) {
            Write-Host "The project has moved since it was last built (from $madeFor): starting the build afresh."
            Remove-Item -LiteralPath $cache -Force
            $made = Join-Path $build 'CMakeFiles'
            if (Test-Path -LiteralPath $made) { Remove-Item -LiteralPath $made -Recurse -Force }
        }
    }
    # A warning in the project's own code stops the build, except for someone who only wants
    # the program (-AppOnly): a compiler newer than any this was written with may warn of
    # something new, and that is not their problem.
    $strict = if ($AppOnly) { 'OFF' } else { 'ON' }
    $asBuilt = ''
    if (Test-Path -LiteralPath $cache) {
        $line = Select-String -LiteralPath $cache -Pattern '^UC_WARNINGS_AS_ERRORS:BOOL=(.*)$' | Select-Object -First 1
        if ($line) { $asBuilt = $line.Matches[0].Groups[1].Value }
    }
    if (-not (Test-Path -LiteralPath $cache)) {
        & $cmake -S $root -B $build -G $generator -A x64 "-DUC_WARNINGS_AS_ERRORS=$strict"
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    } elseif ($asBuilt -ne $strict) {
        & $cmake -S $root -B $build "-DUC_WARNINGS_AS_ERRORS=$strict"
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    # Two projects at a time, four compilers each (UC_COMPILE_JOBS in CMakeLists.txt): 8 threads.
    # /nr:false: no build workers are kept or reused, so none left by another build (at normal priority) joins in.
    if ($AppOnly) {
        & $cmake --build $build --config $Config --target UnbridledChaos -- /m:2 /nr:false /nologo /v:minimal
    } else {
        & $cmake --build $build --config $Config -- /m:2 /nr:false /nologo /v:minimal
    }
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    if ($UpdateReference) {
        & $cmake "-DUC_EXE=$(Join-Path $build "$Config\UnbridledChaos.exe")" "-DUC_REFERENCE=$(Join-Path $root 'tests\reference')" "-DUC_OUT=$(Join-Path $build 'reference-out')" -DUC_UPDATE=1 -P (Join-Path $root 'tools\check_reference.cmake')
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    if ($Test) {
        if ($env:UC_ADAPTER) {
            # The saved pictures are one make of graphics card's, and another's differ in the last
            # digit: with the graphics chosen by hand, that comparison is left out.
            Write-Host "UC_ADAPTER is set ($($env:UC_ADAPTER)): the 'pictures' test, which compares with pictures saved from other graphics, is left out."
            if ($env:UC_TESTS -eq 'quick' -and $env:UC_ADAPTER -eq 'software') {
                $over = @(Select-String -Path (Join-Path $root 'tests\*.cpp') -Pattern 'if \(leftToAGraphicsCard\(\)\) return;').Count
                Write-Host "UC_TESTS is set (quick): the $over unit tests that take minutes without a graphics card pass themselves over. They are NOT run."
            }
            & $ctest --test-dir $build -C $Config --output-on-failure -j 8 -E '^pictures$'
        } else {
            if ($env:UC_TESTS) { Write-Host "UC_TESTS is set ($($env:UC_TESTS)) but UC_ADAPTER is not 'software': it changes nothing, and every test runs." }
            & $ctest --test-dir $build -C $Config --output-on-failure -j 8
        }
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    if ($Package) {
        if ($Config -ne 'Release') { throw '-Package makes the zip from a Release build.' }
        & (Join-Path $root 'tools\package.ps1') -Root $root -Exe (Join-Path $build "$Config\UnbridledChaos.exe") -Out (Join-Path $build 'package')
    }
} finally {
    $me.PriorityClass = $priorityBefore
}

$exe = Join-Path $build "$Config\UnbridledChaos.exe"
Write-Host "Built $exe"
if ($Run) { & $exe }

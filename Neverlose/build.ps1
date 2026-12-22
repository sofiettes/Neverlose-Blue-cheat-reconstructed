param(
    [string]$BuildDirectory = (Join-Path $PSScriptRoot 'build\smoke-x86'),
    [ValidateSet('Auto','Visual Studio 17 2022','Visual Studio 18 2026')]
    [string]$Generator = 'Auto',
    [ValidateSet('Release','Debug')][string]$Configuration = 'Release',
    [ValidateSet('Smoke','Extended','Full')][string]$Scope = 'Smoke'
)
$ErrorActionPreference = 'Stop'
# CTest resolves its JUnit path after entering --test-dir. Keep caller-relative
# BuildDirectory semantics, then use an absolute path for both tools/output.
$BuildDirectory = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildDirectory)
$taskVswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$taskInstallations = @()
if (Test-Path -LiteralPath $taskVswhere) {
    $taskInstallations = @(& $taskVswhere -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -format json | ConvertFrom-Json)
    $taskInstallations = @($taskInstallations | Where-Object {
        ([version]$_.installationVersion).Major -in @(17,18)
    } | Sort-Object { [version]$_.installationVersion } -Descending)
}
if ($Generator -eq 'Auto') {
    if (-not $taskInstallations.Count) { throw 'Visual Studio 2022/2026 C++ x86 tools not found. Install the desktop C++ workload or select an installed generator explicitly.' }
    $taskMajor = ([version]$taskInstallations[0].installationVersion).Major
    $Generator = if ($taskMajor -eq 18) { 'Visual Studio 18 2026' } else { 'Visual Studio 17 2022' }
}
$taskExpectedMajor = if ($Generator -eq 'Visual Studio 18 2026') { 18 } else { 17 }
$taskInstallation = $taskInstallations | Where-Object { ([version]$_.installationVersion).Major -eq $taskExpectedMajor } | Select-Object -First 1
$taskCmake = $null
if ($taskInstallation) {
    $taskBundled = Join-Path $taskInstallation.installationPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
    if (Test-Path -LiteralPath $taskBundled) { $taskCmake = $taskBundled }
}
if (-not $taskCmake) {
    $taskCommand = Get-Command cmake.exe -ErrorAction SilentlyContinue
    if ($taskCommand) { $taskCmake = $taskCommand.Source }
}
if (-not $taskCmake) { throw 'CMake not found. Install CMake or the Visual Studio CMake component.' }
$taskCtest = Join-Path (Split-Path -Parent $taskCmake) 'ctest.exe'
if (-not (Test-Path -LiteralPath $taskCtest)) { throw 'CTest not found beside CMake.' }
$taskFull = if ($Scope -eq 'Full') { 'ON' } else { 'OFF' }
$taskExtended = if ($Scope -eq 'Smoke') { 'OFF' } else { 'ON' }
Write-Host "Configuring $Scope with $Generator in $BuildDirectory"
& $taskCmake -S $PSScriptRoot -B $BuildDirectory -G $Generator -A Win32 -DBUILD_TESTING=ON "-DFC_BUILD_FULL_CORE=$taskFull" "-DFC_BUILD_EXTENDED_RESEARCH=$taskExtended"
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed. Use a fresh -BuildDirectory when changing generators.' }
if ($Scope -eq 'Smoke') {
    & $taskCmake --build $BuildDirectory --config $Configuration --parallel 3 --target fc_smoke
} else {
    & $taskCmake --build $BuildDirectory --config $Configuration --parallel 3
}
if ($LASTEXITCODE -ne 0) { throw 'Source build failed' }
$taskTestArguments = @('--test-dir', $BuildDirectory, '-C', $Configuration, '--output-on-failure', '--no-tests=error', '--output-junit', (Join-Path $BuildDirectory 'tests.xml'))
if ($Scope -eq 'Smoke') { $taskTestArguments += @('-L','^smoke$') }
& $taskCtest @taskTestArguments
if ($LASTEXITCODE -ne 0) { throw 'CTest failed' }

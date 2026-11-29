param(
    [Parameter(Mandatory = $true)][string]$BuildDirectory,
    [Parameter(Mandatory = $true)][string]$ScdPath,
    [ValidateRange(1, 30)][int]$Rounds = 10,
    [ValidatePattern('^[A-Za-z0-9_-]+$')][string]$OutputName = 't110-baseline',
    [string]$BaselineDirectory
)

# Reuses the frozen T10 native workflow. Explicit local input; no screenshots.
$ErrorActionPreference = 'Stop'
$build = (Resolve-Path -LiteralPath $BuildDirectory).Path
$source = (Resolve-Path -LiteralPath $ScdPath).Path
$output = Join-Path $build $OutputName
if (Test-Path -LiteralPath $output) { throw 'Choose a new output name; preserve previous evidence.' }
New-Item -ItemType Directory -Path $output | Out-Null
$programs = @(@{ Label = 'current'; Directory = $build })
if ($BaselineDirectory) {
    $programs += @{ Label = 'baseline'; Directory = (Resolve-Path -LiteralPath $BaselineDirectory).Path }
}
foreach ($program in $programs) {
    $program.Executable = Join-Path $program.Directory 'bin/MainWindowBaselineTest.exe'
    $program.Hash = (Get-FileHash -LiteralPath $program.Executable -Algorithm SHA256).Hash
    $program.Output = Join-Path $output $program.Label
    New-Item -ItemType Directory -Path $program.Output | Out-Null
}
$variables = @('PATH','QT_QPA_PLATFORM','QT_QPA_PLATFORM_PLUGIN_PATH','IEC61850_LOCAL_SCL',
    'IEC61850_T100_IED','IEC61850_T100_OUTPUT','IEC61850_T100_SCREENSHOT','IEC61850_T101_EVIDENCE')
$original = @{}
foreach ($name in $variables) { $original[$name] = [Environment]::GetEnvironmentVariable($name, 'Process') }
$digest = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
try {
    $env:QT_QPA_PLATFORM = 'windows'
    $env:IEC61850_LOCAL_SCL = $source
    $env:IEC61850_T100_IED = 'PL2201A'
    $env:IEC61850_T100_SCREENSHOT = ''
    $env:IEC61850_T101_EVIDENCE = ''
    for ($round = 1; $round -le $Rounds; ++$round) {
        $ordered = if ($round % 2 -eq 0) { @($programs | Sort-Object Label) } else { $programs }
        foreach ($program in $ordered) {
            $bin = Join-Path $program.Directory 'bin'
            $env:PATH = $bin + ';C:\Windows\System32;C:\Windows'
            $env:QT_QPA_PLATFORM_PLUGIN_PATH = Join-Path $bin 'platforms'
            $prefix = Join-Path $program.Output ('Scd-{0:d2}' -f $round)
            $env:IEC61850_T100_OUTPUT = $prefix + '.json'
            $start = [Diagnostics.ProcessStartInfo]::new()
            $start.FileName = $program.Executable
            $start.UseShellExecute = $false
            $start.CreateNoWindow = $true
            # This GUI regression explicitly requires an exposed QWidget. Keep
            # the native window's normal behavior; CreateNoWindow hides only a console.
            foreach ($argument in @('SclTask10Baseline','-o',($prefix + '.log,txt'))) { $start.ArgumentList.Add($argument) }
            $process = [Diagnostics.Process]::Start($start)
            try {
                $timer = [Diagnostics.Stopwatch]::StartNew()
                while (-not $process.WaitForExit(1000)) {
                    if ($timer.Elapsed.TotalSeconds -gt 180) {
                        $process.Kill()
                        $process.WaitForExit(5000) | Out-Null
                        throw "Native baseline timed out; preserve $prefix.log"
                    }
                }
                if ($process.ExitCode -ne 0) { throw "Native baseline failed: $prefix.log" }
            }
            finally { $process.Dispose() }
            Write-Output ('Task11 {0} {1}/{2}' -f $program.Label,$round,$Rounds)
        }
    }
    if ($digest -ne (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash) { throw 'Source changed.' }
    foreach ($program in $programs) {
        if ($program.Hash -ne (Get-FileHash -LiteralPath $program.Executable -Algorithm SHA256).Hash) { throw 'Program changed.' }
    }
    @{ sourceSha256=$digest; rounds=$Rounds; platform='windows'; screenshots=$false;
       programs=@($programs | ForEach-Object { @{label=$_.Label; sha256=$_.Hash} }) } |
        ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $output 'manifest.json') -Encoding utf8NoBOM
}
finally {
    foreach ($name in $variables) { [Environment]::SetEnvironmentVariable($name,$original[$name],'Process') }
}

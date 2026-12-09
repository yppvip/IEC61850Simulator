param(
    [Parameter(Mandatory)][string]$LibrarySource,
    [Parameter(Mandatory)][string]$LibraryBuild,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$UcrtBin = 'D:/msys64/ucrt64/bin'
)

$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $LibrarySource).Path
$build = (Resolve-Path -LiteralPath $LibraryBuild).Path
$ucrt = (Resolve-Path -LiteralPath $UcrtBin).Path
if (Test-Path -LiteralPath $OutputDirectory) {
    throw 'Choose a new output directory to preserve prior evidence.'
}
$output = (New-Item -ItemType Directory -Path $OutputDirectory).FullName

$oldPath = $env:PATH
$oldTemp = $env:TEMP
$oldTmp = $env:TMP
try {
    $env:PATH = "$ucrt;$oldPath"
    $env:TEMP = $output
    $env:TMP = $output
    $includes = @('src/iec61850/inc', 'src/mms/inc', 'src/common/inc', 'src/logging', 'hal/inc') |
        ForEach-Object { '-I' + (Join-Path $source $_) }
    $exe = Join-Path $output 'ModelReadProbe.exe'
    & (Join-Path $ucrt 'gcc.exe') -std=c11 -Wall -Wextra @includes (Join-Path $PSScriptRoot 'ModelReadProbe.c') `
        (Join-Path $build 'src/libiec61850.a') (Join-Path $build 'hal/libhal.a') `
        -lws2_32 -liphlpapi -lbcrypt -o $exe 2>&1 | Tee-Object -FilePath (Join-Path $output 'compile.log')
    if ($LASTEXITCODE) { throw 'Probe compilation or linking failed.' }

    & (Join-Path $ucrt 'objdump.exe') -p $exe | Select-String 'DLL Name' |
        Set-Content -LiteralPath (Join-Path $output 'pe-imports.log') -Encoding utf8NoBOM
    if ($LASTEXITCODE) { throw 'PE import inspection failed.' }

    $env:PATH = "$output;$env:SystemRoot\System32;$env:SystemRoot"
    $start = [Diagnostics.ProcessStartInfo]::new($exe)
    $start.WorkingDirectory = $output
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $process = [Diagnostics.Process]::Start($start)
    try {
        $stdout = $process.StandardOutput.ReadToEndAsync()
        $stderr = $process.StandardError.ReadToEndAsync()
        $timedOut = -not $process.WaitForExit(15000)
        if ($timedOut) {
            $process.Kill()
            $process.WaitForExit()
        }
        $stdout.GetAwaiter().GetResult() | Tee-Object -FilePath (Join-Path $output 'probe-stdout.log')
        $stderr.GetAwaiter().GetResult() | Tee-Object -FilePath (Join-Path $output 'probe-stderr.log')
        @{
            ExitCode = $process.ExitCode
            TimedOut = $timedOut
            Sha256 = (Get-FileHash -LiteralPath $exe).Hash
            RuntimePath = $env:PATH
        } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output 'process.json') -Encoding utf8NoBOM
        if ($timedOut -or $process.ExitCode) { throw 'MMS loopback probe failed. See the output directory.' }
    } finally {
        $process.Dispose()
    }
} finally {
    $env:PATH = $oldPath
    $env:TEMP = $oldTemp
    $env:TMP = $oldTmp
}

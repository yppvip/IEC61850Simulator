param(
    [Parameter(Mandatory)][string]$BuildDirectory,
    [Parameter(Mandatory)][string]$DependencyDirectory,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [ValidateRange(1, 28800)][int]$Seconds = 900,
    [ValidateRange(1, 2)][int]$Clients = 2
)

$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Choose a new evidence directory.' }
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../../..')).Path
$build = (Resolve-Path -LiteralPath $BuildDirectory).Path
$deps = (Resolve-Path -LiteralPath $DependencyDirectory).Path
$server = (Resolve-Path -LiteralPath (Join-Path $build 'bin/IedSimPerformanceHost.exe')).Path
$java = (Get-Command java.exe -CommandType Application | Select-Object -First 1).Source
$python = (Get-Command python.exe -CommandType Application | Select-Object -First 1).Source
$client = Join-Path $PSScriptRoot 'LoadClient.java'
$runner = Join-Path $PSScriptRoot 'RunPerformance.py'
$fixture = Join-Path $root 'tests/fixtures/iedsim/MixedModel.scd'
$artifacts = [ordered]@{
    'iec61850bean-1.9.0.jar' = 'DF114F512C4F9855AC977E52D204EB954D6E4F68842AC00F28CE9A678E879BCB'
    'asn1bean-1.12.0.jar' = '9FA33202DCF1D00F84F289000B0F937AA910B74F771976A625FD638B6F270878'
    'slf4j-api-1.7.25.jar' = '18C4A0095D5C1DA6B817592E767BB23D29DD2F560AD74DF75FF3961DBDE25B79'
    'slf4j-nop-1.7.25.jar' = '6CB127138F41B5A869F9ECDD061AD17799A0E3FE7204600797154EB0432EEB12'
    'ecj-4.6.1.jar' = '9CDDDA75F4A1B4469E73F44E7B61A3E897D0F657DF4797F9106FFE88C4EEADE0'
}
foreach ($name in $artifacts.Keys) {
    if ((Get-FileHash -LiteralPath (Join-Path $deps $name)).Hash -ne $artifacts[$name]) {
        throw "Unexpected SHA-256 for $name."
    }
}
$run = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
$classes = (New-Item -ItemType Directory -Path (Join-Path $run 'classes')).FullName
$classpath = ($artifacts.Keys | Where-Object { $_ -notlike 'ecj-*' } |
    ForEach-Object { Join-Path $deps $_ }) -join [IO.Path]::PathSeparator
& $java -jar (Join-Path $deps 'ecj-4.6.1.jar') -1.8 -proc:none -classpath $classpath `
    -d $classes $client *> (Join-Path $run 'client-compile.log')
if ($LASTEXITCODE -ne 0) { throw 'Client compilation failed.' }

@{
    os = [Environment]::OSVersion.VersionString
    java = ((& $java -version 2>&1 | ForEach-Object { $_.ToString() }) -join "`n")
    python = (& $python --version)
    seconds = $Seconds
    clients = $Clients
    power = (& powercfg /getactivescheme)
    logicalProcessors = [Environment]::ProcessorCount
    processor = (Get-ItemPropertyValue "HKLM:\HARDWARE\DESCRIPTION\System\CentralProcessor\0" -Name ProcessorNameString)
    availableManagedMemoryBytes = [GC]::GetGCMemoryInfo().TotalAvailableMemoryBytes
    libiec61850 = '6e265c54af66ea686453b6d31c4dcce1cf7ad2bd'
    buildOptions = @(Select-String -LiteralPath (Join-Path $build 'CMakeCache.txt') `
        -Pattern '^IEC61850_ENABLE_(MODEL_READ_ONLINE|IED_SIM_MMS):BOOL=' | ForEach-Object { $_.Line })
    hashes = @(Get-FileHash -LiteralPath (@($server, $fixture, $client, $runner, (Join-Path $root 'tests/fixtures/iedsim/LoopbackModel.scd')) +
        @($artifacts.Keys | ForEach-Object { Join-Path $deps $_ })) | Select-Object Path, Hash)
} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $run 'manifest.json') -Encoding utf8NoBOM

& $python $runner --server $server --java $java --classpath "$classes$([IO.Path]::PathSeparator)$classpath" `
    --evidence (Join-Path $run 'interop') --clients $Clients --seconds $Seconds *> (Join-Path $run 'runner.log')
if ($LASTEXITCODE -ne 0) { throw "Interoperability failed. See $run/runner.log and interop logs." }
Get-Content -LiteralPath (Join-Path $run 'interop/summary.json')

param(
    [Parameter(Mandatory)][string]$OutputDirectory,
    [string]$UcrtBin = 'C:/msys64/ucrt64/bin',
    [string]$DependencyDirectory,
    [ValidateRange(1, 1000)][int]$Cycles = 30
)

$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $OutputDirectory) {
    throw 'Choose a new output directory to preserve prior evidence.'
}
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../../..')).Path
$ucrt = (Resolve-Path -LiteralPath $UcrtBin).Path
$java = (Get-Command java.exe -CommandType Application | Select-Object -First 1).Source
$python = (Get-Command python.exe -CommandType Application | Select-Object -First 1).Source
$run = (New-Item -ItemType Directory -Path $OutputDirectory).FullName

function Invoke-Logged {
    param([string]$Program, [string[]]$Arguments, [string]$Name)
    $log = Join-Path $run $Name
    & $Program @Arguments *> $log
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath $log -Tail 30
        throw "$Program returned exit code $LASTEXITCODE. See $log"
    }
}

$artifacts = [ordered]@{
    'com/beanit/iec61850bean/1.9.0/iec61850bean-1.9.0.jar' = 'DF114F512C4F9855AC977E52D204EB954D6E4F68842AC00F28CE9A678E879BCB'
    'com/beanit/asn1bean/1.12.0/asn1bean-1.12.0.jar' = '9FA33202DCF1D00F84F289000B0F937AA910B74F771976A625FD638B6F270878'
    'org/slf4j/slf4j-api/1.7.25/slf4j-api-1.7.25.jar' = '18C4A0095D5C1DA6B817592E767BB23D29DD2F560AD74DF75FF3961DBDE25B79'
    'org/slf4j/slf4j-nop/1.7.25/slf4j-nop-1.7.25.jar' = '6CB127138F41B5A869F9ECDD061AD17799A0E3FE7204600797154EB0432EEB12'
    'org/eclipse/jdt/core/compiler/ecj/4.6.1/ecj-4.6.1.jar' = '9CDDDA75F4A1B4469E73F44E7B61A3E897D0F657DF4797F9106FFE88C4EEADE0'
}
$revision = '6e265c54af66ea686453b6d31c4dcce1cf7ad2bd'
$archive = Join-Path $root "third_party/libiec61850-6e265c5/libiec61850-$revision.tar.gz"
$archiveDigest = (Get-FileHash -LiteralPath $archive).Hash
if ($archiveDigest -ne '726FA46A8899705F18263658EB6BA534A653844838CB8F50C1F42DA2FC19AB2C') {
    throw 'Unexpected libIEC61850 archive SHA-256.'
}

$oldPath = $env:PATH
try {
    $env:PATH = "$ucrt;$oldPath"
    foreach ($artifact in $artifacts.Keys) {
        $name = $artifact.Split('/')[-1]
        $target = Join-Path $run $name
        if ($DependencyDirectory) {
            Copy-Item -LiteralPath (Join-Path $DependencyDirectory $name) -Destination $target
        } else {
            Invoke-Logged (Join-Path $ucrt 'curl.exe') @(
                '--proto', '=https', '--fail', '--silent', '--show-error', '--location',
                '--max-time', '60', "https://repo.maven.apache.org/maven2/$artifact", '-o', $target
            ) "$name.download.log"
        }
        if ((Get-FileHash -LiteralPath $target).Hash -ne $artifacts[$artifact]) {
            throw "Unexpected SHA-256 for $name."
        }
    }

    Invoke-Logged 'tar.exe' @('-xf', $archive, '-C', $run) 'extract.log'
    $source = Join-Path $run "libiec61850-$revision"
    $library = Join-Path $run 'library'
    $cmake = Join-Path $ucrt 'cmake.exe'
    $gcc = Join-Path $ucrt 'gcc.exe'
    $configure = @(
        '-S', $source, '-B', $library, '-G', 'Ninja',
        "-DCMAKE_C_COMPILER=$gcc", "-DCMAKE_CXX_COMPILER=$(Join-Path $ucrt 'g++.exe')",
        '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_POLICY_VERSION_MINIMUM=3.5', '-DBUILD_EXAMPLES=OFF',
        '-DCONFIG_IEC61850_L2_GOOSE=OFF', '-DCONFIG_IEC61850_L2_SMV=OFF',
        '-DCONFIG_IEC61850_R_GOOSE=OFF', '-DCONFIG_IEC61850_R_SMV=OFF', '-DCONFIG_IEC61850_SNTP_CLIENT=OFF'
    )
    Invoke-Logged $cmake $configure 'configure.log'
    Invoke-Logged $cmake @('--build', $library, '--target', 'iec61850', '--parallel', '2') 'build.log'

    $includes = @('src/iec61850/inc', 'src/mms/inc', 'src/common/inc', 'src/logging', 'hal/inc') |
        ForEach-Object { '-I' + (Join-Path $source $_) }
    $serverSource = Join-Path $PSScriptRoot 'IedSimProbeServer.c'
    $clientSource = Join-Path $PSScriptRoot 'IedSimProbeClient.java'
    $runner = Join-Path $PSScriptRoot 'RunProbe.py'
    $server = Join-Path $run 'IedSimProbeServer.exe'
    $map = Join-Path $run 'server.map'
    $cArgs = @('-std=c11', '-Wall', '-Wextra', '-Werror') + $includes + @(
        $serverSource, (Join-Path $library 'src/libiec61850.a'), (Join-Path $library 'hal/libhal.a'),
        '-lws2_32', '-liphlpapi', '-lbcrypt', "-Wl,-Map,$map", '-o', $server
    )
    Invoke-Logged $gcc $cArgs 'server-compile.log'
    Invoke-Logged (Join-Path $ucrt 'objdump.exe') @('-p', $server) 'server-pe.log'

    $classes = (New-Item -ItemType Directory -Path (Join-Path $run 'classes')).FullName
    $classpath = ($artifacts.Keys | Where-Object { $_ -notlike '*/ecj-4.6.1.jar' } |
        ForEach-Object { Join-Path $run ($_.Split('/')[-1]) }) -join [IO.Path]::PathSeparator
    Invoke-Logged $java @(
        '-jar', (Join-Path $run 'ecj-4.6.1.jar'), '-1.8', '-proc:none',
        '-classpath', $classpath, '-d', $classes, $clientSource
    ) 'client-compile.log'

    @{
        os = [Environment]::OSVersion.VersionString
        processor = $env:PROCESSOR_IDENTIFIER
        processors = [Environment]::ProcessorCount
        gcc = ((& $gcc --version) | Select-Object -First 1)
        cmake = ((& $cmake --version) | Select-Object -First 1)
        java = ((& $java -version 2>&1 | ForEach-Object { $_.ToString() }) -join "`n")
        python = (& $python --version)
        libiec61850 = $revision
        archiveSha256 = $archiveDigest
        configure = $configure
        cycles = $Cycles
        hashes = @(Get-FileHash -LiteralPath @($serverSource, $clientSource, $runner, $server) |
            Select-Object Path, Hash)
    } | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $run 'manifest.json') -Encoding utf8NoBOM

    Invoke-Logged $python @(
        $runner, '--server', $server, '--java', $java, '--classpath',
        "$classes$([IO.Path]::PathSeparator)$classpath", '--evidence', (Join-Path $run 'probe'),
        '--cycles', "$Cycles"
    ) 'runner.log'
    Get-Content -LiteralPath (Join-Path $run 'probe/summary.log')
} finally {
    $env:PATH = $oldPath
}

param(
    [Parameter(Mandatory)] [string] $SclPath,
    [string] $BaselineBuild = 'build/windows-ucrt64-debug',
    [string] $OutputDirectory = '',
    [string] $UcrtBin = 'C:/msys64/ucrt64/bin',
    [switch] $NativeUi
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../../..')).Path
$source = (Resolve-Path -LiteralPath $SclPath).Path
$baselinePath = if ([IO.Path]::IsPathRooted($BaselineBuild)) { $BaselineBuild } else { Join-Path $root $BaselineBuild }
$baseline = (Resolve-Path -LiteralPath $baselinePath).Path
$ucrt = (Resolve-Path -LiteralPath $UcrtBin).Path
if (!$OutputDirectory) {
    $OutputDirectory = 'build/task5-t50/replay-' + (Get-Date -Format yyyyMMdd-HHmmss)
}
$output = if ([IO.Path]::IsPathRooted($OutputDirectory)) { [IO.Path]::GetFullPath($OutputDirectory) } else { [IO.Path]::GetFullPath((Join-Path $root $OutputDirectory)) }
if (Test-Path -LiteralPath $output) {
    throw "Evidence directory already exists: $output"
}
New-Item -ItemType Directory -Path $output | Out-Null

$oldPath = $env:Path
$oldPlatform = $env:QT_QPA_PLATFORM
$oldRelationScl = $env:IEC61850_RELATION_SCL
$oldLocalScl = $env:IEC61850_LOCAL_SCL
$sourceHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $source).Hash
$probeBuild = Join-Path $output 'probe-build'
$cmake = Join-Path $ucrt 'cmake.exe'
$ctest = Join-Path $ucrt 'ctest.exe'
$tests = '^(SclReaderTest|SclReferenceResolverTest|SclMmsProjectionTest|SclMmsQueryTest|SclObjectEvidenceTest|SclOfflineCheckTest|SclHierarchyQueryTest|SclTaskIndexTest|SclFixtureBaselineTest|SclUnitEvidenceTest|SclTaskPagesTest)$'

try {
    $env:Path = "$ucrt;$oldPath"
    $dryRun = & (Join-Path $ucrt 'ninja.exe') -C $baseline -n SclTaskIndexTest SclReferenceResolverTest SclTaskPagesTest SclMmsQueryTest SclHierarchyQueryTest SclObjectEvidenceTest SclReaderTest SclMmsProjectionTest SclOfflineCheckTest SclUnitEvidenceTest SclFixtureBaselineTest
    $dryRun | Set-Content -Encoding utf8 (Join-Path $output 'baseline-dry-run.log')
    if ($LASTEXITCODE -ne 0 -or ($dryRun -join "`n") -notmatch 'no work to do') {
        throw 'Baseline targets require a build. Prepare an up-to-date baseline before this read-only replay.'
    }

    $libraryHashes = foreach ($library in 'SclAnalysis','SclApplication','UiPreferencesCore') {
        Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $baseline "lib$library.a")
    }
    $manifest = [ordered]@{
        git = (& git -C $root rev-parse HEAD)
        workingTree = @(& git -C $root status --short)
        os = (Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,TotalVisibleMemorySize)
        cpu = @(Get-CimInstance Win32_Processor | Select-Object Name,NumberOfLogicalProcessors)
        gcc = (& (Join-Path $ucrt 'g++.exe') --version | Select-Object -First 1)
        qt = (& (Join-Path $ucrt 'qmake6.exe') -query QT_VERSION)
        cmake = (& $cmake --version | Select-Object -First 1)
        cache = @(Get-Content -LiteralPath (Join-Path $baseline 'CMakeCache.txt') | Select-String 'CMAKE_BUILD_TYPE:|CMAKE_CXX_COMPILER:|Qt6_DIR:|IEC61850_ENABLE' | ForEach-Object Line)
        sourceBytes = (Get-Item -LiteralPath $source).Length
        sourceSha256 = $sourceHash
        baselineLibraryHashes = @($libraryHashes)
    }
    $manifest | ConvertTo-Json -Depth 8 | Set-Content -Encoding utf8 (Join-Path $output 'manifest.json')

    & $cmake -S $PSScriptRoot -B $probeBuild -G Ninja -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_PREFIX_PATH=$(Split-Path $ucrt -Parent)" "-DCMAKE_CXX_COMPILER=$ucrt/c++.exe" "-DTASK5_BASELINE=$baseline" 2>&1 |
        Tee-Object -FilePath (Join-Path $output 'configure.log')
    if ($LASTEXITCODE -ne 0) { throw 'Probe configuration failed.' }
    & $cmake --build $probeBuild --parallel 2 2>&1 | Tee-Object -FilePath (Join-Path $output 'build.log')
    if ($LASTEXITCODE -ne 0) { throw 'Probe build failed.' }

    $env:Path = "$baseline\bin;$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_QPA_PLATFORM = 'offscreen'
    $env:IEC61850_RELATION_SCL = $source
    $probe = Join-Path $probeBuild 'SclVirtualCircuitP0.exe'
    & $probe --synthetic 1> (Join-Path $output 'synthetic.json') 2> (Join-Path $output 'synthetic.stderr.log')
    $syntheticExit = $LASTEXITCODE
    & $ctest --test-dir $baseline -R $tests -j 1 --output-on-failure --output-junit (Join-Path $output 'ctest.xml') 2>&1 |
        Tee-Object -FilePath (Join-Path $output 'ctest.log')
    $ctestExit = $LASTEXITCODE
    & (Join-Path $baseline 'SclTaskIndexTest.exe') LocalConnections -o "$(Join-Path $output 'local-connections.txt'),txt"
    $localExit = $LASTEXITCODE

    $timings = foreach ($mode in 'file','staged') {
        foreach ($i in 1..5) {
            $resultPath = Join-Path $output "$mode-$i.json"
            & $probe "--$mode" $source 1> $resultPath 2> (Join-Path $output "$mode-$i.stderr.log")
            if ($LASTEXITCODE -ne 0) { throw "$mode run $i failed." }
            $result = Get-Content -Raw -Encoding utf8 -LiteralPath $resultPath | ConvertFrom-Json
            [PSCustomObject]@{ mode = $mode; run = $i; readyMs = $result.readyMs;
                stagedTotalMs = $result.timingMs.totalMs; peakBytes = $result.peakWorkingSetBytes;
                links = $result.snapshot.links; bound = $result.snapshot.bound;
                queryP95Ms = $result.queryTiming.queryP95Ms; detailP95Ms = $result.queryTiming.detailP95Ms;
                graphP95Ms = $result.queryTiming.graphP95Ms }
        }
    }
    $timings | ConvertTo-Json | Set-Content -Encoding utf8 (Join-Path $output 'timings.json')

    $nativeExit = $null
    if ($NativeUi) {
        $env:QT_QPA_PLATFORM = 'windows'
        $env:IEC61850_LOCAL_SCL = $source
        & (Join-Path $baseline 'bin/MainWindowBaselineTest.exe') SclTaskLocal -o "$(Join-Path $output 'native.txt'),txt"
        $nativeExit = $LASTEXITCODE
    }
    $summary = [ordered]@{ syntheticExit = $syntheticExit; ctestExit = $ctestExit;
        localExit = $localExit; nativeExit = $nativeExit }
    $summary | ConvertTo-Json | Set-Content -Encoding utf8 (Join-Path $output 'summary.json')
    if ($syntheticExit -or $ctestExit -or $localExit -or $nativeExit) {
        throw "One or more checks failed. Evidence: $output"
    }
} finally {
    $env:Path = $oldPath
    $env:QT_QPA_PLATFORM = $oldPlatform
    $env:IEC61850_RELATION_SCL = $oldRelationScl
    $env:IEC61850_LOCAL_SCL = $oldLocalScl
    $afterHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $source).Hash
    [ordered]@{ before = $sourceHash; after = $afterHash; unchanged = ($sourceHash -eq $afterHash) } |
        ConvertTo-Json | Set-Content -Encoding utf8 (Join-Path $output 'source-integrity.json')
    if ($sourceHash -ne $afterHash) { throw 'Source SCL changed during the replay.' }
}

param([string]$BuildDirectory='build/task12-t120')
$ErrorActionPreference='Stop'
$build=(Resolve-Path -LiteralPath $BuildDirectory).Path
$source=Join-Path $build 'bin'
$frozen=Join-Path $build 'frozen-baseline'
if(Test-Path -LiteralPath $frozen) {throw 'Frozen baseline already exists; never overwrite or rebuild it.'}
if(-not(Test-Path -LiteralPath (Join-Path $source 'IEC61850Simulator.exe'))) {throw 'Build and deploy the application first.'}
$cache=Get-Content -LiteralPath (Join-Path $build 'CMakeCache.txt') -Raw
foreach($entry in @('CMAKE_BUILD_TYPE:STRING=Debug','BUILD_TESTING:BOOL=ON',
    'IEC61850_ENABLE_SCL_UNIT_EXPORT:BOOL=OFF','IEC61850_BUILD_MMS_PROTOTYPE:BOOL=OFF','IEC61850_BUILD_SCL_EDIT_PROTOTYPE:BOOL=OFF')) {
    if(-not($cache -split '\r?\n' -contains $entry)) {throw "Unexpected baseline configuration: require $entry"}
}
New-Item -ItemType Directory -Path $frozen | Out-Null
Copy-Item -LiteralPath $source -Destination (Join-Path $frozen 'bin') -Recurse
foreach($name in @('CMakeCache.txt','CTestTestfile.cmake','compile_commands.json')) {
    Copy-Item -LiteralPath (Join-Path $build $name) -Destination $frozen
}
$manifest=@(Get-ChildItem (Join-Path $frozen 'bin') -Recurse -File | Sort-Object FullName | ForEach-Object {
    @{Path=$_.FullName.Substring($frozen.Length+1).Replace('\','/');Bytes=$_.Length;Sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash}
})
$manifest | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $frozen 'manifest.json') -Encoding utf8NoBOM
$manifest | ForEach-Object {
    if((Get-FileHash -LiteralPath (Join-Path $build $_.Path) -Algorithm SHA256).Hash -ne $_.Sha256) {throw 'Frozen copy differs from deployed build.'}
}
# Keep comparison settings isolated; the frozen folder is a runtime copy, not a CMake build tree.
@{Created=(Get-Date).ToString('o');Commit=(& git rev-parse HEAD);UnitExport='OFF';MmsPrototype='OFF';EditPrototype='OFF';
    RuntimeFileCount=$manifest.Count;Settings='QTemporaryDir in MainWindowBaselineTest';
    Note='Use original build for CTest; use frozen-baseline/bin for native comparisons. Do not configure or build frozen-baseline.'} |
    ConvertTo-Json | Set-Content (Join-Path $frozen 'baseline.json') -Encoding utf8NoBOM

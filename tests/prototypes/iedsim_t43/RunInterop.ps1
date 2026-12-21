param(
    [Parameter(Mandatory)][string]$BuildDirectory,
    [Parameter(Mandatory)][string]$DependencyDirectory,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [switch]$NativeDesktop,
    [ValidateSet('light','dark')][string]$Theme = 'light'
)
$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $OutputDirectory) { throw 'Choose a new evidence directory.' }
$build = (Resolve-Path -LiteralPath $BuildDirectory).Path
$deps = (Resolve-Path -LiteralPath $DependencyDirectory).Path
$java = (Get-Command java.exe -CommandType Application | Select-Object -First 1).Source
$artifacts = [ordered]@{
    'iec61850bean-1.9.0.jar' = 'DF114F512C4F9855AC977E52D204EB954D6E4F68842AC00F28CE9A678E879BCB'
    'asn1bean-1.12.0.jar' = '9FA33202DCF1D00F84F289000B0F937AA910B74F771976A625FD638B6F270878'
    'slf4j-api-1.7.25.jar' = '18C4A0095D5C1DA6B817592E767BB23D29DD2F560AD74DF75FF3961DBDE25B79'
    'slf4j-nop-1.7.25.jar' = '6CB127138F41B5A869F9ECDD061AD17799A0E3FE7204600797154EB0432EEB12'
    'ecj-4.6.1.jar' = '9CDDDA75F4A1B4469E73F44E7B61A3E897D0F657DF4797F9106FFE88C4EEADE0'
}
foreach ($name in $artifacts.Keys) {
    if ((Get-FileHash -LiteralPath (Join-Path $deps $name)).Hash -ne $artifacts[$name]) { throw "Unexpected SHA-256: $name" }
}
$run = (New-Item -ItemType Directory -Path $OutputDirectory).FullName
$classes = (New-Item -ItemType Directory -Path (Join-Path $run 'classes')).FullName
$cp = ($artifacts.Keys | Where-Object { $_ -notlike 'ecj-*' } | ForEach-Object { Join-Path $deps $_ }) -join [IO.Path]::PathSeparator
$client = Join-Path $PSScriptRoot 'IedSimWorkbenchClient.java'
& $java -jar (Join-Path $deps 'ecj-4.6.1.jar') -1.8 -proc:none -classpath $cp -d $classes $client *> (Join-Path $run 'client-compile.log')
if ($LASTEXITCODE) { Get-Content (Join-Path $run 'client-compile.log'); throw 'Client compilation failed.' }
$exe = Join-Path $build 'bin/MainWindowBaselineTest.exe'
$fixture = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../../fixtures/iedsim/LoopbackModel.scd')).Path
@{ java=((& $java -version 2>&1 | ForEach-Object { $_.ToString() }) -join "`n"); desktop=[bool]$NativeDesktop; theme=$Theme; os=[Environment]::OSVersion.VersionString;
    hashes=@(Get-FileHash -LiteralPath (@($client,$exe,$fixture)+@($artifacts.Keys | ForEach-Object {Join-Path $deps $_})) | Select-Object Path,Hash);
    buildOptions=@(Select-String -LiteralPath (Join-Path $build 'CMakeCache.txt') -Pattern '^IEC61850_ENABLE_(MODEL_READ_ONLINE|IED_SIM_MMS):BOOL=' | ForEach-Object {$_.Line})
} | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $run 'manifest.json') -Encoding utf8NoBOM
$oldPath = $env:PATH; $oldPlatform = $env:QT_QPA_PLATFORM; $oldJava = $env:IED_SIM_CLIENT_JAVA; $oldCp = $env:IED_SIM_CLIENT_CP; $oldOutput = $env:IEC61850_T43_OUTPUT
$oldTheme = $env:IEC61850_UI_THEME; $oldLanguage = $env:IEC61850_UI_LANGUAGE
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_QPA_PLATFORM = if($NativeDesktop) {'windows'} else {'offscreen'}
    $env:IEC61850_UI_THEME=$Theme; $env:IEC61850_UI_LANGUAGE='zh'
    $env:IED_SIM_CLIENT_JAVA = $java; $env:IED_SIM_CLIENT_CP = "$classes$([IO.Path]::PathSeparator)$cp"
    $env:IEC61850_T43_OUTPUT = Join-Path $run 'screens'
    & $exe IedSimWorkflow -o "$(Join-Path $run 'qt.log'),txt"
    $rc = $LASTEXITCODE
    Get-Content -LiteralPath (Join-Path $run 'qt.log')
    if ($rc) { throw "T4.3 workflow failed, exit $rc." }
} finally {
    $env:PATH=$oldPath; $env:QT_QPA_PLATFORM=$oldPlatform; $env:IED_SIM_CLIENT_JAVA=$oldJava; $env:IED_SIM_CLIENT_CP=$oldCp; $env:IEC61850_T43_OUTPUT=$oldOutput
    $env:IEC61850_UI_THEME=$oldTheme; $env:IEC61850_UI_LANGUAGE=$oldLanguage
}

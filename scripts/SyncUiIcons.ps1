param()
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$bundle=Join-Path $root 'design/supplements/task12-20261130/icons-supplement'
$manifest=Get-Content (Join-Path $bundle 'manifest.json') -Raw|ConvertFrom-Json
if((Get-FileHash -LiteralPath (Join-Path $root $manifest.source)).Hash -ne $manifest.sourceSha256){throw 'Geometry source changed; regenerate the supplement before syncing.'}
$resources=Join-Path $root 'res/ui'
$files=@()
foreach($entry in $manifest.files|Where-Object format -eq 'png') {
    $source=Join-Path $bundle $entry.file
    if((Get-FileHash -LiteralPath $source).Hash -ne $entry.sha256){throw "Source hash mismatch: $($entry.file)"}
    $relative='icons/'+$entry.theme+'/'+$entry.width+'/'+[IO.Path]::GetFileName($entry.file)
    $target=Join-Path $resources $relative
    New-Item -ItemType Directory -Path (Split-Path $target -Parent) -Force|Out-Null
    Copy-Item -LiteralPath $source -Destination $target -Force
    $files+=@{Path=$relative;Source=$entry.file;Sha256=$entry.sha256}
}
Copy-Item -LiteralPath (Join-Path $root 'design/icons/app.ico') -Destination (Join-Path $root 'res/Application.ico') -Force
@{Source='design/supplements/task12-20261130/icons-supplement';GeometrySource=$manifest.source;
    GeometrySha256=$manifest.sourceSha256;Changes='Mechanical copy only; no geometry or optical corrections';Files=$files;
    ApplicationIcoSha256=(Get-FileHash (Join-Path $root 'res/Application.ico')).Hash}|
    ConvertTo-Json -Depth 6 | ForEach-Object {[IO.File]::WriteAllText((Join-Path $resources 'manifest.json'),$_.Replace("`r`n","`n")+"`n",[Text.UTF8Encoding]::new($false))}
$qrc=@('<RCC>','  <qresource prefix="/ui">','    <file alias="App.qss">ui/App.qss</file>','    <file alias="Ui_en.json">ui/Ui_en.json</file>')
foreach($file in $files|Sort-Object Path){$qrc+='    <file alias="'+$file.Path+'">ui/'+$file.Path+'</file>'}
$qrc+=@('  </qresource>','</RCC>')
[IO.File]::WriteAllText((Join-Path $root 'res/Ui.qrc'),($qrc -join "`n")+"`n",[Text.UTF8Encoding]::new($false))

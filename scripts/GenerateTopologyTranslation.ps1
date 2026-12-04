# Mechanical translation of trusted template source only; graph JSON/base64 is inserted later.
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$map=Get-Content (Join-Path $root 'res/ui/Topology_en.json') -Raw|ConvertFrom-Json -AsHashtable
$html=[IO.File]::ReadAllText((Join-Path $root 'src/core/SclTopology.html'))
foreach($key in @($map.Keys|Sort-Object {$_.Length} -Descending)){$html=$html.Replace($key,$map[$key])}
$html=$html.Replace('lang="zh-CN"','lang="en"')
# Position strings and paging use different nouns despite sharing the original 第 prefix.
$html=$html.Replace('Page ${item.line} line','Line ${item.line}').Replace('"Page " + item.line + " line"','"Line " + item.line')
if($html -match '[\u4e00-\u9fff]'){throw "Untranslated topology template segment: $($Matches[0])"}
[IO.File]::WriteAllText((Join-Path $root 'src/core/SclTopologyEn.html'),$html.Replace("`r`n","`n"),[Text.UTF8Encoding]::new($false))
Write-Output 'Generated offline English topology template; engineering graph data is untouched.'

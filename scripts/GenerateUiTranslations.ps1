param([string]$AuditDirectory='build/task12-t129',[switch]$AllowMissing)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
Set-Location $root
$lexicon=@{}
foreach($line in [IO.File]::ReadAllLines((Join-Path $root 'res/ui/UiLexicon.txt'))){if(!$line -or $line.StartsWith('#')){continue};$parts=$line.Split('|',2);if($parts.Count -ne 2){throw "Invalid lexicon: $line"};$lexicon[$parts[0]]=$parts[1]}
$keys=@($lexicon.Keys|Sort-Object {$_.Length} -Descending)
$pattern=($keys|ForEach-Object{[regex]::Escape($_)}) -join '|'
$existing=Get-Content res/ui/Ui_en.json -Raw|ConvertFrom-Json -AsHashtable
$overrides=Get-Content res/ui/UiOverrides.json -Raw|ConvertFrom-Json -AsHashtable
$messages=[Collections.Generic.SortedDictionary[string,string]]::new([StringComparer]::Ordinal)
$origins=@{};$missing=@{};$skipped=@()
foreach($path in (rg --files src/gui src/core src/iec61850/scl app/ui|Where-Object{$_ -match '\.(cpp|hpp)$'})){
    $source=[IO.File]::ReadAllText((Join-Path $root $path))
    $rawStrings=@([regex]::Matches($source,'"((?:[^"\\]|\\.)*)"')|ForEach-Object{$_.Groups[1].Value})
    foreach($compound in [regex]::Matches($source,'(?:UiText|QStringLiteral|tr)\(\s*((?:"(?:[^"\\]|\\.)*"\s*){2,})\)')){
        $rawStrings+=([regex]::Matches($compound.Groups[1].Value,'"((?:[^"\\]|\\.)*)"')|ForEach-Object{$_.Groups[1].Value}) -join ''
    }
    foreach($raw in $rawStrings){
        $match=[pscustomobject]@{Groups=@($null,[pscustomobject]@{Value=$raw});Index=0}
        if($match.Groups[1].Value -notmatch '[\u4e00-\u9fff]'){continue}
        try{$text=ConvertFrom-Json ('"'+$match.Groups[1].Value+'"')}catch{$skipped+=$path+':'+$match.Index;continue}
        if($messages.ContainsKey($text)){continue}
        $english=if($overrides.ContainsKey($text)){$overrides[$text]}elseif($existing.ContainsKey($text)){$existing[$text]}else{
            $candidate=[regex]::Replace($text,$pattern,[Text.RegularExpressions.MatchEvaluator]{param($m) ' '+$lexicon[$m.Value]+' '})
            $candidate=$candidate.Replace('。','. ').Replace('；','; ').Replace('，',', ').Replace('：',': ').Replace('（',' (').Replace('）',') ').Replace('、',', ').Replace('「','"').Replace('」','"').Replace('“','"').Replace('”','"').Replace('…','...')
            $candidate=[regex]::Replace($candidate,'[ \t]+',' ').Trim([char[]]" `t")
            $candidate=[regex]::Replace($candidate,' +([,.;:)])','$1')
            $candidate=[regex]::Replace($candidate,'\( +','(')
            if($text.StartsWith(' ')){$candidate=' '+$candidate};if($text.EndsWith(' ')){$candidate+=' '}
            $candidate
        }
        foreach($unknown in [regex]::Matches($english,'[\u4e00-\u9fff]+')){$missing[$unknown.Value]=1}
        $a=@([regex]::Matches($text,'%[1-9][0-9]?').Value|Sort-Object);$b=@([regex]::Matches($english,'%[1-9][0-9]?').Value|Sort-Object)
        if(($a -join ',') -ne ($b -join ',')){throw "Placeholder mismatch: $text"}
        $messages[$text]=$english;$origins[$text]=$path
    }
}
New-Item -ItemType Directory -Force $AuditDirectory|Out-Null
$utf8=[Text.UTF8Encoding]::new($false)
[IO.File]::WriteAllText((Join-Path $root ($AuditDirectory+'/translation-missing.json')),((@($missing.Keys|Sort-Object)|ConvertTo-Json -Depth 3)+"`n").Replace("`r`n","`n"),$utf8)
[IO.File]::WriteAllText((Join-Path $root ($AuditDirectory+'/translation-audit.json')),((@{Messages=$messages.Count;MissingSegments=$missing.Count;SkippedLiterals=$skipped;Origins=$origins}|ConvertTo-Json -Depth 5)+"`n").Replace("`r`n","`n"),$utf8)
if($missing.Count -and !$AllowMissing){throw "Untranslated segments: $($missing.Count); see translation-missing.json"}
[IO.File]::WriteAllText((Join-Path $root 'res/ui/Legacy_en.json'),(($messages|ConvertTo-Json -Depth 4)+"`n").Replace("`r`n","`n"),$utf8)
Write-Output "Generated $($messages.Count) source templates; $($missing.Count) unmatched segments; $($skipped.Count) non-JSON literals."

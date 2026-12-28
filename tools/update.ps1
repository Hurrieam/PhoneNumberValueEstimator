# Run with PowerShell 7. Pass a directory of cached source files for offline generation.
param([string]$Cache)
$ErrorActionPreference = 'Stop'
$version = 'v9.0.46'
$out = Join-Path $PSScriptRoot ../PhoneNumberValueEstimator
# Verify downloaded snapshots before embedding third-party data in source files.
$hashes = @{
    "PhoneNumberMetadata.xml" = "B6FC0945C4E1BF7C95E79FF3086C4A853BB5CD52D167283BDD9C5A18B82F82DD"
    "geocoding/zh/86.txt" = "84F2A61D97FFF3E7DA010957C831837CE85C9A0A4FDBA66FA422D1FDE040D34B"
    "carrier/zh/86.txt" = "3AACCAE6CF181F548479019AE06D1AD8F7372DDA608A34D28C91E1BB8403D8B5"
}
if (!$Cache) {
    $Cache = New-Item -ItemType Directory (Join-Path $env:TEMP ([guid]::NewGuid()))
    foreach ($file in 'PhoneNumberMetadata.xml','geocoding/zh/86.txt','carrier/zh/86.txt') {
        $target = Join-Path $Cache $file.Replace('/','-')
        $sources = @(
            "https://gitee.com/mirrors/libphonenumber/raw/$version/resources"
            "https://cdn.jsdelivr.net/gh/google/libphonenumber@$version/resources"
            "https://raw.githubusercontent.com/google/libphonenumber/$version/resources"
        )
        foreach ($source in $sources) {
            try {
                Invoke-WebRequest "$source/$file" -OutFile $target -TimeoutSec 30
                if ((Get-FileHash $target).Hash -eq $hashes[$file]) { break }
            } catch { Write-Warning "Could not download $file from $source" }
            if ($source -eq $sources[-1]) { throw "Unable to retrieve $file" }
        }
    }
}
foreach ($file in $hashes.Keys) {
    if ((Get-FileHash (Join-Path $Cache $file.Replace('/','-'))).Hash -ne $hashes[$file]) {
        throw "SHA-256 mismatch for $file"
    }
}
[xml]$xml = Get-Content (Join-Path $Cache PhoneNumberMetadata.xml) -Raw
$header = "// Derived from google/libphonenumber $version (Apache-2.0, see LICENSE-libphonenumber.txt)"
$rules = foreach ($r in Import-Csv "$PSScriptRoot/regions.csv" -Header id,name,rate,currency) {
    $t = $xml.phoneNumberMetadata.territories.territory | Where-Object id -eq $r.id
    $pattern = $t.mobile.nationalNumberPattern -replace '\s'
    if (!$pattern -or $t.mobile.exampleNumber -notmatch "^($pattern)$") { throw $r.id }
    '{{L"{0}", L"{1}", L"+{2}", L"{3}", {4}, L"{5}", L"{6}", LR"({7})", L"{8}"}},' -f
        $r.id,$r.name,$t.countryCode,$t.nationalPrefix,$r.rate,$r.currency,$t.mobile.possibleLengths.national,$pattern,$t.mobile.exampleNumber
}
Set-Content "$out/Regions.inc" -Value (@($header,'// Copyright (C) 2009 The Libphonenumber Authors') + $rules)
$carriers = foreach ($line in Get-Content (Join-Path $Cache carrier-zh-86.txt)) {
    if ($line -match '^86(\d+)\|(.+)$') { '{{L"{0}", L"{1}"}},' -f $Matches[1],$Matches[2] }
}
Set-Content "$out/Carriers.inc" -Value (@($header,'// Copyright (C) 2016 The Libphonenumber Authors') + $carriers)
# Store each variable-length prefix and a 9-bit city index in one DWORD.
$cities = [Collections.Generic.Dictionary[string,int]]::new()
$entries = [Collections.Generic.List[uint32]]::new()
foreach ($line in [IO.File]::ReadLines((Resolve-Path (Join-Path $Cache geocoding-zh-86.txt)))) {
    if ($line -match '^86(1[3-9]\d{1,5})\|(.+)$') {
        $city = $Matches[2]
        if (!$cities.ContainsKey($city)) { $cities.Add($city,$cities.Count) }
        $entries.Add([uint32]$Matches[1] * 512 + $cities[$city])
    }
}
if ($cities.Count -gt 512 -or !$entries.Count) { throw 'Unexpected geocoding data' }
$entries.Sort()
$writer = [IO.BinaryWriter]::new([IO.File]::Create("$out/Locations.bin"))
try { foreach ($item in $entries) { $writer.Write([uint32]$item) } } finally { $writer.Dispose() }
$names = $cities.Keys | ForEach-Object { 'L"' + $_ + '",' }
Set-Content "$out/Cities.inc" -Value (@($header,'// Copyright (C) 2011 The Libphonenumber Authors') + $names)
"$($rules.Count) regions, $($entries.Count) prefixes, $($cities.Count) locations"

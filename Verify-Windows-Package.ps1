param([Parameter(Mandatory=$true)][string]$Package)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$resolved = (Resolve-Path -LiteralPath $Package).Path
$zip = [IO.Compression.ZipFile]::OpenRead($resolved)
try {
    $entry = $zip.GetEntry('mod.json')
    if (!$entry) { throw 'Missing mod.json' }
    $reader = [IO.StreamReader]::new($entry.Open())
    try { $mod = ConvertFrom-Json -InputObject ($reader.ReadToEnd()) }
    finally { $reader.Dispose() }
    if ($mod.version -cne 'v4.0.3' -or $mod.id -cne 'basu.input-buffer' -or
        $mod.geode -cne '6.0.0' -or $mod.gd.win -cne '2.2091') {
        throw 'Wrong mod version, ID, Geode SDK or Windows game version.'
    }
    $entry = $zip.GetEntry('basu.input-buffer.dll')
    if (!$entry -or $entry.Length -lt 64) { throw 'Missing or incomplete DLL.' }
    $data = [IO.MemoryStream]::new()
    $stream = $entry.Open()
    try { $stream.CopyTo($data) }
    finally { $stream.Dispose() }
    $data.Position = 0
    $bytes = [IO.BinaryReader]::new($data)
    try {
        if ($bytes.ReadUInt16() -ne 0x5a4d) { throw 'Missing DOS signature.' }
        $data.Position = 0x3c
        $pe = $bytes.ReadUInt32()
        if ([long]$pe + 26 -gt $data.Length) { throw 'Truncated PE header.' }
        $data.Position = $pe
        if ($bytes.ReadUInt32() -ne 0x4550 -or $bytes.ReadUInt16() -ne 0x8664) {
            throw 'The compiled file is not a Windows x64 PE image.'
        }
        $data.Position = $pe + 22
        if (($bytes.ReadUInt16() -band 0x2000) -eq 0 -or $bytes.ReadUInt16() -ne 0x20b) {
            throw 'The compiled file is not an AMD64 PE32+ DLL.'
        }
    }
    finally { $bytes.Dispose() }
}
finally { $zip.Dispose() }

Write-Host 'Verified BASU v4.0.3 AMD64 package.'

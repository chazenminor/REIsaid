# Embedded as a resource. Run from a fresh staging directory beside REIsaid.exe.
param([int]$ParentId, [string]$Digest, [version]$Expected)
$ErrorActionPreference = 'Stop'
$stage = (Get-Location).ProviderPath
$root = [IO.Path]::GetDirectoryName($stage)
$target = [IO.Path]::Combine($root, 'REIsaid.exe')
$old = [IO.Path]::Combine($root, 'REIsaid.previous.bak')
$zip = [IO.Path]::Combine($stage, 'package.zip')
$next = [IO.Path]::Combine($stage, 'next.exe')
$ready = [IO.Path]::Combine($stage, 'ready')
$go = [IO.Path]::Combine($stage, 'install')
$cancel = [IO.Path]::Combine($stage, 'cancel')
$authorized = $false
$swapped = $false
try {
    $parent = Get-Process -Id $ParentId
    if ($parent.Path -ine $target -or $Digest -notmatch '^[a-f0-9]{64}$') { throw 'Invalid parent or digest' }
    Add-Type -AssemblyName System.IO.Compression
    $source = [IO.File]::OpenRead($zip)
    try {
        $sha = [Security.Cryptography.SHA256]::Create()
        try { $actual = [BitConverter]::ToString($sha.ComputeHash($source)).Replace('-', '') }
        finally { $sha.Dispose() }
        if ($actual -ine $Digest) { throw 'Checksum mismatch' }
        $source.Position = 0
        $archive = [IO.Compression.ZipArchive]::new($source, [IO.Compression.ZipArchiveMode]::Read)
        try {
            $entries = @($archive.Entries | Where-Object { $_.FullName -ceq 'REIsaid.exe' })
            if ($entries.Count -ne 1 -or $entries[0].Length -lt 1 -or $entries[0].Length -gt 100MB) {
                throw 'Unexpected package'
            }
            $inputStream = $entries[0].Open()
            $outputStream = [IO.File]::Open($next, 'CreateNew', 'Write', 'None')
            try {
                $buffer = [byte[]]::new(65536)
                while (($count = $inputStream.Read($buffer, 0, $buffer.Length)) -gt 0) {
                    if ($outputStream.Length + $count -gt $entries[0].Length) { throw 'Invalid length' }
                    $outputStream.Write($buffer, 0, $count)
                }
                if ($outputStream.Length -ne $entries[0].Length) { throw 'Truncated entry' }
            } finally { $outputStream.Dispose(); $inputStream.Dispose() }
        } finally { $archive.Dispose() }
    } finally { $source.Dispose() }

    $info = [Diagnostics.FileVersionInfo]::GetVersionInfo($next)
    if ($info.ProductName -ne 'REIsaid Memo' -or [version]$info.FileVersion -ne $Expected -or
        $Expected -le [version]([Diagnostics.FileVersionInfo]::GetVersionInfo($target).FileVersion)) {
        throw 'Package version mismatch'
    }
    $binaryHash = (Get-FileHash -LiteralPath $next -Algorithm SHA256).Hash
    [IO.File]::WriteAllText($ready,'ready')
    # A closed prompt or an application crash must not authorize an update.
    while (-not $parent.WaitForExit(250)) {
        if ([IO.File]::Exists($cancel)) { return }
    }
    if (-not [IO.File]::Exists($go)) { return }
    $authorized = $true
    if ((Get-FileHash -LiteralPath $next -Algorithm SHA256).Hash -ne $binaryHash) { throw 'Changed file' }
    [IO.File]::Replace($next,$target,$old)
    $swapped = $true
    $app = Start-Process -FilePath $target -WorkingDirectory $root -PassThru
    if ($app.WaitForExit(4000) -and $app.ExitCode -ne 0) { throw 'Startup failed' }
} catch {
    if ($authorized) {
        if ($swapped) { [IO.File]::Replace($old,$target,$next) }
        Start-Process -FilePath $target -WorkingDirectory $root -ArgumentList '--update-failed'
    }
    exit 1
} finally {
    foreach ($file in @($ready,$go,$next,$zip,$cancel)) {
        if ([IO.File]::Exists($file)) { [IO.File]::Delete($file) }
    }
    Set-Location -LiteralPath $root
    [Environment]::CurrentDirectory = $root
    if ([IO.Path]::GetFileName($stage) -match '^\.rei-update-[0-9a-f]{32}$') {
        [IO.Directory]::Delete($stage,$false)
    }
}

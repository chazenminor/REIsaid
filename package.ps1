param([string]$BuildDir='build')
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$version=(Get-Item -LiteralPath "$BuildDir\REIsaid.exe").VersionInfo.FileVersion
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw 'Missing release version' }
$number=([version]$version)
$code=1000000*$number.Major + 1000*$number.Minor + $number.Build
if (!(Select-String -LiteralPath updates.hpp -Pattern "constexpr int current = $code;" -SimpleMatch -Quiet)){throw 'Installer and executable versions disagree'}
$release="dist\$version\REIsaid-Memo-win64"

New-Item -ItemType Directory -Path $release -Force|Out-Null
$files = @("$BuildDir\REIsaid.exe",'README.md','样本标准差.md','JSON-LICENSE.txt','LLVM-LICENSE.txt','TESTS.md','BUG-REVIEW.md','SOURCES.md','tray.png','frames.png','portraits.png','rei.png','toolbar.png','halo.gif','card.png','formula.png','equations.png','analysis.png','example.png','waiting.png','notice.png','settings.png')
$files += @('memo.png','quick-note.png','memo-ball.png','reminder.png','board-strip.png','quick-strip.png','task-strip.png')
$files += @('REI-lines.txt','REI-00.md','daily-example.md','timeline.png','review.png','repeat.png','schedule.png','rest.png','archive.png')
foreach($file in $files){
 Copy-Item -LiteralPath $file -Destination $release
}
$paths = $files | ForEach-Object { Join-Path $release (Split-Path $_ -Leaf) }
Compress-Archive -LiteralPath $paths -DestinationPath "$release.zip" -Force
$hash=(Get-FileHash -LiteralPath "$release.zip").Hash.ToLowerInvariant()
Set-Content -LiteralPath "dist\$version\SHA256SUMS.txt" -Encoding ASCII -Value "$hash *REIsaid-Memo-win64.zip"
Get-FileHash "$release.zip","$release\REIsaid.exe"

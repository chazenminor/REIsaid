# Exercise the real installer with an isolated parent and harmless fixture executables.
$ErrorActionPreference='Stop'
Set-Location (Split-Path -Parent $PSScriptRoot)
$out='build\installer-test-'+[guid]::NewGuid().ToString('N')
& .\build.ps1 -OutDir $out -InstallerTest
$bin=(Get-ChildItem .tools -Filter clang++.exe -Recurse | Select-Object -First 1).DirectoryName
$work=(Resolve-Path $out).Path
$resource=(Get-Content portraits.rc -Raw).Replace('6.1.0','6.1.1').Replace('6,1,0,0','6,1,1,0')
Set-Content -LiteralPath "$work\fixture.rc" -Value $resource -Encoding ASCII
& "$bin\x86_64-w64-mingw32-windres.exe" -i "$work\fixture.rc" -o "$work\fixture.o" -O coff
if($LASTEXITCODE){throw 'resources'}
$program=@"
#include <stdio.h>
int main() {
  if (FAIL_START) return 9;
  FILE* f=fopen("installed.txt","w");
  if (!f) return 2;
  fclose(f);
  return 0;
}
"@
Set-Content -LiteralPath "$work\fixture.cpp" -Value $program -Encoding ASCII
$parentHash=(Get-FileHash -LiteralPath "$work\REIsaid.exe").Hash
foreach ($case in @('bad','cancel','accept','rollback')) {
    $dir=New-Item -ItemType Directory -Path "$work\$case"
    $dest=Join-Path $dir.FullName 'REIsaid.exe'
    $fail=[int]($case -eq 'rollback')
    & "$bin\clang++.exe" "-DFAIL_START=$fail" -static -mwindows "$work\fixture.cpp" "$work\fixture.o" -o $dest
    if($LASTEXITCODE){throw 'fixture'}
    $newHash=(Get-FileHash -LiteralPath $dest).Hash
    Compress-Archive -LiteralPath $dest -DestinationPath "$dir\fixture.zip"
    Copy-Item -LiteralPath "$work\REIsaid.exe" -Destination $dest -Force
    Set-Content -LiteralPath "$dir\REI-lines.txt" -Value 'preserve'
    $mode=if($fail){'accept'}else{$case}
    $p=Start-Process -FilePath $dest -ArgumentList "--testinstall-$mode" -WindowStyle Hidden -WorkingDirectory $dir.FullName -PassThru
    if(!$p.WaitForExit(55000)){throw "timeout $case"}
    $expected=if($case -eq 'bad'){3}else{0}
    if($p.ExitCode -ne $expected){throw "$case exit $($p.ExitCode)"}
    $end=(Get-Date).AddSeconds(15)
    while ((Get-ChildItem -Force -Path $dir.FullName -Filter '.rei-update-*') -and (Get-Date) -lt $end) {
        Start-Sleep -Milliseconds 100
    }
    if(Get-ChildItem -Force -Path $dir.FullName -Filter '.rei-update-*'){throw "$case leftover stage"}
    $expected=if($case -eq 'accept'){$newHash}else{$parentHash}
    if((Get-FileHash -LiteralPath $dest).Hash -ne $expected){throw "wrong exe $case"}
    if((Get-Content -LiteralPath "$dir\REI-lines.txt") -ne 'preserve'){throw 'custom file changed'}
    if($case -eq 'accept' -and (!(Test-Path "$dir\installed.txt") -or (Get-FileHash "$dir\REIsaid.previous.bak").Hash -ne $parentHash)){throw 'restart or backup failed'}
    if ($fail) {
        $marker=Join-Path $dir.FullName 'rolled-back.txt'
        while (!(Test-Path -LiteralPath $marker) -and (Get-Date) -lt $end) {
            Start-Sleep -Milliseconds 100
        }
        if (!(Test-Path -LiteralPath $marker) -or (Get-Content -LiteralPath $marker -Raw) -ne 'OK') {
            throw 'rollback failed'
        }
    }
    "PASS $case"
}

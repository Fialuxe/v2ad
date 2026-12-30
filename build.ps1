# 使い方: .\build.ps1 -Zig C:\path\to\zig.exe   （テストに通ったときだけプラグインと配布用 .au2pkg.zip を build に作る）
param([string]$Zig = "zig")
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot
New-Item -ItemType Directory -Force build | Out-Null
# 名乗る版がずれたまま配らない
$version = [regex]::Match([IO.File]::ReadAllText("$PSScriptRoot\src\core.h"), 'V2AD_VERSION "([^"]+)"').Groups[1].Value
if (-not [IO.File]::ReadAllText("$PSScriptRoot\package.ini").Contains("version $version")) { throw "package.ini の版が core.h の $version と違います" }
if ($env:GITHUB_REF -like "refs/tags/*" -and $env:GITHUB_REF -ne "refs/tags/v$version") { throw "タグが版 $version と違います" }
$flags = "-target", "x86_64-windows-gnu", "-std=c++20", "-O2", "-Wall"
& $Zig c++ @flags test/core_test.cpp -o build/core_test.exe
if ($LASTEXITCODE) { throw "テストをビルドできませんでした" }
& .\build\core_test.exe test\saved_by_2.1.24.aup2
if ($LASTEXITCODE) { throw "テストに失敗しました" }
& $Zig c++ @flags -shared -s src/plugin.cpp -o build/ReceiveCheck.aux2 -lcomdlg32 -lgdi32 -luser32 -lole32
if ($LASTEXITCODE) { throw "プラグインをビルドできませんでした" }

# 配布用パッケージ。Compress-Archive は区切りが \ になるので使わない
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$pkg = Join-Path $PSScriptRoot "build\ReceiveCheck.au2pkg.zip"
if (Test-Path $pkg) { Remove-Item $pkg }
$zip = [IO.Compression.ZipFile]::Open($pkg, "Create")
try {
    foreach ($f in @(("build\ReceiveCheck.aux2", "Plugin/ReceiveCheck/ReceiveCheck.aux2"), ("LICENSE", "Plugin/ReceiveCheck/LICENSE.txt"), ("sdk\LICENSE.txt", "Plugin/ReceiveCheck/AviUtl2_SDK_LICENSE.txt"), ("package.ini", "package.ini"))) {
        [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, (Join-Path $PSScriptRoot $f[0]), $f[1])
    }
} finally { $zip.Dispose() }
"作成: $pkg"

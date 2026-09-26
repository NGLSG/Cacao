param(
    [Parameter(Mandatory = $true)][string]$SdkRoot,
    [string]$BuildDir = (Join-Path $PSScriptRoot '../../cmake-build-android-x64'),
    [ValidateSet('x86_64', 'arm64-v8a')][string]$Abi = 'x86_64',
    [string]$Device = 'localhost:16384'
)

$ErrorActionPreference = 'Stop'
$BuildDir = (Resolve-Path -LiteralPath $BuildDir).Path
$tools = Join-Path $SdkRoot 'build-tools/35.0.0'
$aapt = Join-Path $tools 'aapt.exe'
$apksigner = Join-Path $tools 'apksigner.bat'
$adb = Join-Path $SdkRoot 'platform-tools/adb.exe'
$androidJar = Join-Path $SdkRoot 'platforms/android-35/android.jar'
$stage = Join-Path $BuildDir 'apk-stage'
$libDir = Join-Path $stage "lib/$Abi"
New-Item -ItemType Directory -Force -Path $libDir | Out-Null

$libraries = @{
    'libCacao.so' = (Join-Path $BuildDir 'libCacao.so')
    'libcacao_android_smoke.so' = (Join-Path $BuildDir 'libcacao_android_smoke.so')
    'libslang-compiler.so' = (Join-Path $BuildDir 'Release/lib/libslang-compiler.so')
}
foreach ($name in $libraries.Keys) {
    Copy-Item -LiteralPath $libraries[$name] -Destination (Join-Path $libDir $name) -Force
}

$unsigned = Join-Path $BuildDir 'cacao-smoke-unsigned.apk'
$signed = Join-Path $BuildDir 'cacao-smoke.apk'
& $aapt package -f -M (Join-Path $PSScriptRoot 'AndroidManifest.xml') `
    -S (Join-Path $PSScriptRoot 'res') -A (Join-Path $PSScriptRoot 'assets') `
    -I $androidJar -F $unsigned
if ($LASTEXITCODE -ne 0) { throw 'aapt package failed' }

Push-Location $stage
try {
    $files = $libraries.Keys | ForEach-Object { "lib/$Abi/$_" }
    & $aapt add $unsigned @files
    if ($LASTEXITCODE -ne 0) { throw 'aapt add failed' }
} finally {
    Pop-Location
}

$keystore = Join-Path $env:USERPROFILE '.android/debug.keystore'
if (-not (Test-Path -LiteralPath $keystore)) {
    & (Join-Path $env:JAVA_HOME 'bin/keytool.exe') -genkeypair -v `
        -keystore $keystore -storepass android -alias androiddebugkey -keypass android `
        -dname 'CN=Android Debug,O=Android,C=US' -keyalg RSA -keysize 2048 -validity 10000
    if ($LASTEXITCODE -ne 0) { throw 'debug keystore creation failed' }
}
& $apksigner sign --ks $keystore --ks-pass pass:android --key-pass pass:android `
    --out $signed $unsigned
if ($LASTEXITCODE -ne 0) { throw 'apksigner failed' }

& $adb -s $Device install -r $signed
if ($LASTEXITCODE -ne 0) { throw 'adb install failed' }
& $adb -s $Device logcat -c
& $adb -s $Device shell am start -n com.cacao.androidsmoke/android.app.NativeActivity
if ($LASTEXITCODE -ne 0) { throw 'Activity launch failed' }
Write-Output "Installed and launched: $signed"

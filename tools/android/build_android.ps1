#Requires -Version 7.0
<#
.SYNOPSIS
Construit l'APK Android de CDPlat-in3D (cahier des charges Android, EF-AND-05, EF-AND-06).

.DESCRIPTION
1. Configure et compile le code natif avec le preset CMake android-arm64-release (NDK, vcpkg).
2. Réduit libmain.so (symboles de débogage retirés) et la copie, avec libc++_shared.so, dans
   android/app/src/main/jniLibs/arm64-v8a.
3. Copie le pack d'interface dans les assets de l'APK.
4. Lance Gradle (assembleDebug) et produit android/app/build/outputs/apk/debug/app-debug.apk.
5. Avec -Install : installe l'APK sur le téléphone relié par adb et lance l'application.

Prérequis : JDK 17, SDK et NDK Android (par défaut sous %LOCALAPPDATA%\Android), vcpkg de Visual
Studio, et un build Windows existant dont cdpack.exe signe le pack (preset windows-msvc-release).

.PARAMETER Install
Installe puis lance l'application sur le téléphone relié.

.PARAMETER SkipNative
Ne recompile pas le code natif (Gradle et copies seulement).

.EXAMPLE
.\tools\android\build_android.ps1 -Install
#>
param(
    [switch]$Install,
    [switch]$SkipNative,
    [string]$AndroidRoot = (Join-Path $env:LOCALAPPDATA 'Android'),
    [string]$NdkVersion = '27.3.13750724'
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$preset = 'android-arm64-release'
$buildDir = Join-Path $root "build\$preset"
$sdk = Join-Path $AndroidRoot 'Sdk'
$ndk = Join-Path $sdk "ndk\$NdkVersion"
$package = 'fr.cdplat.in3d'

function Write-Step([string]$text) { Write-Host "`n== $text" -ForegroundColor Cyan }
function Invoke-Tool {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Échec ($LASTEXITCODE) : $Program $($Arguments -join ' ')" }
}

foreach ($path in @($ndk, (Join-Path $AndroidRoot 'jdk17'), (Join-Path $sdk 'platform-tools\adb.exe'))) {
    if (-not (Test-Path $path)) { throw "Introuvable : $path (voir docs, cahier Android, jalon A0)" }
}
$env:JAVA_HOME = Join-Path $AndroidRoot 'jdk17'
$env:ANDROID_HOME = $sdk
$env:ANDROID_NDK_HOME = $ndk
if (-not $env:VCPKG_ROOT) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs = & $vswhere -latest -products * -property installationPath
    if (-not $vs) { throw 'Visual Studio introuvable : définissez VCPKG_ROOT.' }
    $env:VCPKG_ROOT = Join-Path $vs 'VC\vcpkg'
}
$cmakeBin = Get-ChildItem (Join-Path $sdk 'cmake') -Directory | Sort-Object Name -Descending |
    Select-Object -First 1 | ForEach-Object { Join-Path $_.FullName 'bin' }
if ($cmakeBin) { $env:PATH = "$cmakeBin;$env:PATH" }
$adb = Join-Path $sdk 'platform-tools\adb.exe'

Push-Location $root
try {
    if (-not $SkipNative) {
        Write-Step 'Code natif (CMake, NDK, vcpkg)'
        Invoke-Tool cmake @('--preset', $preset, '-DCDP_UI_PACK_KEY=developpement')
        Invoke-Tool cmake @('--build', $buildDir)
    }

    Write-Step 'Bibliothèques et assets'
    $llvm = Join-Path $ndk 'toolchains\llvm\prebuilt\windows-x86_64'
    $strip = Join-Path $llvm 'bin\llvm-strip.exe'
    $jni = Join-Path $root 'android\app\src\main\jniLibs\arm64-v8a'
    $assets = Join-Path $root 'android\app\src\main\assets'
    New-Item -ItemType Directory -Force $jni, $assets | Out-Null
    Invoke-Tool $strip @('--strip-unneeded', '-o', (Join-Path $jni 'libmain.so'),
                         (Join-Path $buildDir 'android_libs\libmain.so'))
    $stl = Join-Path $llvm 'sysroot\usr\lib\aarch64-linux-android\libc++_shared.so'
    Copy-Item $stl $jni -Force
    Copy-Item (Join-Path $buildDir 'interface.cdpack') $assets -Force
    Write-Host ("libmain.so : {0:N1} Mo" -f ((Get-Item (Join-Path $jni 'libmain.so')).Length / 1MB))

    Write-Step 'APK (Gradle)'
    $sdkProperty = $sdk.Replace('\', '/')
    [IO.File]::WriteAllText((Join-Path $root 'android\local.properties'), "sdk.dir=$sdkProperty`n")
    Push-Location (Join-Path $root 'android')
    try { Invoke-Tool (Join-Path (Get-Location) 'gradlew.bat') @('--no-daemon', 'assembleDebug') }
    finally { Pop-Location }
    $apk = Join-Path $root 'android\app\build\outputs\apk\debug\app-debug.apk'
    Write-Host ("APK : {0} ({1:N1} Mo)" -f $apk, ((Get-Item $apk).Length / 1MB)) -ForegroundColor Green

    if ($Install) {
        Write-Step 'Installation sur le téléphone'
        Invoke-Tool $adb @('install', '-r', $apk)
        Invoke-Tool $adb @('shell', 'am', 'start', '-n', "$package/.CdplatActivity")
    }
}
finally { Pop-Location }

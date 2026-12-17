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

Avec -Release, l'APK est celui de diffusion (assembleRelease, non débogable), signé par le magasin
de clés des variables CDPLAT_IN3D_ANDROID_KEYSTORE (voir android/app/build.gradle) ou, à défaut,
par la clé de débogage. Avec -Official, le pack d'interface est signé par la clé officielle
(variable CDPLAT_IN3D_PACK_KEY) et contrôlé avec keys\interface_pack_officielle.pub.

Prérequis : JDK 17, SDK et NDK Android (par défaut sous %LOCALAPPDATA%\Android), vcpkg de Visual
Studio, et un build Windows existant dont cdpack.exe signe le pack (preset windows-msvc-release).

.PARAMETER Install
Installe puis lance l'application sur le téléphone relié.

.PARAMETER SkipNative
Ne recompile pas le code natif (Gradle et copies seulement).

.PARAMETER Release
Produit l'APK de diffusion au lieu de l'APK de débogage.

.PARAMETER Official
Signe le pack d'interface avec la clé officielle (diffusion).

.PARAMETER OutFile
Copie l'APK produit à cet emplacement.

.EXAMPLE
.\tools\android\build_android.ps1 -Install
#>
param(
    [switch]$Install,
    [switch]$SkipNative,
    [switch]$Release,
    [switch]$Official,
    [string]$OutFile,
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
        $packKey = if ($Official) { 'officielle' } else { 'developpement' }
        if ($Official -and (-not $env:CDPLAT_IN3D_PACK_KEY -or -not (Test-Path $env:CDPLAT_IN3D_PACK_KEY))) {
            throw 'La variable d''environnement CDPLAT_IN3D_PACK_KEY doit désigner la clé privée officielle du pack d''interface.'
        }
        Invoke-Tool cmake @('--preset', $preset, "-DCDP_UI_PACK_KEY=$packKey")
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
    # Styles et textes communs, avec leur liste : les assets d'un APK ne se parcourent pas
    $styles = Join-Path $assets 'styles'
    if (Test-Path $styles) { Remove-Item $styles -Recurse -Force }
    Copy-Item (Join-Path $buildDir 'styles') $styles -Recurse
    $names = Get-ChildItem $styles -Recurse -File |
        ForEach-Object { $_.FullName.Substring($styles.Length + 1).Replace('\', '/') } | Sort-Object
    [IO.File]::WriteAllText((Join-Path $styles 'liste.txt'), ($names -join "`n") + "`n")
    if ($Official) {
        $version = (Select-String -Path (Join-Path $root 'CMakeLists.txt') -Pattern '^project\(\S+\s+VERSION\s+(\d+\.\d+\.\d+)').Matches[0].Groups[1].Value
        $hostCdpack = Join-Path $root 'build\windows-msvc-release\cdpack.exe'
        Invoke-Tool $hostCdpack @('check', (Join-Path $assets 'interface.cdpack'), '--pub',
                                  (Join-Path $root 'keys\interface_pack_officielle.pub'), '--version', $version)
    }
    Write-Host ("libmain.so : {0:N1} Mo" -f ((Get-Item (Join-Path $jni 'libmain.so')).Length / 1MB))

    Write-Step 'APK (Gradle)'
    $sdkProperty = $sdk.Replace('\', '/')
    [IO.File]::WriteAllText((Join-Path $root 'android\local.properties'), "sdk.dir=$sdkProperty`n")
    Push-Location (Join-Path $root 'android')
    $task = if ($Release) { 'assembleRelease' } else { 'assembleDebug' }
    if ($Release) {
        # Magasin de clés de diffusion : variable d'environnement, à défaut l'emplacement habituel
        $defaultKeystore = 'D:\Documents\ne_pas_supprimer\fob_plat_in3D_android.key'
        if (-not $env:CDPLAT_IN3D_ANDROID_KEYSTORE -and (Test-Path $defaultKeystore)) {
            $env:CDPLAT_IN3D_ANDROID_KEYSTORE = $defaultKeystore
        }
        if ($env:CDPLAT_IN3D_ANDROID_KEYSTORE) {
            if (-not (Test-Path $env:CDPLAT_IN3D_ANDROID_KEYSTORE)) {
                throw "Magasin de clés introuvable : $($env:CDPLAT_IN3D_ANDROID_KEYSTORE)"
            }
            # Mot de passe : jamais écrit dans un fichier ; demandé ici s'il n'est pas déjà dans
            # l'environnement (le processus seul le garde)
            if (-not $env:CDPLAT_IN3D_ANDROID_STORE_PASSWORD) {
                $secure = Read-Host 'Mot de passe du magasin de clés Android' -AsSecureString
                $env:CDPLAT_IN3D_ANDROID_STORE_PASSWORD =
                    [Runtime.InteropServices.Marshal]::PtrToStringBSTR(
                        [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure))
            }
            # Alias : celui de l'environnement, sinon l'unique entrée du magasin
            if (-not $env:CDPLAT_IN3D_ANDROID_KEY_ALIAS) {
                $keytool = Join-Path $env:JAVA_HOME 'bin\keytool.exe'
                $listing = & $keytool -list -keystore $env:CDPLAT_IN3D_ANDROID_KEYSTORE `
                    '-storepass:env' CDPLAT_IN3D_ANDROID_STORE_PASSWORD 2>&1
                if ($LASTEXITCODE -ne 0) { throw 'Magasin de clés illisible : mot de passe incorrect ?' }
                $aliases = @($listing | ForEach-Object { if ("$_" -match '^([^,\s][^,]*),\s.*(PrivateKeyEntry|trustedCertEntry)') { $Matches[1] } })
                if ($aliases.Count -ne 1) {
                    throw 'Plusieurs alias (ou aucun) dans le magasin : définissez CDPLAT_IN3D_ANDROID_KEY_ALIAS.'
                }
                $env:CDPLAT_IN3D_ANDROID_KEY_ALIAS = $aliases[0]
            }
            Write-Host "Signature de l'APK : magasin $($env:CDPLAT_IN3D_ANDROID_KEYSTORE), alias $($env:CDPLAT_IN3D_ANDROID_KEY_ALIAS)"
        }
        else {
            Write-Warning 'Aucun magasin de clés Android : l''APK est signé par la clé de débogage de cette machine.'
        }
    }
    try { Invoke-Tool (Join-Path (Get-Location) 'gradlew.bat') @('--no-daemon', $task) }
    finally { Pop-Location }
    $apk = if ($Release) { Join-Path $root 'android\app\build\outputs\apk\release\app-release.apk' }
           else { Join-Path $root 'android\app\build\outputs\apk\debug\app-debug.apk' }
    if ($OutFile) {
        New-Item -ItemType Directory -Force (Split-Path $OutFile -Parent) | Out-Null
        Copy-Item $apk $OutFile -Force
        $apk = $OutFile
    }
    Write-Host ("APK : {0} ({1:N1} Mo)" -f $apk, ((Get-Item $apk).Length / 1MB)) -ForegroundColor Green

    if ($Install) {
        Write-Step 'Installation sur le téléphone'
        Invoke-Tool $adb @('install', '-r', $apk)
        Invoke-Tool $adb @('shell', 'am', 'start', '-n', "$package/.CdplatActivity")
    }
}
finally { Pop-Location }

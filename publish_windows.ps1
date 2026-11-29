#Requires -Version 7.0
<#
.SYNOPSIS
Construit le setup.exe d'Interface LCD et, avec -Publish, le publie dans le dépôt des versions.

.DESCRIPTION
1. Compile la version Release (MSVC, CMake, vcpkg).
2. Assemble les fichiers avec cmake --install.
3. Fabrique le setup.exe avec NSIS, un zip portable et SHA256SUMS.txt dans dist\<version>\.
4. Avec -Publish : crée la release v<version> dans le dépôt des versions, y joint
   les trois fichiers et met à jour son README.

Sans -Publish, rien n'est envoyé sur GitHub.

.PARAMETER Version
Version x.y.z. Par défaut, celle de CMakeLists.txt.

.PARAMETER Publish
Publie sur GitHub. Exige un arbre de travail propre et un commit déjà poussé.

.PARAMETER PreRelease
Marque la release comme pré-version.

.PARAMETER Replace
Remplace les fichiers d'une release existante de même version, construite à partir
du même commit ou non. Sans ce commutateur, une release existante n'est jamais modifiée.

.PARAMETER CreateRepo
Crée le dépôt des versions (toujours privé) s'il n'existe pas.

.PARAMETER PerUser
Setup d'essai installable sans droits administrateur (non publiable).

.PARAMETER SkipBuild
Réutilise le build Release existant (non publiable).

.EXAMPLE
.\publish_windows.ps1
.EXAMPLE
.\publish_windows.ps1 -Publish -PreRelease
#>
[CmdletBinding()]
param(
    [ValidatePattern('^\d+\.\d+\.\d+$')][string]$Version,
    [switch]$Publish,
    [switch]$PreRelease,
    [switch]$Replace,
    [switch]$CreateRepo,
    [switch]$PerUser,
    [switch]$SkipBuild,
    [ValidatePattern('^[\w.-]+/[\w.-]+$')][string]$ReleasesRepo = 'Postman78000/CDPlat-in-Releases'
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = $PSScriptRoot
$preset = 'windows-msvc-release'
$buildDir = Join-Path $root "build\$preset"

function Write-Step([string]$text) { Write-Host "`n== $text" -ForegroundColor Cyan }

function Invoke-Tool {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Échec ($LASTEXITCODE) : $Program $($Arguments -join ' ')" }
}

# Environnement MSVC x64, CMake, Ninja et vcpkg fournis par Visual Studio
function Import-VisualStudio {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { throw 'Visual Studio ou Build Tools 2022 introuvable (vswhere absent).' }
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw 'Charge de travail C++ (MSVC x64) introuvable.' }
    $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    # Un fichier .cmd évite les guillemets imbriqués passés à cmd.exe
    $helper = Join-Path ([IO.Path]::GetTempPath()) "vsenv-$PID.cmd"
    Set-Content $helper "@echo off`r`ncall `"$vcvars`" >nul 2>&1`r`nif errorlevel 1 exit /b 1`r`nset" -Encoding oem
    try {
        $environment = & $env:ComSpec /d /c $helper
        if ($LASTEXITCODE -ne 0) { throw 'vcvars64.bat a échoué.' }
    }
    finally {
        Remove-Item $helper -ErrorAction SilentlyContinue
    }
    foreach ($line in $environment) {
        if ($line -match '^([^=]+)=(.*)$') { [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2]) }
    }
    $env:VCPKG_ROOT = Join-Path $vs 'VC\vcpkg'
}

function Find-MakeNsis {
    $command = Get-Command makensis.exe -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    foreach ($candidate in "${env:ProgramFiles(x86)}\NSIS\makensis.exe", "$env:ProgramFiles\NSIS\makensis.exe") {
        if (Test-Path $candidate) { return $candidate }
    }
    throw 'NSIS introuvable. Installez-le : winget install --id NSIS.NSIS --exact'
}

# Texte inséré dans un script NSIS : le signe $ doit être doublé
function ConvertTo-NsisText([string]$text) { $text.Replace('$', '$$') }

function Write-NsisFileLists {
    param([string]$Stage, [string]$InstallList, [string]$UninstallList)
    $files = Get-ChildItem $Stage -Recurse -File | Sort-Object FullName
    $install = [System.Collections.Generic.List[string]]::new()
    $uninstall = [System.Collections.Generic.List[string]]::new()
    foreach ($group in $files | Group-Object DirectoryName | Sort-Object Name) {
        $relative = [IO.Path]::GetRelativePath($Stage, $group.Name)
        $target = if ($relative -eq '.') { '$INSTDIR' } else { '$INSTDIR\' + (ConvertTo-NsisText $relative) }
        $install.Add("SetOutPath `"$target`"")
        foreach ($file in $group.Group) {
            $install.Add("File `"$(ConvertTo-NsisText $file.FullName)`"")
            $uninstall.Add("Delete `"$target\$(ConvertTo-NsisText $file.Name)`"")
        }
    }
    # Dossiers les plus profonds d'abord ; RMDir ne retire que les dossiers vides
    Get-ChildItem $Stage -Recurse -Directory |
        Sort-Object { $_.FullName.Length } -Descending |
        ForEach-Object {
            $uninstall.Add("RMDir `"`$INSTDIR\$(ConvertTo-NsisText ([IO.Path]::GetRelativePath($Stage, $_.FullName)))`"")
        }
    $utf8 = [Text.UTF8Encoding]::new($true)
    [IO.File]::WriteAllLines($InstallList, $install, $utf8)
    [IO.File]::WriteAllLines($UninstallList, $uninstall, $utf8)
}

# --------------------------------------------------------------------------
# Version et contrôles préalables à une publication
# --------------------------------------------------------------------------
if (-not $Version) {
    $match = Select-String -Path (Join-Path $root 'CMakeLists.txt') -Pattern '^project\(\S+\s+VERSION\s+(\d+\.\d+\.\d+)'
    if (-not $match) { throw 'Version introuvable dans CMakeLists.txt ; utilisez -Version.' }
    $Version = $match.Matches[0].Groups[1].Value
}
$tag = "v$Version"

$commit = (& git -C $root rev-parse HEAD)
if ($LASTEXITCODE -ne 0) { throw 'Dépôt git introuvable.' }

if ($Publish) {
    if ($PerUser -or $SkipBuild) { throw '-Publish est incompatible avec -PerUser et -SkipBuild.' }
    if (& git -C $root status --porcelain) {
        throw 'Arbre de travail modifié : commitez avant de publier, pour que la version corresponde à un commit.'
    }
    & git -C $root fetch --quiet
    if (-not (& git -C $root branch --remotes --contains $commit)) {
        throw "Le commit $($commit.Substring(0,7)) n'est pas poussé sur GitHub : faites git push."
    }
    if (-not (Get-Command gh -ErrorAction SilentlyContinue)) { throw 'GitHub CLI (gh) introuvable.' }
    & gh auth status *> $null
    if ($LASTEXITCODE -ne 0) { throw 'Non connecté à GitHub : gh auth login' }
}

$makensis = Find-MakeNsis

# --------------------------------------------------------------------------
# Compilation et assemblage
# --------------------------------------------------------------------------
Push-Location $root
try {
    Write-Step "Interface LCD $Version (commit $($commit.Substring(0,7)))"
    Import-VisualStudio
    if (-not $SkipBuild) {
        Write-Step 'Compilation Release'
        Invoke-Tool cmake @('--preset', $preset)
        Invoke-Tool cmake @('--build', '--preset', $preset)
    }

    Write-Step 'Assemblage des fichiers'
    $dist = Join-Path $root "dist\$Version"
    $stage = Join-Path $dist 'stage'
    # Seuls des dossiers et fichiers produits par ce script sont recréés
    if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
    New-Item -ItemType Directory -Force $dist | Out-Null
    Invoke-Tool cmake @('--install', $buildDir, '--prefix', $stage)

    foreach ($required in 'cdplayer.exe', 'plugins\player_champagne_web.dll', 'web\index.html',
                          'web\assets\ressources.json', 'libcurl.dll', 'fftw3.dll', 'vcruntime140.dll') {
        if (-not (Test-Path (Join-Path $stage $required))) { throw "Fichier manquant dans le paquet : $required" }
    }

    Write-Step 'Création du setup.exe'
    $installList = Join-Path $dist 'files.nsh'
    $uninstallList = Join-Path $dist 'unfiles.nsh'
    Write-NsisFileLists -Stage $stage -InstallList $installList -UninstallList $uninstallList

    $suffix = if ($PerUser) { '-essai-utilisateur' } else { '' }
    $setup = Join-Path $dist "InterfaceLCD-$Version-win64-setup$suffix.exe"
    $zip = Join-Path $dist "InterfaceLCD-$Version-win64-portable.zip"
    $nsisArguments = @('/V2', '/WX', '/INPUTCHARSET', 'UTF8', "/DVERSION=$Version", "/DOUTFILE=$setup",
                       "/DFILES_NSH=$installList", "/DUNFILES_NSH=$uninstallList")
    if ($PerUser) { $nsisArguments += '/DPERUSER' }
    $nsisArguments += Join-Path $root 'installer\interface-lcd.nsi'
    Invoke-Tool $makensis $nsisArguments

    if (Test-Path $zip) { Remove-Item $zip -Force }
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -CompressionLevel Optimal

    $sums = Join-Path $dist 'SHA256SUMS.txt'
    $lines = foreach ($file in $setup, $zip) {
        '{0}  {1}' -f (Get-FileHash $file -Algorithm SHA256).Hash.ToLower(), (Split-Path $file -Leaf)
    }
    # Fins de ligne LF : « sha256sum -c » refuse les retours chariot
    [IO.File]::WriteAllText($sums, (($lines -join "`n") + "`n"))

    foreach ($file in $setup, $zip, $sums) {
        Write-Host ('  {0}  ({1:N0} Ko)' -f $file, ((Get-Item $file).Length / 1KB))
    }
}
finally {
    Pop-Location
}

if (-not $Publish) {
    Write-Host "`nRien n'a été publié (ajoutez -Publish pour envoyer sur GitHub)." -ForegroundColor Yellow
    return
}

# --------------------------------------------------------------------------
# Publication dans le dépôt des versions
# --------------------------------------------------------------------------
Write-Step "Publication dans $ReleasesRepo"

# Auteur des commits : adresse « noreply » de GitHub, sans e-mail personnel
$account = (& gh api user) | ConvertFrom-Json
if ($LASTEXITCODE -ne 0) { throw 'Impossible de lire le compte GitHub.' }
$author = @{
    name  = if ($account.name) { $account.name } else { $account.login }
    email = '{0}+{1}@users.noreply.github.com' -f $account.id, $account.login
}

function Set-RepositoryFile {
    param([string]$Path, [string]$Content, [string]$Message)
    $existing = & gh api "repos/$ReleasesRepo/contents/$Path" 2>$null
    $body = @{
        message   = $Message
        content   = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($Content))
        author    = $author
        committer = $author
    }
    if ($LASTEXITCODE -eq 0) {
        $current = $existing | ConvertFrom-Json
        if (($current.content -replace '\s', '') -eq $body.content) { return }
        $body.sha = $current.sha
    }
    $body | ConvertTo-Json -Depth 4 | & gh api --method PUT "repos/$ReleasesRepo/contents/$Path" --input - | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Écriture de $Path impossible." }
}

$repositoryJson = & gh repo view $ReleasesRepo --json visibility,isEmpty 2>$null
if ($LASTEXITCODE -ne 0) {
    if (-not $CreateRepo) { throw "Dépôt $ReleasesRepo introuvable. Ajoutez -CreateRepo pour le créer (privé)." }
    Invoke-Tool gh @('repo', 'create', $ReleasesRepo, '--private',
                     '--description', 'Versions installables d''Interface LCD')
    $repositoryJson = & gh repo view $ReleasesRepo --json visibility,isEmpty
}
$repository = $repositoryJson | ConvertFrom-Json
if ($repository.visibility -ne 'PRIVATE') {
    Write-Warning "Le dépôt $ReleasesRepo est $($repository.visibility). FFTW est sous licence GPL : vérifiez que le code source et la licence sont proposés avec les binaires."
}

& gh release view $tag -R $ReleasesRepo *> $null
$releaseExists = $LASTEXITCODE -eq 0
if ($releaseExists -and -not $Replace) {
    throw "La release $tag existe déjà. Changez de version, ou ajoutez -Replace pour remplacer ses fichiers."
}

$setupName = Split-Path $setup -Leaf
$notes = @"
## Interface LCD $Version pour Windows 64 bits

| Fichier | Usage |
|---|---|
| ``$setupName`` | Installation (droits administrateur) |
| ``$(Split-Path $zip -Leaf)`` | Version portable : extraire puis lancer ``cdplayer.exe`` |
| ``SHA256SUMS.txt`` | Empreintes de contrôle |

Prérequis : Windows 10 ou 11, 64 bits, et le runtime Microsoft WebView2 (préinstallé sous Windows 11).
Le setup n'est pas signé : Windows SmartScreen peut afficher un avertissement.

### Limites connues
- La lecture d'un CD n'est pas encore validée sous Windows (``cd_probe.exe`` sert au diagnostic).
- La sortie audio n'a pas été testée.
- Bluetooth et télécommande infrarouge ne sont pas disponibles sous Windows.

### Composants tiers
libcurl (licence curl), zlib (licence zlib), FFTW (GPL v2 ou ultérieure), webview (MIT),
miniaudio (domaine public ou MIT-0), nlohmann/json (MIT), Microsoft WebView2 et runtime Visual C++.

Code source : commit ``$commit``.
"@

$readme = @"
# Versions d'Interface LCD

Installeurs du lecteur de CD Interface LCD. Le code source est dans un dépôt séparé.

## Dernière version publiée : $Version

[Télécharger la version $Version](https://github.com/$ReleasesRepo/releases/tag/$tag)

Prenez ``$setupName`` pour une installation, ou le zip pour une version portable.
Les limites connues et les empreintes SHA-256 accompagnent chaque version.

Toutes les versions : [releases](https://github.com/$ReleasesRepo/releases).
"@

# Une release exige au moins un commit : le README est écrit en premier
if ($repository.isEmpty) {
    Set-RepositoryFile -Path 'README.md' -Content "# Versions d'Interface LCD`n" -Message 'Initialisation du dépôt des versions'
}

$notesFile = Join-Path $dist 'release-notes.md'
[IO.File]::WriteAllText($notesFile, $notes)

if ($releaseExists) {
    Invoke-Tool gh @('release', 'upload', $tag, $setup, $zip, $sums, '-R', $ReleasesRepo, '--clobber')
    Invoke-Tool gh @('release', 'edit', $tag, '-R', $ReleasesRepo, '--notes-file', $notesFile)
}
else {
    $createArguments = @('release', 'create', $tag, $setup, $zip, $sums, '-R', $ReleasesRepo,
                         '--title', "Interface LCD $Version", '--notes-file', $notesFile)
    if ($PreRelease) { $createArguments += '--prerelease' }
    Invoke-Tool gh $createArguments
}

# Le README n'annonce la version qu'une fois ses fichiers en ligne
Set-RepositoryFile -Path 'README.md' -Content $readme -Message "Publication de la version $Version"

Write-Host "`nPublié : https://github.com/$ReleasesRepo/releases/tag/$tag" -ForegroundColor Green

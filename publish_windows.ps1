#Requires -Version 7.0
<#
.SYNOPSIS
Construit le setup.exe de CDPlat-in3D et, avec -Publish, le publie dans les releases GitHub.

.DESCRIPTION
0. Avec -Publish : commite les modifications en cours, récupère (rebase) et pousse le tout.
1. Compile la version Release (MSVC, CMake, vcpkg).
2. Assemble les fichiers avec cmake --install.
3. Fabrique le setup.exe avec NSIS, un zip portable et SHA256SUMS.txt dans dist\<version>\.
   Construit aussi l'APK Android (arm64) si le NDK est installé (voir -NoAndroid).
4. Avec -Publish : crée la release v<version> sur le commit compilé, y joint les
   fichiers (setup, zip, APK, sommes) et met à jour la section « version » du README.

Sans -Publish, rien n'est envoyé sur GitHub.

.PARAMETER Version
Version x.y.z. Par défaut, celle de CMakeLists.txt. Avec -Publish (sans -Replace),
si cette version est déjà dépassée ou publiée, le numéro de correctif suivant la
dernière release est choisi, puis inscrit dans CMakeLists.txt et vcpkg.json,
commité et poussé. Une version augmentée à la main est conservée.

.PARAMETER Publish
Publie sur GitHub. Exige un arbre de travail propre et un commit déjà poussé.

.PARAMETER PreRelease
Marque la release comme pré-version.

.PARAMETER Replace
Remplace les fichiers d'une release existante de même version, construite à partir
du même commit ou non. Sans ce commutateur, une release existante n'est jamais modifiée.

.PARAMETER NoNotify
Ne prévient pas les collaborateurs du dépôt. Par défaut, une nouvelle release (hors
-Replace) cite en fin de notes les collaborateurs de -ReleasesRepo, ce qui leur envoie
une notification GitHub ; un échec de cette étape n'annule pas la publication.

.PARAMETER NoAndroid
Ne construit pas l'APK Android. Par défaut, il est construit (tools\android\build_android.ps1
-Release -Official) quand le NDK Android est installé, puis joint à la release avec les fichiers
Windows. Signature : magasin de clés des variables CDPLAT_IN3D_ANDROID_KEYSTORE,
CDPLAT_IN3D_ANDROID_STORE_PASSWORD, CDPLAT_IN3D_ANDROID_KEY_ALIAS et CDPLAT_IN3D_ANDROID_KEY_PASSWORD
(voir android\app\build.gradle) ; sans elles, la clé de débogage de la machine signe l'APK.

.PARAMETER CreateRepo
Crée le dépôt désigné par -ReleasesRepo (toujours privé) s'il n'existe pas.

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
    [switch]$NoNotify,
    [switch]$NoAndroid,
    [switch]$PerUser,
    [switch]$SkipBuild,
    [ValidatePattern('^[\w.-]+/[\w.-]+$')][string]$ReleasesRepo = 'Postman78000/CDPlat-in3D'
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$root = $PSScriptRoot
$preset = 'windows-msvc-release'
$buildDir = Join-Path $root "build\$preset"

function Write-Step([string]$text) { Write-Host "`n== $text" -ForegroundColor Cyan }

# Chemin de la clé privée officielle de signature du pack d'interface : demandé d'entrée,
# pour échouer tout de suite plutôt qu'après les étapes git. Entrée seule conserve la valeur
# déjà définie. La variable ne vit que dans ce processus (rien n'est écrit ni journalisé).
$prompt = 'Chemin de la clé privée de signature du pack (CDPLAT_IN3D_PACK_KEY)'
if ($env:CDPLAT_IN3D_PACK_KEY) { $prompt += ' [Entrée = valeur actuelle]' }
$keyInput = (Read-Host $prompt).Trim().Trim('"')
if ($keyInput) { $env:CDPLAT_IN3D_PACK_KEY = $keyInput }
if (-not $env:CDPLAT_IN3D_PACK_KEY -or -not (Test-Path -LiteralPath $env:CDPLAT_IN3D_PACK_KEY)) {
    throw 'CDPLAT_IN3D_PACK_KEY doit désigner un fichier existant (clé privée officielle de signature du pack d''interface).'
}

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
    # Le code de retour de vcvars64.bat n'est pas fiable (un avertissement de vswhere suffit à le
    # rendre non nul) : l'environnement produit est vérifié à la place. La sortie de vcvars64.bat
    # est conservée pour être affichée en cas d'échec
    Set-Content $helper "@echo off`r`ncall `"$vcvars`" 2>&1`r`necho ===ENV===`r`nset" -Encoding oem
    # vcvars64.bat échoue (« La ligne entrée est trop longue ») quand le PATH dépasse la limite de
    # cmd.exe : il est allégé (doublons et dossiers absents retirés) pour la durée de l'appel
    $savedPath = $env:PATH
    $seen = @{}
    $short = foreach ($directory in ($env:PATH -split ';')) {
        $key = $directory.TrimEnd('').ToLowerInvariant()
        if ($directory -and -not $seen.ContainsKey($key) -and (Test-Path -LiteralPath $directory)) {
            $seen[$key] = $true
            $directory
        }
    }
    $env:PATH = $short -join ';'
    try {
        $all = @(& $env:ComSpec /d /c $helper 2>&1 | ForEach-Object { "$_" })
    }
    finally {
        $env:PATH = $savedPath
        Remove-Item $helper -ErrorAction SilentlyContinue
    }
    $marker = [array]::IndexOf($all, '===ENV===')
    $environment = if ($marker -ge 0) { $all[($marker + 1)..($all.Count - 1)] } else { @() }
    if (-not ($environment | Where-Object { $_ -match '^VCINSTALLDIR=.+' })) {
        $log = ($all | Select-Object -First 15) -join [Environment]::NewLine
        throw "vcvars64.bat a échoué (environnement MSVC non initialisé) : $vcvars$([Environment]::NewLine)$log"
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

# Version du projet si elle dépasse toutes les versions publiées, sinon le
# correctif qui suit la plus haute
function Get-NextVersion([version]$Project, [version[]]$Released) {
    $latest = $Released | Sort-Object -Descending | Select-Object -First 1
    if (-not $latest -or $Project -gt $latest) { return "$Project" }
    '{0}.{1}.{2}' -f $latest.Major, $latest.Minor, ($latest.Build + 1)
}

function Get-ReleasedVersions {
    $json = & gh release list -R $ReleasesRepo --limit 1000 --json tagName 2>&1
    if ($LASTEXITCODE -ne 0) {
        # Dépôt pas encore créé : aucune version publiée
        if ($CreateRepo -and "$json" -match 'Could not resolve to a Repository') { return }
        throw "Lecture des releases de $ReleasesRepo impossible : $json"
    }
    foreach ($release in "$json" | ConvertFrom-Json) {
        if ($release.tagName -match '^v(\d+\.\d+\.\d+)$') { [version]$Matches[1] }
    }
}

# Remplace le seul numéro de version, sans toucher au reste du fichier
function Set-FileVersion([string]$Path, [string]$Pattern, [string]$NewVersion) {
    $content = [IO.File]::ReadAllText($Path)
    $regex = [regex]::new($Pattern, [Text.RegularExpressions.RegexOptions]::Multiline)
    if (-not $regex.IsMatch($content)) { throw "Numéro de version introuvable dans $Path." }
    [IO.File]::WriteAllText($Path, $regex.Replace($content, "`${1}$NewVersion", 1))
}

# Remplace la section délimitée par les repères, ou l'ajoute à la fin
function Update-ReadmeSection([string]$Readme, [string]$Section) {
    $regex = [regex]::new('<!-- version:debut -->.*?<!-- version:fin -->',
                          [Text.RegularExpressions.RegexOptions]::Singleline)
    if (-not $regex.IsMatch($Readme)) { return $Readme.TrimEnd() + "`n`n$Section`n" }
    $regex.Replace($Readme, [Text.RegularExpressions.MatchEvaluator] { $Section }, 1)
}

# --------------------------------------------------------------------------
# Version et contrôles préalables à une publication
# --------------------------------------------------------------------------
$automaticVersion = -not $Version
if ($automaticVersion) {
    $match = Select-String -Path (Join-Path $root 'CMakeLists.txt') -Pattern '^project\(\S+\s+VERSION\s+(\d+\.\d+\.\d+)'
    if (-not $match) { throw 'Version introuvable dans CMakeLists.txt ; utilisez -Version.' }
    $Version = $match.Matches[0].Groups[1].Value
}

$commit = (& git -C $root rev-parse HEAD)
if ($LASTEXITCODE -ne 0) { throw 'Dépôt git introuvable.' }

if ($Publish) {
    if ($PerUser -or $SkipBuild) { throw '-Publish est incompatible avec -PerUser et -SkipBuild.' }
    # Les modifications en cours sont commitées puis tout est poussé, pour publier le dernier état
    if (& git -C $root status --porcelain) {
        Write-Step 'Commit des modifications en cours'
        Invoke-Tool git @('-C', $root, 'add', '-A')
        Invoke-Tool git @('-C', $root, 'commit', '--quiet', '-m', 'Modifications avant publication')
    }
    Invoke-Tool git @('-C', $root, 'pull', '--quiet', '--rebase')
    Invoke-Tool git @('-C', $root, 'push', '--quiet')
    $commit = (& git -C $root rev-parse HEAD)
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

# Vérifié avant tout changement de version
$makensis = Find-MakeNsis

# -Replace vise une release existante : la version n'est alors pas incrémentée
if ($Publish -and $automaticVersion -and -not $Replace) {
    $next = Get-NextVersion -Project $Version -Released @(Get-ReleasedVersions)
    if ($next -ne $Version) {
        Write-Step "Passage de la version $Version à $next"
        & git -C $root symbolic-ref --quiet HEAD *> $null
        if ($LASTEXITCODE -ne 0) { throw 'HEAD détachée : placez-vous sur une branche avant de publier.' }
        Set-FileVersion (Join-Path $root 'CMakeLists.txt') '^(project\(\S+\s+VERSION\s+)\d+\.\d+\.\d+' $next
        Set-FileVersion (Join-Path $root 'vcpkg.json') '^(\s*"version"\s*:\s*")\d+\.\d+\.\d+' $next
        Invoke-Tool git @('-C', $root, 'commit', '--quiet', '-m', "Version $next", '--', 'CMakeLists.txt', 'vcpkg.json')
        Invoke-Tool git @('-C', $root, 'push', '--quiet')
        $commit = (& git -C $root rev-parse HEAD)
        $Version = $next
    }
}
$tag = "v$Version"

# --------------------------------------------------------------------------
# Compilation et assemblage
# --------------------------------------------------------------------------
Push-Location $root
try {
    Write-Step "CDPlat-in3D $Version (commit $($commit.Substring(0,7)))"
    # Signature officielle du pack d'interface (EF-SIG-08) : contrôle avant toute compilation.
    # Le chemin de la clé privée n'est écrit nulle part (ni journal, ni fichier livré)
    $officialPublicKey = Join-Path $root 'keys\interface_pack_officielle.pub'
    if (-not (Test-Path $officialPublicKey)) {
        throw "keys\interface_pack_officielle.pub est absente. Produisez la paire avec « cdpack keygen -o <préfixe> », commitez la clé publique et gardez la clé privée hors du dépôt."
    }
    if (-not $env:CDPLAT_IN3D_PACK_KEY -or -not (Test-Path $env:CDPLAT_IN3D_PACK_KEY)) {
        throw 'La variable d''environnement CDPLAT_IN3D_PACK_KEY doit désigner la clé privée officielle de signature du pack d''interface.'
    }
    Import-VisualStudio
    if (-not $SkipBuild) {
        Write-Step 'Compilation Release'
        Invoke-Tool cmake @('--preset', $preset, '-DCDP_UI_PACK_KEY=officielle')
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
                          'web\assets\ressources.json', 'web\assets\ressources_compact.json', 'libcurl.dll', 'fftw3.dll', 'vcruntime140.dll',
                          'plugins\player_champagne_gles.dll', 'SDL3.dll', 'libEGL.dll',
                          'libGLESv2.dll', 'THIRD_PARTY.md', 'LICENSE-DejaVu.txt',
                          'libwebp.dll', 'LICENSE-libwebp.txt',
                          'web\assets\textures\metal_brosse_champagne_2048.png',
                          'web\assets\textures\metal_brosse_argent_2048.png',
                          'web\assets\textures\metal_brosse_noir_2048.png',
                          'web\assets\textures\metal_brosse_2048_normales.png',
                          'webradio_probe.exe', 'web\radio.html', 'web\radio.js',
                          'usb_probe.exe', 'web\usb.html', 'web\usb.js', 'web\usb.css',
                          'tag.dll', 'sqlite3.dll',
                          'web\assets\webradio.json', 'web\assets\messages\fr.json',
                          'LICENSE-FFmpeg.txt', 'interface.cdpack', 'interface.cdpack.sha256',
                          'plugins\interface_unifiee.dll', 'styles\champagne\style.json', 'styles\commun\cd.json') {
        if (-not (Test-Path (Join-Path $stage $required))) { throw "Fichier manquant dans le paquet : $required" }
    }

    Write-Step 'Contrôle de la signature du pack d''interface'
    Invoke-Tool (Join-Path $buildDir 'cdpack.exe') @('check', (Join-Path $stage 'interface.cdpack'),
                                                     '--pub', $officialPublicKey, '--version', $Version)

    Write-Step 'Contrôle des codecs fournis (aucun AAC)'
    foreach ($library in 'avformat-*.dll', 'avcodec-*.dll', 'avutil-*.dll', 'swresample-*.dll') {
        if (-not (Get-ChildItem $stage -Filter $library)) { throw "Fichier manquant dans le paquet : $library" }
    }
    $forbidden = Get-ChildItem $stage -Recurse -File | Where-Object { $_.Name -match 'fdk|faad|aacdec|aacenc' }
    if ($forbidden) { throw "Bibliothèque AAC dans le paquet : $($forbidden.Name -join ', ')" }
    # Le contrôle s'exécute avec les DLL du paquet, et elles seules : il est
    # copié à part, le dossier du paquet venant en tête de la recherche
    $checkDir = Join-Path $dist 'controle-codecs'
    New-Item -ItemType Directory -Force $checkDir | Out-Null
    Copy-Item (Join-Path $buildDir 'test_codecs_fournis.exe') $checkDir -Force
    $previousPath = $env:PATH
    try {
        $env:PATH = "$stage;$env:SystemRoot\System32"
        Invoke-Tool (Join-Path $checkDir 'test_codecs_fournis.exe') @()
    }
    finally { $env:PATH = $previousPath }

    Write-Step 'Création du setup.exe'
    $installList = Join-Path $dist 'files.nsh'
    $uninstallList = Join-Path $dist 'unfiles.nsh'
    Write-NsisFileLists -Stage $stage -InstallList $installList -UninstallList $uninstallList

    $suffix = if ($PerUser) { '-essai-utilisateur' } else { '' }
    $setup = Join-Path $dist "CDPlat-in3D-$Version-win64-setup$suffix.exe"
    $zip = Join-Path $dist "CDPlat-in3D-$Version-win64-portable.zip"
    $nsisArguments = @('/V2', '/WX', '/INPUTCHARSET', 'UTF8', "/DVERSION=$Version", "/DOUTFILE=$setup",
                       "/DFILES_NSH=$installList", "/DUNFILES_NSH=$uninstallList")
    if ($PerUser) { $nsisArguments += '/DPERUSER' }
    $nsisArguments += Join-Path $root 'installer\cdplat-in3d.nsi'
    Invoke-Tool $makensis $nsisArguments

    if (Test-Path $zip) { Remove-Item $zip -Force }
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -CompressionLevel Optimal

    # APK Android (cahier Android EF-AND-06) : joint à la même release que les fichiers Windows.
    # Sans outils Android sur cette machine, la publication se fait sans APK, avec un avertissement
    $apk = $null
    $androidBuild = Join-Path $root 'tools\android\build_android.ps1'
    $androidTools = Join-Path $env:LOCALAPPDATA 'Android\Sdk\ndk'
    if ($NoAndroid -or $PerUser) {
        Write-Host 'APK Android : non construit (-NoAndroid ou -PerUser).'
    }
    elseif (-not (Test-Path $androidTools)) {
        Write-Warning "NDK Android introuvable ($androidTools) : release sans APK. Voir tools\android\build_android.ps1."
    }
    else {
        Write-Step 'APK Android'
        $apkPath = Join-Path $dist "CDPlat-in3D-$Version-android-arm64.apk"
        $androidArguments = @('-NoProfile', '-File', $androidBuild, '-Release', '-Official', '-OutFile', $apkPath)
        if ($SkipBuild) { $androidArguments += '-SkipNative' }
        Invoke-Tool pwsh $androidArguments
        if (-not (Test-Path $apkPath)) { throw "APK introuvable : $apkPath" }
        $apk = $apkPath
    }
    $packages = @($setup, $zip) + @(if ($apk) { $apk })

    $sums = Join-Path $dist 'SHA256SUMS.txt'
    $lines = foreach ($file in $packages) {
        '{0}  {1}' -f (Get-FileHash $file -Algorithm SHA256).Hash.ToLower(), (Split-Path $file -Leaf)
    }
    # Fins de ligne LF : « sha256sum -c » refuse les retours chariot
    [IO.File]::WriteAllText($sums, (($lines -join "`n") + "`n"))

    foreach ($file in $packages + $sums) {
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
# Publication de la release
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
                     '--description', 'Versions installables de CDPlat-in3D')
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
# APK : ligne du tableau, section des notes et mention du README, seulement s'il est joint
$apkRow = ''
$apkNotes = ''
$apkReadme = ''
if ($apk) {
    $apkName = Split-Path $apk -Leaf
    $apkRow = "| ``$apkName`` | Android 9 ou plus récent, processeur 64 bits ARM : copier sur le téléphone puis l'ouvrir |`n"
    $apkNotes = @"

### Android (version préliminaire)
Tuner de radio Internet et lecteur USB seulement (pas de lecteur de CD). Après le téléchargement, autorisez l'installation depuis cette source quand Android le demande.
- Le téléphone en portrait utilise une mise en page dédiée ; en paysage, la mise en page standard.
- Pas encore de lecture en arrière-plan.
- Les clés USB ne sont pas détectées automatiquement : touchez l'onglet USB puis ajoutez le dossier de musique.
"@
    $apkReadme = "`nL'APK ``$apkName`` est la version Android (préliminaire).`n"
}
$notes = @"
## CDPlat-in3D $Version pour Windows 64 bits

| Fichier | Usage |
|---|---|
| ``$setupName`` | Installation (droits administrateur) |
| ``$(Split-Path $zip -Leaf)`` | Version portable : extraire puis lancer ``cdplayer.exe`` |
$apkRow| ``SHA256SUMS.txt`` | Empreintes de contrôle |

Prérequis : Windows 10 ou 11, 64 bits, et le runtime Microsoft WebView2 (préinstallé sous Windows 11).
Le setup n'est pas signé : Windows SmartScreen peut afficher un avertissement.

### Limites connues
- AAC : aucun décodeur n'est fourni. Les stations AAC utilisent celui de Windows ; sur une édition « N », installez le Media Feature Pack.
- Bureau à distance : Windows refuse par défaut l'accès au lecteur de CD dans une session Bureau à distance (l'afficheur indique « SESSION A DISTANCE »). Utilisez le PC directement. ``cd_probe.exe`` aide au diagnostic d'un lecteur.
- Bluetooth et télécommande infrarouge ne sont pas disponibles sous Windows.
- Lecteur USB : les pochettes en ligne (MusicBrainz, Cover Art Archive) exigent une adresse e-mail de contact, demandée à l'installation (``/USB_CONTACT=`` en installation silencieuse) ou réglée dans ``usb.json`` ; sans elle, seuls les pochettes locales et le cache servent. Non encore éprouvés sur matériel : clé USB physique, partage SMB réel et son sur toutes les cartes.
$apkNotes
### Composants tiers
libcurl (licence curl), zlib (licence zlib), FFTW (GPL v2 ou ultérieure), webview (MIT), TagLib (LGPL 2.1 ou MPL 1.1), SQLite (domaine public),
miniaudio (domaine public ou MIT-0), nlohmann/json (MIT), SDL3 (zlib), ANGLE (BSD-3-Clause),
GLM (MIT), libwebp (BSD-3-Clause), earcut.hpp (ISC), stb (MIT), FFmpeg (LGPL 2.1 ou ultérieure, liaison
dynamique, sans décodeur AAC), police DejaVu Sans Mono, Microsoft WebView2 et runtime
Visual C++. Détail dans ``THIRD_PARTY.md``.

Code source : commit ``$commit``.
"@

$readmeSection = @"
<!-- version:debut -->
## Dernière version publiée : $Version

[Télécharger la version $Version](https://github.com/$ReleasesRepo/releases/tag/$tag)

Prenez ``$setupName`` pour une installation, ou le zip pour une version portable.$apkReadme
Les limites connues et les empreintes SHA-256 accompagnent chaque version.

Toutes les versions : [releases](https://github.com/$ReleasesRepo/releases).
<!-- version:fin -->
"@
$readmeSection = $readmeSection.Replace("`r`n", "`n")

# Une release exige au moins un commit : le README est écrit en premier
if ($repository.isEmpty) {
    Set-RepositoryFile -Path 'README.md' -Content "# CDPlat-in3D`n" -Message 'Initialisation du dépôt des versions'
}

$notesFile = Join-Path $dist 'release-notes.md'
[IO.File]::WriteAllText($notesFile, $notes)

if ($releaseExists) {
    Invoke-Tool gh (@('release', 'upload', $tag) + $packages + @($sums, '-R', $ReleasesRepo, '--clobber'))
    Invoke-Tool gh @('release', 'edit', $tag, '-R', $ReleasesRepo, '--notes-file', $notesFile)
}
else {
    $createArguments = @('release', 'create', $tag) + $packages + @($sums, '-R', $ReleasesRepo,
                         '--target', $commit, '--title', "CDPlat-in3D $Version", '--notes-file', $notesFile)
    if ($PreRelease) { $createArguments += '--prerelease' }
    Invoke-Tool gh $createArguments
}

# Le README n'annonce la version qu'une fois ses fichiers en ligne
# Seule la section entre les repères est remplacée : le reste du README est conservé
$response = & gh api "repos/$ReleasesRepo/contents/README.md" 2>&1
if ($LASTEXITCODE -eq 0) {
    $readme = [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String(("$response" | ConvertFrom-Json).content))
}
elseif ("$response" -match 'HTTP 404') { $readme = "# CDPlat-in3D`n" }
else { throw "Lecture de README.md impossible : $response" }
Set-RepositoryFile -Path 'README.md' -Content (Update-ReadmeSection $readme $readmeSection) -Message "Publication de la version $Version"

# Notification des collaborateurs : leur citation dans les notes envoie une notification GitHub.
# Seulement après la publication complète, et jamais pour un simple remplacement de fichiers
if (-not $NoNotify -and -not $releaseExists) {
    try {
        $me = (& gh api user --jq '.login') 2>$null
        $people = @(& gh api "repos/$ReleasesRepo/collaborators" --paginate --jq '.[].login' 2>$null) |
            Where-Object { $_ -and $_ -ne $me }
        if ($LASTEXITCODE -ne 0) { throw 'liste des collaborateurs illisible (droits suffisants sur le dépôt ?)' }
        if ($people) {
            $mentions = ($people | ForEach-Object { "@$_" }) -join ' '
            [IO.File]::WriteAllText($notesFile, "$notes`n`n---`nVersion $Version disponible : $mentions`n")
            Invoke-Tool gh @('release', 'edit', $tag, '-R', $ReleasesRepo, '--notes-file', $notesFile)
            Write-Host "Collaborateurs prévenus : $mentions"
        }
        else { Write-Host 'Aucun autre collaborateur à prévenir.' }
    }
    catch { Write-Warning "Notification des collaborateurs impossible : $_" }
}

Write-Host "`nPublié : https://github.com/$ReleasesRepo/releases/tag/$tag" -ForegroundColor Green

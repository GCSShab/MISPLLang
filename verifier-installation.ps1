﻿<#
TONDEUR, Hervé, copyleft (c) 2027

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
#>

# =============================================================================
# verifier-installation.ps1 — Installation et contrôle complet de MISPLLang
#                             sous Windows (PowerShell 5.1+ / 7+).
#
# Vérifie (et installe avec -Install / --install) :
#   1. Java 21+ (JDK), Maven, LLVM (clang + llvm-as) et MinGW-w64 (cible gnu) ;
#   2. la construction du fat-jar Maven ;
#   3. la chaîne complète sur un programme inline (IR -> llvm-as -> EXE -> run) ;
#   4. la compilation/exécution des exemples samples/ ;
#   5. optionnellement (-Corpus / --corpus) l'analyse des 3 800 scripts d'examples/.
#
# Usage :
#   powershell -ExecutionPolicy Bypass -File .\verifier-installation.ps1 [-Install] [-Yes] [-Corpus] [-Help]
#   ou : .\verifier-installation.bat [--install] [--yes] [--corpus] [--help]
# =============================================================================

[CmdletBinding()]
param(
    [switch]$Install,
    [switch]$Yes,
    [switch]$Corpus,
    [switch]$Help,
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$ExtraArgs
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

function Show-Usage {
    @'
Usage : .\verifier-installation.ps1 [options]
   ou : .\verifier-installation.bat [options]

Options :
  -Install, --install   Installe automatiquement les prérequis manquants
                        (JDK 21, Maven, LLVM/clang/llvm-as, MinGW-w64)
                        via winget, Chocolatey ou Scoop.
  -Yes, -y, --yes       Mode non interactif (accepte automatiquement les
                        confirmations du gestionnaire de paquets).
  -Corpus, --corpus     Valide aussi la syntaxe des 3 800 scripts de examples/.
  -Help, -h, --help     Affiche cette aide.

Exemples :
  .\verifier-installation.bat
  .\verifier-installation.bat --install
  .\verifier-installation.bat --install --yes --corpus
'@ | Write-Host
}

if ($ExtraArgs) {
    foreach ($arg in $ExtraArgs) {
        switch ($arg.ToLowerInvariant()) {
            '--install' { $Install = $true }
            '-y'        { $Yes = $true }
            '--yes'     { $Yes = $true }
            '--corpus'  { $Corpus = $true }
            '-h'        { $Help = $true }
            '--help'    { $Help = $true }
            default {
                Write-Host "[KO] Option inconnue : $arg" -ForegroundColor Red
                Show-Usage
                exit 2
            }
        }
    }
}

if ($Help) {
    Show-Usage
    exit 0
}

function Write-Ok([string]$Message) {
    Write-Host "[OK] $Message" -ForegroundColor Green
}
function Write-Info([string]$Message) {
    Write-Host "[..] $Message" -ForegroundColor Cyan
}
function Write-Warn([string]$Message) {
    Write-Host "[!!] $Message" -ForegroundColor Yellow
}
function Fail([string]$Message) {
    Write-Host "[KO] $Message" -ForegroundColor Red
    exit 1
}

function Refresh-SessionPath {
    $machinePath = [Environment]::GetEnvironmentVariable('Path', 'Machine')
    $userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
    $parts = @()
    if ($machinePath) { $parts += $machinePath.Split(';') }
    if ($userPath)    { $parts += $userPath.Split(';') }
    $current = @()
    if ($env:Path) { $current = $env:Path.Split(';') }

    $merged = New-Object System.Collections.Generic.List[string]
    $seen = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
    foreach ($entry in ($current + $parts)) {
        if (-not [string]::IsNullOrWhiteSpace($entry)) {
            $trimmed = $entry.Trim()
            if ($seen.Add($trimmed)) {
                $merged.Add($trimmed)
            }
        }
    }
    $env:Path = ($merged -join ';')
}

function Add-PathIfExists([string]$Dir) {
    if ($Dir -and (Test-Path $Dir)) {
        $existing = $env:Path.Split(';')
        if ($existing -notcontains $Dir) {
            $env:Path = "$Dir;$env:Path"
        }
    }
}

function Probe-CommonToolPaths {
    Refresh-SessionPath

    $candidates = @(
        "$env:ProgramFiles\LLVM\bin",
        "${env:ProgramFiles(x86)}\LLVM\bin",
        "$env:LOCALAPPDATA\Programs\LLVM\bin",
        "$env:USERPROFILE\scoop\apps\llvm\current\bin",
        "$env:USERPROFILE\scoop\apps\maven\current\bin",
        "$env:USERPROFILE\scoop\apps\temurin21-jdk\current\bin",
        "C:\msys64\ucrt64\bin",
        "C:\msys64\mingw64\bin",
        "C:\ProgramData\chocolatey\bin"
    )
    foreach ($dir in $candidates) {
        Add-PathIfExists $dir
    }

    if ($env:JAVA_HOME) {
        Add-PathIfExists (Join-Path $env:JAVA_HOME 'bin')
    }

    # Recherche des JDK 21+ installés par Eclipse Adoptium / Microsoft / Oracle.
    $jdkRoots = @(
        "$env:ProgramFiles\Eclipse Adoptium",
        "$env:ProgramFiles\Microsoft",
        "$env:ProgramFiles\Java"
    )
    foreach ($root in $jdkRoots) {
        if (Test-Path $root) {
            Get-ChildItem -Path $root -Directory -ErrorAction SilentlyContinue |
                Where-Object { $_.Name -match '2[1-9]|jdk-2[1-9]' } |
                Sort-Object Name -Descending |
                ForEach-Object {
                    Add-PathIfExists (Join-Path $_.FullName 'bin')
                }
        }
    }

    # Recherche des paquets WinLibs (MinGW-w64) / Maven installés via WinGet.
    $wingetPkgs = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages'
    if (Test-Path $wingetPkgs) {
        Get-ChildItem -Path $wingetPkgs -Directory -Filter '*WinLibs*' -ErrorAction SilentlyContinue |
            ForEach-Object {
                $mingwBin = Get-ChildItem -Path $_.FullName -Directory -Recurse -Filter 'bin' -ErrorAction SilentlyContinue |
                    Where-Object { Test-Path (Join-Path $_.FullName 'gcc.exe') } |
                    Select-Object -First 1
                if ($mingwBin) { Add-PathIfExists $mingwBin.FullName }
            }
        Get-ChildItem -Path $wingetPkgs -Directory -Filter '*Maven*' -ErrorAction SilentlyContinue |
            ForEach-Object {
                $mvnBin = Get-ChildItem -Path $_.FullName -Directory -Recurse -Filter 'bin' -ErrorAction SilentlyContinue |
                    Where-Object { Test-Path (Join-Path $_.FullName 'mvn.cmd') } |
                    Select-Object -First 1
                if ($mvnBin) { Add-PathIfExists $mvnBin.FullName }
            }
    }
}

function Find-Tool([string]$Name, [string]$EnvOverride) {
    if ($EnvOverride -and (Test-Path $EnvOverride)) {
        return $EnvOverride
    }
    $cmd = Get-Command $Name -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($cmd) { return $cmd.Source }
    return $null
}

function Get-JavaMajorVersion([string]$JavaExe) {
    if (-not $JavaExe) { return 0 }
    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $output = (& $JavaExe -version 2>&1 | Select-Object -First 1 | Out-String)
    } finally {
        $ErrorActionPreference = $prevEap
    }
    if ($output -match '"(\d+)(\.\d+)?') {
        return [int]$Matches[1]
    }
    return 0
}

function Test-GnuToolchainAvailable {
    # MISPLLang cible par défaut x86_64-pc-windows-gnu sous Windows (nécessite MinGW-w64).
    $gcc = Get-Command 'gcc.exe' -ErrorAction SilentlyContinue
    if ($gcc) { return $true }
    if (Test-Path 'C:\msys64\ucrt64\bin\gcc.exe') { return $true }
    if (Test-Path 'C:\msys64\mingw64\bin\gcc.exe') { return $true }
    return $false
}

function Detect-PackageManager {
    foreach ($pm in @('winget', 'choco', 'scoop')) {
        if (Get-Command $pm -ErrorAction SilentlyContinue) {
            return $pm
        }
    }
    return $null
}

function Invoke-Checked([string]$Exe, [string[]]$Arguments, [string]$ErrorMessage) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) {
        Fail "$ErrorMessage (code de sortie : $LASTEXITCODE)"
    }
}

function Install-Prerequisites([bool]$NeedJava, [bool]$NeedMvn, [bool]$NeedLlvm, [bool]$NeedMingw) {
    $pm = Detect-PackageManager
    if (-not $pm) {
        Fail "Aucun gestionnaire de paquets Windows détecté (winget, choco ou scoop). Installez manuellement JDK 21, Maven, LLVM (clang/llvm-as) et MinGW-w64."
    }
    Write-Info "Installation des prérequis manquants via $pm..."

    switch ($pm) {
        'winget' {
            $common = @('install', '--source', 'winget')
            if ($Yes) { $common += @('--accept-source-agreements', '--accept-package-agreements', '--silent') }
            if ($NeedJava)  { Invoke-Checked 'winget' ($common + @('--id', 'EclipseAdoptium.Temurin.21.JDK', '-e')) "Échec d'installation de Temurin JDK 21" }
            if ($NeedMvn)   { Invoke-Checked 'winget' ($common + @('--id', 'Apache.Maven', '-e')) "Échec d'installation d'Apache Maven" }
            if ($NeedLlvm)  { Invoke-Checked 'winget' ($common + @('--id', 'LLVM.LLVM', '-e')) "Échec d'installation de LLVM (clang / llvm-as)" }
            if ($NeedMingw) { Invoke-Checked 'winget' ($common + @('--id', 'BrechtSanders.WinLibs.POSIX.UCRT', '-e')) "Échec d'installation de MinGW-w64 (WinLibs)" }
        }
        'choco' {
            $common = @('install')
            if ($Yes) { $common += '-y' }
            $pkgs = @()
            if ($NeedJava)  { $pkgs += 'temurin21' }
            if ($NeedMvn)   { $pkgs += 'maven' }
            if ($NeedLlvm)  { $pkgs += 'llvm' }
            if ($NeedMingw) { $pkgs += 'mingw' }
            if ($pkgs.Count -gt 0) {
                Invoke-Checked 'choco' ($common + $pkgs) "Échec d'installation via Chocolatey"
            }
        }
        'scoop' {
            $pkgs = @()
            if ($NeedJava)  { $pkgs += 'temurin21-jdk' }
            if ($NeedMvn)   { $pkgs += 'maven' }
            if ($NeedLlvm)  { $pkgs += 'llvm' }
            if ($NeedMingw) { $pkgs += 'mingw' }
            if ($pkgs.Count -gt 0) {
                if ($NeedJava) {
                    $prevEap = $ErrorActionPreference
                    $ErrorActionPreference = 'Continue'
                    try { & scoop bucket add java 2>$null | Out-Null } finally { $ErrorActionPreference = $prevEap }
                }
                Invoke-Checked 'scoop' (@('install') + $pkgs) "Échec d'installation via Scoop"
            }
        }
    }

    Probe-CommonToolPaths
}

$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root

$Work = Join-Path ([System.IO.Path]::GetTempPath()) ("mispl-check-" + [System.Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $Work -Force | Out-Null

try {
    Write-Host "=================================================================="
    Write-Host " Installation / vérification de l'environnement MISPLLang (Windows)"
    Write-Host "=================================================================="

    Probe-CommonToolPaths

    $javaExe   = Find-Tool 'java.exe' $null
    $javaMajor = Get-JavaMajorVersion $javaExe
    $mvnExe    = Find-Tool 'mvn.cmd' $null
    if (-not $mvnExe) { $mvnExe = Find-Tool 'mvn' $null }
    $clangExe  = Find-Tool 'clang.exe' $env:MISPL_CLANG
    $llvmAsExe = Find-Tool 'llvm-as.exe' $env:MISPL_LLVM_AS
    $hasMingw  = Test-GnuToolchainAvailable

    $needJava  = ($javaMajor -lt 21)
    $needMvn   = (-not $mvnExe)
    $needLlvm  = (-not $clangExe -or -not $llvmAsExe)
    $needMingw = (-not $hasMingw)

    if ($needJava -or $needMvn -or $needLlvm -or $needMingw) {
        if ($needJava)  { Write-Warn "JDK 21+ manquant (version détectée : $javaMajor)." }
        if ($needMvn)   { Write-Warn "Maven (mvn) manquant." }
        if (-not $clangExe)  { Write-Warn "clang.exe manquant." }
        if (-not $llvmAsExe) { Write-Warn "llvm-as.exe manquant." }
        if ($needMingw) { Write-Warn "Chaîne MinGW-w64 (gcc.exe / cible x86_64-pc-windows-gnu) manquante." }

        if ($Install) {
            Install-Prerequisites -NeedJava $needJava -NeedMvn $needMvn -NeedLlvm $needLlvm -NeedMingw $needMingw
            $javaExe   = Find-Tool 'java.exe' $null
            $javaMajor = Get-JavaMajorVersion $javaExe
            $mvnExe    = Find-Tool 'mvn.cmd' $null
            if (-not $mvnExe) { $mvnExe = Find-Tool 'mvn' $null }
            $clangExe  = Find-Tool 'clang.exe' $env:MISPL_CLANG
            $llvmAsExe = Find-Tool 'llvm-as.exe' $env:MISPL_LLVM_AS
            $hasMingw  = Test-GnuToolchainAvailable
        } else {
            Fail "Prérequis manquants. Relancez avec : .\verifier-installation.bat --install"
        }
    }

    if ($javaMajor -lt 21) { Fail "Java 21+ requis (version trouvée : $javaMajor)." }
    if (-not $mvnExe)      { Fail "Maven (mvn) introuvable." }
    if (-not $clangExe)    { Fail "clang.exe introuvable (installez LLVM ou définissez MISPL_CLANG)." }
    if (-not $llvmAsExe)   { Fail "llvm-as.exe introuvable (installez LLVM ou définissez MISPL_LLVM_AS)." }
    if (-not $hasMingw) {
        Write-Warn "MinGW-w64 non détecté : l'édition de liens .exe avec la cible par défaut (windows-gnu) pourrait échouer."
        Write-Warn "Installez WinLibs/MSYS2 ou passez --target x86_64-pc-windows-msvc si Visual Studio Build Tools est installé."
    }

    $env:MISPL_CLANG   = $clangExe
    $env:MISPL_LLVM_AS = $llvmAsExe

    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $javaVerLine = ((& $javaExe -version 2>&1 | Select-Object -First 1) -as [string]).Trim()
    } finally {
        $ErrorActionPreference = $prevEap
    }
    Write-Ok "$javaVerLine [$javaExe]"
    Write-Ok "$(& $mvnExe -version | Select-Object -First 1)"
    Write-Ok "$(& $clangExe --version | Select-Object -First 1) [$clangExe]"
    Write-Ok "$(& $llvmAsExe --version | Select-Object -First 1) [$llvmAsExe]"

    Write-Info "Construction du fat-jar Maven (tests inclus)..."
    & $mvnExe -o -q package
    if ($LASTEXITCODE -ne 0) {
        Write-Info "Construction hors-ligne impossible, nouvelle tentative en ligne..."
        Invoke-Checked $mvnExe @('-q', 'package') "Échec de la construction Maven"
    }

    $jarObj = Get-ChildItem -Path (Join-Path $Root 'target') -Filter 'MISPLLang-*.jar' -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -notlike '*-sources*' -and $_.Name -notlike 'original-*' } |
        Select-Object -First 1
    if (-not $jarObj) { Fail "Fat-jar absent après construction dans target\." }
    $jar = $jarObj.FullName
    Write-Ok "Jar : $jar"

    Write-Host ""
    Write-Host "=================================================================="
    Write-Host " Test bout-en-bout (programme inline)"
    Write-Host "=================================================================="
    $helloSrc = Join-Path $Work 'hello.mispl'
    @'
Message("controle installation");
INTEGER s;
s := 0;
WHILE s < 10 DO
  s := s + 1;
DONE;
RETURN s;
'@ | Set-Content -Path $helloSrc -Encoding UTF8

    Invoke-Checked $javaExe @('-jar', $jar, '-q', '-d', $Work, $helloSrc) "Échec de compilation du test inline"
    $helloLl = Join-Path $Work 'hello.ll'
    $helloBc = Join-Path $Work 'hello.bc'
    $helloExe = Join-Path $Work 'hello.exe'
    if (-not (Test-Path $helloLl))  { Fail "Le fichier .ll intermédiaire n'a pas été produit." }
    if (-not (Test-Path $helloExe)) { Fail "L'exécutable hello.exe n'a pas été produit." }

    Invoke-Checked $llvmAsExe @($helloLl, '-o', $helloBc) "Le .ll généré ne passe pas llvm-as"
    Write-Ok "IR validé par llvm-as"

    $sortie = (& $helloExe | Out-String)
    if ($LASTEXITCODE -ne 0) { Fail "Exécution de hello.exe en échec ($LASTEXITCODE)" }
    if ($sortie -notmatch 'controle installation') { Fail "Message runtime absent dans : $sortie" }
    if ($sortie -notmatch '(?m)^10\r?$') { Fail "La valeur de retour 10 est attendue, obtenu : $sortie" }
    Write-Ok "EXE exécuté et résultat correct"

    Write-Host ""
    Write-Host "=================================================================="
    Write-Host " Compilation des exemples samples/"
    Write-Host "=================================================================="
    $samplesWork = Join-Path $Work 'samples'
    New-Item -ItemType Directory -Path $samplesWork -Force | Out-Null

    $sampleFiles = Get-ChildItem -Path (Join-Path $Root 'samples') -Filter '*.mispl' | Sort-Object Name
    foreach ($src in $sampleFiles) {
        $base = [System.IO.Path]::GetFileNameWithoutExtension($src.Name)
        Invoke-Checked $javaExe @('-jar', $jar, '-q', '-d', $samplesWork, $src.FullName) "Échec compilation de $($src.Name)"
        $sampleLl = Join-Path $samplesWork "$base.ll"
        $sampleBc = Join-Path $samplesWork "$base.bc"
        Invoke-Checked $llvmAsExe @($sampleLl, '-o', $sampleBc) "IR invalide pour $($src.Name)"
        Remove-Item -Path $sampleBc -Force -ErrorAction SilentlyContinue
        Write-Ok "$($src.Name) -> EXE + IR valide"
    }

    # Exécution de quelques exemples déterministes.
    $out06 = (& (Join-Path $samplesWork '06_retour_expression.exe') | Out-String)
    if ($out06 -notmatch '(?m)^7\r?$') { Fail "06_retour_expression.exe devrait retourner 7, obtenu : $out06" }
    Write-Ok "06_retour_expression.exe -> 7"

    $out02 = (& (Join-Path $samplesWork '02_factorielle.exe') | Out-String)
    if ($out02 -notmatch '3628800') { Fail "02_factorielle.exe devrait calculer 10!, obtenu : $out02" }
    Write-Ok "02_factorielle.exe -> 3628800"

    $out05 = (& (Join-Path $samplesWork '05_contexte.exe') `
        '--ctx' 'Id=42' `
        '--ctx' 'Order.Issuer=LABO_X' `
        '--ctx' 'Issuer.Ward=CARDIO' `
        '--ctx' 'Issuer.IsGroupMember(P1)=Membre' | Out-String)
    if ($out05 -notmatch 'Id=42') { Fail "05_contexte.exe --ctx incorrect, obtenu : $out05" }
    Write-Ok "05_contexte.exe (--ctx) -> Id=42"

    if ($Corpus) {
        Write-Host ""
        Write-Host "=================================================================="
        Write-Host " Validation du corpus examples/ (3 800 scripts)"
        Write-Host "=================================================================="
        Invoke-Checked $javaExe @('-jar', $jar, '--parse-all', (Join-Path $Root 'examples')) "Le corpus contient des erreurs"
        Write-Ok "Corpus entièrement parsé"
    }

    Write-Host ""
    Write-Host "Installation et contrôles terminés avec succès." -ForegroundColor Green
    Write-Host "Essayez : java -jar `"$jar`" -r samples\01_hello.mispl"
} finally {
    if (Test-Path $Work) {
        Remove-Item -Path $Work -Recurse -Force -ErrorAction SilentlyContinue
    }
}

#!/usr/bin/env bash
# TONDEUR, Hervé, copyleft (c) 2027
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

# =============================================================================
# verifier-installation.sh — Installation et contrôle complet de MISPLLang
#                            sous Linux (et macOS via Homebrew).
#
# Vérifie (et installe avec --install) :
#   1. Java 21+ (JDK), Maven, clang et llvm-as (LLVM) ;
#   2. la construction du fat-jar Maven ;
#   3. la chaîne complète sur un programme inline (IR -> llvm-as -> ELF -> run) ;
#   4. la compilation/exécution des exemples samples/ ;
#   5. optionnellement (--corpus) l'analyse des 3 800 scripts d'examples/.
#
# Usage :
#   ./verifier-installation.sh [--install] [-y|--yes] [--corpus] [--help]
# =============================================================================
set -euo pipefail

INSTALL=0
AUTO_YES=0
RUN_CORPUS=0

usage() {
  cat <<'EOF'
Usage : ./verifier-installation.sh [options]

Options :
  --install     Installe automatiquement les prérequis manquants
                (JDK 21, Maven, clang, llvm / llvm-as).
  -y, --yes     Mode non interactif (accepte automatiquement les confirmations
                du gestionnaire de paquets avec --install).
  --corpus      Valide aussi la syntaxe des 3 800 scripts de examples/.
  -h, --help    Affiche cette aide.

Exemples :
  ./verifier-installation.sh
  ./verifier-installation.sh --install
  ./verifier-installation.sh --install --yes --corpus
EOF
}

for arg in "$@"; do
  case "$arg" in
    --install)    INSTALL=1 ;;
    -y|--yes)     AUTO_YES=1 ;;
    --corpus)     RUN_CORPUS=1 ;;
    -h|--help)    usage; exit 0 ;;
    *)
      echo "Option inconnue : $arg" >&2
      usage >&2
      exit 2
      ;;
  esac
done

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

BLEU='\033[1;34m'; VERT='\033[1;32m'; JAUNE='\033[1;33m'; ROUGE='\033[1;31m'; NUL='\033[0m'
ok()   { echo -e "${VERT}[OK]${NUL} $*"; }
info() { echo -e "${BLEU}[..]${NUL} $*"; }
warn() { echo -e "${JAUNE}[!!]${NUL} $*" >&2; }
fail() { echo -e "${ROUGE}[KO]${NUL} $*" >&2; exit 1; }

run_priv() {
  if [[ "${EUID:-$(id -u)}" -eq 0 ]]; then
    "$@"
  elif command -v sudo >/dev/null 2>&1; then
    sudo "$@"
  else
    fail "Droits administrateur requis pour exécuter : $* (installez sudo ou relancez en root)."
  fi
}

java_major_version() {
  if ! command -v java >/dev/null 2>&1; then
    echo 0
    return
  fi
  local line
  line="$(java -version 2>&1 | head -n1 || true)"
  if [[ "$line" =~ \"([0-9]+)(\.[0-9]+)? ]]; then
    echo "${BASH_REMATCH[1]}"
  else
    echo 0
  fi
}

# Ajoute les emplacements LLVM courants (ex. Homebrew sur macOS) au PATH de la session.
probe_llvm_paths() {
  local dir
  for dir in \
    /opt/homebrew/opt/llvm/bin \
    /usr/local/opt/llvm/bin \
    /usr/lib/llvm-21/bin \
    /usr/lib/llvm-20/bin \
    /usr/lib/llvm-19/bin \
    /usr/lib/llvm-18/bin \
    /usr/lib/llvm-17/bin
  do
    if [[ -d "$dir" && ":$PATH:" != *":$dir:"* ]]; then
      if ! command -v llvm-as >/dev/null 2>&1 && [[ -x "$dir/llvm-as" ]]; then
        export PATH="$dir:$PATH"
      elif ! command -v clang >/dev/null 2>&1 && [[ -x "$dir/clang" ]]; then
        export PATH="$dir:$PATH"
      fi
    fi
  done
}

find_tool_bin() {
  local base="$1"
  if command -v "$base" >/dev/null 2>&1; then
    command -v "$base"
    return 0
  fi
  local v
  for v in 21 20 19 18 17 16; do
    if command -v "${base}-${v}" >/dev/null 2>&1; then
      command -v "${base}-${v}"
      return 0
    fi
  done
  return 1
}

detect_pkg_manager() {
  local pm
  for pm in apt-get dnf yum pacman zypper apk brew; do
    if command -v "$pm" >/dev/null 2>&1; then
      echo "$pm"
      return 0
    fi
  done
  return 1
}

install_prerequisites() {
  local need_java="$1"
  local need_mvn="$2"
  local need_llvm="$3"

  local pm
  pm="$(detect_pkg_manager)" || fail "Aucun gestionnaire de paquets supporté détecté (apt-get, dnf, yum, pacman, zypper, apk, brew). Installez manuellement JDK 21, Maven, clang et llvm."
  info "Installation des prérequis manquants via $pm..."

  local -a pkgs=()
  case "$pm" in
    apt-get)
      [[ "$need_java" -eq 1 ]] && pkgs+=(openjdk-21-jdk)
      [[ "$need_mvn"  -eq 1 ]] && pkgs+=(maven)
      [[ "$need_llvm" -eq 1 ]] && pkgs+=(clang llvm)
      local -a flags=()
      [[ "$AUTO_YES" -eq 1 ]] && flags+=(-y)
      run_priv apt-get update
      run_priv apt-get install "${flags[@]}" "${pkgs[@]}"
      ;;
    dnf|yum)
      [[ "$need_java" -eq 1 ]] && pkgs+=(java-21-openjdk-devel)
      [[ "$need_mvn"  -eq 1 ]] && pkgs+=(maven)
      [[ "$need_llvm" -eq 1 ]] && pkgs+=(clang llvm)
      local -a flags=()
      [[ "$AUTO_YES" -eq 1 ]] && flags+=(-y)
      run_priv "$pm" install "${flags[@]}" "${pkgs[@]}"
      ;;
    pacman)
      [[ "$need_java" -eq 1 ]] && pkgs+=(jdk21-openjdk)
      [[ "$need_mvn"  -eq 1 ]] && pkgs+=(maven)
      [[ "$need_llvm" -eq 1 ]] && pkgs+=(clang llvm)
      local -a flags=(--needed)
      [[ "$AUTO_YES" -eq 1 ]] && flags+=(--noconfirm)
      run_priv pacman -Sy "${flags[@]}" "${pkgs[@]}"
      ;;
    zypper)
      [[ "$need_java" -eq 1 ]] && pkgs+=(java-21-openjdk-devel)
      [[ "$need_mvn"  -eq 1 ]] && pkgs+=(maven)
      [[ "$need_llvm" -eq 1 ]] && pkgs+=(clang llvm)
      local -a flags=()
      [[ "$AUTO_YES" -eq 1 ]] && flags+=(-y)
      run_priv zypper install "${flags[@]}" "${pkgs[@]}"
      ;;
    apk)
      [[ "$need_java" -eq 1 ]] && pkgs+=(openjdk21)
      [[ "$need_mvn"  -eq 1 ]] && pkgs+=(maven)
      [[ "$need_llvm" -eq 1 ]] && pkgs+=(clang llvm)
      run_priv apk add "${pkgs[@]}"
      ;;
    brew)
      [[ "$need_java" -eq 1 ]] && pkgs+=(openjdk@21)
      [[ "$need_mvn"  -eq 1 ]] && pkgs+=(maven)
      [[ "$need_llvm" -eq 1 ]] && pkgs+=(llvm)
      brew install "${pkgs[@]}"
      if [[ -d /opt/homebrew/opt/openjdk@21/bin ]]; then
        export PATH="/opt/homebrew/opt/openjdk@21/bin:$PATH"
      elif [[ -d /usr/local/opt/openjdk@21/bin ]]; then
        export PATH="/usr/local/opt/openjdk@21/bin:$PATH"
      fi
      ;;
  esac

  probe_llvm_paths
}

echo "=================================================================="
echo " Installation / vérification de l'environnement MISPLLang"
echo "=================================================================="

probe_llvm_paths

NEED_JAVA=0
NEED_MVN=0
NEED_LLVM=0

JAVA_MAJOR="$(java_major_version)"
if [[ "$JAVA_MAJOR" -lt 21 ]]; then
  NEED_JAVA=1
fi
if ! command -v mvn >/dev/null 2>&1; then
  NEED_MVN=1
fi
CLANG_BIN="${MISPL_CLANG:-}"
LLVM_AS_BIN="${MISPL_LLVM_AS:-}"
[[ -n "$CLANG_BIN" ]] || CLANG_BIN="$(find_tool_bin clang || true)"
[[ -n "$LLVM_AS_BIN" ]] || LLVM_AS_BIN="$(find_tool_bin llvm-as || true)"
if [[ -z "$CLANG_BIN" || -z "$LLVM_AS_BIN" ]]; then
  NEED_LLVM=1
fi

if [[ "$NEED_JAVA" -eq 1 || "$NEED_MVN" -eq 1 || "$NEED_LLVM" -eq 1 ]]; then
  if [[ "$NEED_JAVA" -eq 1 ]]; then
    warn "JDK 21+ manquant (version détectée : ${JAVA_MAJOR})."
  fi
  if [[ "$NEED_MVN" -eq 1 ]]; then
    warn "Maven (mvn) manquant."
  fi
  if [[ -z "$CLANG_BIN" ]]; then
    warn "clang manquant."
  fi
  if [[ -z "$LLVM_AS_BIN" ]]; then
    warn "llvm-as (LLVM) manquant."
  fi

  if [[ "$INSTALL" -eq 1 ]]; then
    install_prerequisites "$NEED_JAVA" "$NEED_MVN" "$NEED_LLVM"
    JAVA_MAJOR="$(java_major_version)"
    CLANG_BIN="${MISPL_CLANG:-}"
    LLVM_AS_BIN="${MISPL_LLVM_AS:-}"
    [[ -n "$CLANG_BIN" ]] || CLANG_BIN="$(find_tool_bin clang || true)"
    [[ -n "$LLVM_AS_BIN" ]] || LLVM_AS_BIN="$(find_tool_bin llvm-as || true)"
  else
    fail "Prérequis manquants. Relancez avec : ./verifier-installation.sh --install"
  fi
fi

[[ "$JAVA_MAJOR" -ge 21 ]] || fail "Java 21+ requis (version trouvée : ${JAVA_MAJOR})."
command -v mvn >/dev/null 2>&1 || fail "Maven (mvn) introuvable."
[[ -n "$CLANG_BIN" ]] || fail "clang introuvable (installez clang/LLVM ou définissez MISPL_CLANG)."
[[ -n "$LLVM_AS_BIN" ]] || fail "llvm-as introuvable (installez le paquet LLVM ou définissez MISPL_LLVM_AS)."

export MISPL_CLANG="$CLANG_BIN"
export MISPL_LLVM_AS="$LLVM_AS_BIN"

ok "java $(java -version 2>&1 | head -n1 | sed -E 's/.*"([^"]+)".*/\1/')"
ok "$(mvn -version | head -n1)"
ok "$("$CLANG_BIN" --version | head -n1) [$CLANG_BIN]"
ok "$("$LLVM_AS_BIN" --version | head -n1) [$LLVM_AS_BIN]"

if [[ "$CLANG_BIN" != "clang" && "$(basename "$CLANG_BIN")" != "clang" ]]; then
  warn "clang versionné détecté. Pour usage quotidien, ajoutez : export MISPL_CLANG=\"$CLANG_BIN\""
fi
if [[ "$LLVM_AS_BIN" != "llvm-as" && "$(basename "$LLVM_AS_BIN")" != "llvm-as" ]]; then
  warn "llvm-as versionné détecté. Pour usage quotidien, ajoutez : export MISPL_LLVM_AS=\"$LLVM_AS_BIN\""
fi

info "Construction du fat-jar Maven (tests inclus)..."
mvn -o -q package || mvn -q package
JAR="$(ls -1 target/MISPLLang-*.jar 2>/dev/null | grep -v -- '-sources' | grep -v 'original-' | head -n1 || true)"
[[ -n "$JAR" && -f "$JAR" ]] || fail "Fat-jar absent après construction."
ok "Jar : $JAR"

echo
echo "=================================================================="
echo " Test bout-en-bout (programme inline)"
echo "=================================================================="
cat > "$WORK/hello.mispl" <<'MISPL'
Message("controle installation");
INTEGER s;
s := 0;
WHILE s < 10 DO
  s := s + 1;
DONE;
RETURN s;
MISPL

java -jar "$JAR" -q -d "$WORK" "$WORK/hello.mispl"
[[ -f "$WORK/hello.ll" ]] || fail "Le fichier .ll intermédiaire n'a pas été produit."
"$LLVM_AS_BIN" "$WORK/hello.ll" -o "$WORK/hello.bc" || fail "Le .ll généré ne passe pas llvm-as."
ok "IR validé par llvm-as"
SORTIE="$("$WORK/hello")"
echo "$SORTIE" | grep -q "controle installation" || fail "Message runtime absent."
echo "$SORTIE" | grep -qx "10" || fail "La valeur de retour 10 est attendue, obtenu : $SORTIE"
ok "ELF exécuté et résultat correct"

echo
echo "=================================================================="
echo " Compilation des exemples samples/"
echo "=================================================================="
for src in samples/*.mispl; do
  [[ -f "$src" ]] || continue
  base="$(basename "$src" .mispl)"
  java -jar "$JAR" -q -d "$WORK/samples" "$src" || fail "Échec compilation de $src"
  "$LLVM_AS_BIN" "$WORK/samples/$base.ll" -o /dev/null 2>/dev/null || fail "IR invalide pour $src"
  ok "$base.mispl -> ELF + IR valide"
done

# Exécution de quelques exemples déterministes.
"$WORK/samples/06_retour_expression" | grep -qx "7" \
  || fail "06_retour_expression devrait retourner 7"
ok "06_retour_expression -> 7"
"$WORK/samples/02_factorielle" | grep -q "3628800" \
  || fail "02_factorielle devrait calculer 10!"
ok "02_factorielle -> 3628800"

# Exemple contexte avec injection --ctx.
"$WORK/samples/05_contexte" \
  --ctx Id=42 --ctx Order.Issuer=LABO_X --ctx Issuer.Ward=CARDIO \
  --ctx 'Issuer.IsGroupMember(P1)=Membre' | grep -q "Id=42" \
  || fail "05_contexte --ctx incorrect"
ok "05_contexte (--ctx) -> Id=42"

if [[ "$RUN_CORPUS" -eq 1 ]]; then
  echo
  echo "=================================================================="
  echo " Validation du corpus examples/ (3 800 scripts)"
  echo "=================================================================="
  java -jar "$JAR" --parse-all examples || fail "Le corpus contient des erreurs."
  ok "Corpus entièrement parsé"
fi

echo
echo -e "${VERT}Installation et contrôles terminés avec succès.${NUL}"
echo "Essayez : ./misplc -r samples/01_hello.mispl"

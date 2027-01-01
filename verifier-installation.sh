#!/usr/bin/env bash
# =============================================================================
# verifier-installation.sh — Contrôles de cohérence du compilateur MISPLLang.
#
# Vérifie :
#   1. la présence de Java 21+, clang et llvm-as ;
#   2. la construction du fat-jar Maven ;
#   3. la chaîne complète sur un programme inline (IR -> llvm-as -> ELF -> exécution) ;
#   4. la compilation/exécution des exemples samples/ ;
#   5. optionnellement (--corpus) l'analyse des 4302 scripts d'examples/.
#
# Usage : ./verifier-installation.sh [--corpus]
# =============================================================================
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"
WORK="$(mktemp -d /tmp/opencode/mispl-check-XXXXXX 2>/dev/null || mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

BLEU='\033[1;34m'; VERT='\033[1;32m'; ROUGE='\033[1;31m'; NUL='\033[0m'
ok()   { echo -e "${VERT}[OK]${NUL} $*"; }
info() { echo -e "${BLEU}[..]${NUL} $*"; }
fail() { echo -e "${ROUGE}[KO]${NUL} $*" >&2; exit 1; }

echo "=================================================================="
echo " Vérification de l'environnement MISPLLang"
echo "=================================================================="

command -v java    >/dev/null || fail "Java introuvable (JDK 21 requis)."
command -v clang   >/dev/null || fail "clang introuvable (installez clang/LLVM)."
command -v llvm-as >/dev/null || fail "llvm-as introuvable (installez le paquet LLVM)."
ok "java $(java -version 2>&1 | head -1 | sed -E 's/.*"([^"]+)".*/\1/')"
ok "$(clang --version | head -1)"
ok "$(llvm-as --version | head -1)"

info "Construction du fat-jar Maven (tests inclus)..."
mvn -o -q package || mvn -q package
JAR="$(ls -1 target/MISPLLang-*.jar | grep -v 'original-' | head -n1)"
[[ -f "$JAR" ]] || fail "Fat-jar absent après construction."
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
llvm-as "$WORK/hello.ll" -o "$WORK/hello.bc" || fail "Le .ll généré ne passe pas llvm-as."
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
  base="$(basename "$src" .mispl)"
  java -jar "$JAR" -q -d "$WORK/samples" "$src" || fail "Échec compilation de $src"
  llvm-as "$WORK/samples/$base.ll" -o /dev/null 2>/dev/null || fail "IR invalide pour $src"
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

if [[ "${1:-}" == "--corpus" ]]; then
  echo
  echo "=================================================================="
  echo " Validation du corpus examples/ (4302 scripts)"
  echo "=================================================================="
  java -jar "$JAR" --parse-all examples || fail "Le corpus contient des erreurs."
  ok "Corpus entièrement parsé"
fi

echo
echo -e "${VERT}Tous les contrôles sont passés avec succès.${NUL}"
echo "Essayez : ./misplc -r samples/01_hello.mispl"

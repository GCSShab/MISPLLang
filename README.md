# MISPLLang — Compilateur MISPL → LLVM IR → ELF / EXE

Compilateur **MISPL** écrit en Java 21 sous forme de projet Maven. Il analyse les
scripts MISPL avec la grammaire ANTLR 4.13 du dépôt, génère un **langage
intermédiaire LLVM (`.ll`)**, le valide avec **`llvm-as`**, puis enchaîne
automatiquement la compilation et l'édition de liens avec **Clang** et un
runtime C embarqué pour produire un **exécutable natif ELF** (Linux) ou **EXE**
(Windows, via cross-compilation).

> Le projet est livré avec la grammaire [`MISPL.g4`](MISPL.g4), le parser ANTLR
> généré dans `src/main/java/fr/mispl/parser/`, un runtime dynamique
> [`mispl_runtime.c`](src/main/resources/runtime/mispl_runtime.c) et un corpus
> réel de **3 800 scripts** dans [`examples/`](examples/).

---

## 1. Résultat obtenu

- ✅ Les **3 800 scripts** actuellement présents dans `examples/` sont parsés
  et abaissés en IR à 100 %.
- ✅ Les **3 800 IR générés** vérifiés passent le contrôle **`llvm-as`**
  (IR LLVM 18 valide).
- ✅ Des programmes MISPL complets (boucles `WHILE`/`FOREACH`, conditions,
  logique, chaînes, fonctions, lambdas/closures, imports, erreurs avec
  `FINALLY`, types backend, contexte objet) sont compilés en **ELF x86-64
  exécutables** et testés automatiquement.
- ✅ Génération également en **assembleur `.s`**, **objet `.o`/`.obj`**,
  **bitcode `.bc`** et **IR `.ll`**.
- ✅ Cible **Windows PE/COFF** (`.obj`/`.s`) et cross-cible (ex. AArch64) ;
  l'édition de liens `.exe` complète nécessite un sysroot MinGW-w64.

Chaîne de compilation :

```text
 source .mispl
     │  ANTLR (SLL + repli LL), erreurs localisées
     ▼
 arbre syntaxique (ParseTree)
     │  MisplIrVisitor (visiteur)
     ▼
 LLVM IR textuel  ───────────────►  fichier .ll (conservé ou supprimé)
     │
     │  llvm-as  (contrôle de cohérence : le .ll DOIT être valide)
     ▼
 bitcode de vérification
     │
     │  clang -O3 --target=...  (+ mispl_runtime.c pour le lien)
     ▼
 ELF exécutable (Linux)  /  .exe (Windows)  /  .s / .o / .bc / .ll
```

Si `llvm-as` échoue, **Clang n'est jamais lancé** et le fichier `.ll` fautif est
conservé pour diagnostic (étape `VERIFY`).

---

## 2. Prérequis

| Outil | Version testée | Rôle |
|---|---|---|
| JDK | 21 | Compilation/exécution du compilateur |
| Maven | 3.8+ | Build du projet |
| LLVM `llvm-as` | 18.1 | Validation de l'IR |
| Clang | 18.1 | Compilation IR/C et édition de liens |
| `llc` (optionnel) | 18.1 | Disponible pour des vérifications manuelles |

Vérifiez votre environnement avec :

```bash
java -version
mvn -version
clang --version
llvm-as --version
```

---

## 3. Construction

```bash
mvn -o clean package        # -o = hors-ligne si les dépendances sont en cache
```

Le produit est un **fat-jar autonome** (ANTLR runtime + runtime C embarqué) :

```text
target/MISPLLang-1.0.0.jar
```

Le fichier
[`src/main/resources/runtime/mispl_runtime.c`](src/main/resources/runtime/mispl_runtime.c)
est embarqué dans le jar et extrait temporairement lors de l'édition de liens.

Un script wrapper est fourni :

```bash
./misplc [options] fichier.mispl ...
```

Il construit automatiquement le jar si nécessaire puis appelle `java -jar`.

---

## 4. Démarrage rapide

```bash
# Compiler un script -> ./monprog (ELF) + ./monprog.ll (conservé)
java -jar target/MISPLLang-1.0.0.jar samples/01_hello.mispl

# Compiler ET exécuter immédiatement
java -jar target/MISPLLang-1.0.0.jar -r samples/01_hello.mispl

# Via le wrapper
./misplc -r samples/02_factorielle.mispl

# Vérifier toute l'installation (outils, tests, échantillons)
./verifier-installation.sh

# Installer automatiquement les prérequis manquants (JDK 21, Maven, clang, LLVM)
./verifier-installation.sh --install

# Sous Windows (PowerShell / invite de commandes)
verifier-installation.bat --install
```

Exemple de sortie d'exécution :

```text
Bonjour depuis MISPL compile vers LLVM IR !
42
```

---

## 5. Options de la ligne de commande

```text
USAGE
  mispl-compiler [options] <fichier.mispl> [<fichier2.mispl> ...]
```

### Sortie

| Option | Description |
|---|---|
| `-o, --output <fichier>` | Chemin exact de l'artefact final (une seule source). |
| `-d, --output-dir <dir>` | Dossier de sortie (défaut : répertoire courant). |
| `-m, --emit <mode>` | `exe` (défaut), `asm`, `obj`, `bc`, `ir`, `parse`. |
| `-S, --assembly` | Raccourci `--emit asm` (fichier `.s`). |
| `-c, --object` | Raccourci `--emit obj` (fichier `.o`/`.obj`). |
| `--bitcode` | Raccourci `--emit bc` (fichier `.bc`). |
| `--parse-only` | Raccourci `--emit parse` (analyse syntaxique seule). |
| `--format <auto\|elf\|exe>` | Format/cible binaire (défaut `auto` = hôte). |
| `--target <triple>` | Triple LLVM/Clang explicite (`x86_64-pc-linux-gnu`, `x86_64-w64-windows-gnu`, `aarch64-linux-gnu`, ...). |

### IR et optimisation

| Option | Description |
|---|---|
| `-O, --opt <niveau>` | Niveau Clang : `0,1,2,3,s,z,g,fast` (**défaut `3`**, meilleure optimisation standard). Forme collée acceptée : `-O2`, `-Os`. |
| `--clang-arg <arg>` | Argument Clang supplémentaire, répétable (ex. `--clang-arg=-flto`). |
| `--ir <fichier>` | Chemin exact du fichier `.ll` intermédiaire. |
| `-k, --keep-ir` | Conserve le `.ll` après compilation (**comportement par défaut**). |
| `--delete-ir` | Supprime le `.ll` après une compilation **réussie**. En cas d'échec `llvm-as`/Clang, il est toujours conservé. |
| `--print-ir` | Affiche le LLVM IR généré sur `stdout` (les diagnostics restent sur `stderr`). |
| `--no-verify` | Saute le contrôle `llvm-as` (déconseillé). |
| `--no-runtime-cache` | Désactive le cache `libmispl_runtime.a` et recompile directement les sources C du runtime. |
| `--rebuild-runtime` | Force la reconstruction de l'archive précompilée `libmispl_runtime.a`. |
| `--runtime-cache-dir <dir>` | Définit le dossier de cache du runtime précompilé (variable d'env. `MISPL_RUNTIME_CACHE_DIR`). |
| `--clang`, `--llvm-as`, `--llc <chemin>` | Remplace les exécutables d'outils (variables d'env. `MISPL_CLANG`, `MISPL_LLVM_AS`, `MISPL_LLC`, `MISPL_LLVM_AR` également respectées). |

### Exécution après compilation

| Option | Description |
|---|---|
| `-r, --run` | Exécute le binaire après une compilation réussie. |
| `--run-arg <arg>` | Argument transmis au programme compilé (répétable). |
| `--ctx <cle=valeur>` | Valeur de contexte MISPL transmise au programme via `--ctx` (répétable). |

### Maintenance et diagnostic

| Option | Description |
|---|---|
| `--parse-all <dossier>` | Analyse tous les `*.mispl` (récursif) et produit un bilan de conformité. |
| `-v, --verbose` | Affiche les commandes externes et les étapes détaillées. |
| `-q, --quiet` | N'affiche que les erreurs (et la sortie du programme avec `--run`). |
| `-h, --help` | Aide complète. |
| `-V, --version` | Version. |

Toutes les options sont aussi documentées dans le texte d'aide intégré
(`java -jar ... --help`).

---

## 6. Comportement par défaut des fichiers

Pour `monprog.mispl` compilé sans `-o`/`-d` dans le répertoire courant :

```text
monprog        # exécutable ELF (ou monprog.exe en cible Windows)
monprog.ll     # IR intermédiaire conservé (sauf --delete-ir)
```

En `--emit asm` : `monprog.s` ; `--emit obj` : `monprog.o` ;
`--emit bc` : `monprog.bc` ; `--emit ir` : `monprog.ll`.

`-o` permet de nommer exactement le produit, et `--ir` de déplacer le `.ll`
indépendamment.

---

## 7. Modèle d'exécution et runtime

MISPL est un langage **dynamiquement typé** avec valeur inconnue `?`, objets de
contexte (`.Order.Id`), méthodes (`.Ward()`) et indexation (`MailPriority["High"]`).
Plutôt que de deviner des types à la compilation, le compilateur représente
**chaque valeur MISPL par un pointeur opaque `ptr`** vers une structure C
`MisplValue` (union entier 64 bits / flottant double / booléen / chaîne / objet).

Toutes les opérations sont des appels au runtime :

| Besoin | Fonction runtime |
|---|---|
| Littéraux | `mispl_int`, `mispl_float`, `mispl_bool`, `mispl_str`, `mispl_unknown`, `mispl_null` |
| Types avancés | décimaux exacts, dates/heures UTC, binaires, JSON, fonctions/closures |
| Itération | `mispl_iter_count/value/key` pour `FOREACH` (tableaux, dictionnaires, texte, binaire) |
| Appels de valeurs | `mispl_make_function`, `mispl_call_value`, `mispl_closure_arg`, boîtes de closure `mispl_box_*` |
| Erreurs/pile | `mispl_frame_push/pop`, `mispl_set_line`, `mispl_capture_error`, `mispl_throw` |
| Mémoire | GC mark-sweep conservateur, `mispl_gc_collect`, `mispl_gc_safe_point`, état `_Thread_local` |
| Extensions natives | SDK opaque `mispl_sdk.h`, registre `mispl_register_native`, module sockets TCP/UDP |
| Arithmétique | `mispl_add/sub/mul/div/neg/pos` (dont décimale) |
| Logique | `mispl_not`, `mispl_is_true` (ET/OU court-circuités en IR avec blocs + `phi`) |
| Comparaisons | `mispl_eq/neq/lt/le/gt/ge` |
| Objets | `mispl_get_member`, `mispl_set_member`, `mispl_call_method`, `mispl_index` |
| Fonctions natives | `mispl_call_builtin` (Lookup, Entry, SubStr, Replace, Trim, Upper, ...) |
| Mathématiques | `mispl_call_builtin` (`Sqrt`, `Pow`, `Exp`, `Log`, `Sin`, `Cos`, `Atan2`, `Min`, `Max`, `Round`, `Mod`, `Gcd`, `Pi`, ...) |
| Fichiers | `mispl_call_builtin` (`FileOpen/Read/Write/Close`, `FileReadAll/WriteAll`, `FileDelete/Rename/Move/Copy`, `FileMkdir/FileList`, ...) |
| Mise en page console | `Message` étendu (largeur, alignement, remplissage, style), `Print`, `PadLeft/Right`, `Center`, `WrapText`, `Rule`, `Box`, `FormatNumber` |

Le runtime fournit aussi le `main` natif : il parse les `--ctx cle=valeur`,
appelle `mispl_main()` (la fonction générée), puis imprime la valeur retournée
(int, flottant, booléen, chaîne) — aucune ligne pour `?`/null.

### Contexte objet

Les membres pointés sont résolus dynamiquement dans un magasin de contexte
alimenté par `--ctx` (comparaisons insensibles à la casse) :

```bash
./misplc -r samples/05_contexte.mispl \
  --ctx Id=42 \
  --ctx Order.Issuer=LABO_X \
  --ctx Issuer.Ward=CARDIO \
  --ctx 'Issuer.IsGroupMember(P1)=Membre'
```

Les affectations de membres (`.Counter := .Counter + 5`) écrivent également
dans ce contexte via `mispl_set_member`.

---

## 8. ELF vs EXE

- **Hôte Linux (cette machine)** : `--format auto` (défaut) produit un **ELF
  PIE x86-64** lié avec la glibc et `-lm`, directement exécutable.
- **Windows** : `--format exe` (ou `--target x86_64-w64-windows-gnu`) règle le
  triple IR/Clang et le suffixe `.exe`.
  - `--emit obj` produit un **objet COFF/PE** vérifié (`file` affiche
    *Intel amd64 COFF object*).
  - `--emit asm` produit de l'assembleur orienté Windows.
  - L'édition de liens `.exe` **complète** compile aussi le runtime C ; elle
    nécessite les en-têtes/bibliothèques MinGW-w64 (non installés sur cette
    machine). Sur Ubuntu : `sudo apt install gcc-mingw-w64-x86-64`. Le
    compilateur détecte l'échec Clang et affiche ce conseil.
- Une cible croisée comme `--target aarch64-linux-gnu --emit obj` produit un
  objet ELF AArch64 grâce aux backends Clang intégrés (sans sysroot pour
  `-c` depuis de l'IR).

---

## 9. Constructions MISPL prises en charge

Toutes les règles de la grammaire sont abaissées :

- Déclarations `TYPE a, b, ...;` (type ignoré, typage dynamique).
- Affectation simple `x := expr;` et de chemin `a.b.c := expr;`, `.x := ...`,
  ainsi que l'affectation indexée `t[i] := expr;` / `d[cle] := expr;`.
- `IF cond THEN ... [ELSE ...] ENDIF;` (imbricables).
- `WHILE cond DO ... DONE;`.
- `FOREACH [cle,] valeur IN collection DO ... DONE;`, avec `BREAK;` et
  `CONTINUE;`.
- `RETURN [expr];`.
- Fonctions utilisateur `FUNCTION nom(params) ... ENDFUNCTION;` avec portée
  locale, appels directs et récursion ; lambdas/closures
  `FUNCTION(params) ... ENDFUNCTION`, appel de valeurs et callbacks
  `ArrayMap/ArrayFilter/ArrayReduce/Apply`.
- Imports de modules `IMPORT "chemin.mispl";` relatifs au source, dédupliqués
  et avec détection de cycles.
- Gestion d'erreurs structurée : `TRY ... CATCH [(e)] [WHEN cond] ...`
  multiple, `FINALLY`, `THROW [expr];`, `Error(message, code)`,
  `Assert(condition, message)`, champs `Line/Function/Stack`.
- Collections natives : tableaux `[...]`, dictionnaires `{cle: valeur, ...}`
  (table de hachage ordonnée), accès `t[i]`, `d[cle]` et `d.cle`, affectation
  indexée.
- Types backend : `NULL`, `DECIMAL` exact, `DATE`/`DATETIME` ISO-8601,
  `BINARY` Base64/hex, JSON parse/stringify.
- Module natif sockets : DNS, TCP client/serveur séquentiel, UDP, timeouts,
  handles et messages d'erreur (`SocketConnect/Listen/Accept/Send/Recv...`).
- SDK C public (`mispl_sdk.h`) et registre dynamique
  `mispl_register_native` pour ajouter des modules C sans modifier le
  compilateur MISPL.
- `IF` conditionnel inline `(IF c THEN e1 ELSE e2)`.
- Opérateurs `+ - * /`, comparaisons `= <> < <= > >=`, `AND OR NOT !`,
  unaires `+ -`.
- Littéraux entiers, décimaux (dont `.9`), chaînes (`""` échappé, antislash
  littéral), `YES/NO/TRUE/FALSE`, inconnu `?`.
- Appels `Fonction(a, ...)`, membres `a.b`, méthodes `a.b(x)`, membres de
  contexte `.b`, méthodes `.b(x)`, indexation `a[e]`.
- Commentaires bloc imbriqués `/* ... */` et espaces (gérés par le lexer).

Fonctions natives du runtime (entre autres) : `Message`, `Lookup`, `Entry`,
`NumEntries`, `RemoveEntry`, `SubStr`, `Index`, `Replace`, `Trim`, `Chr`,
`Upper`, `Lower`, `Len`, `StringToInteger`, `StringToFractional`,
`IntegerToString`, `FractionalToString`, `ToString`, `Today`, `Now`,
`DateToString`, `DateTimeToString`, `IfKnownString`, `EnumeratedToString`,
`CurrentUser`, ... Toute fonction inconnue reçoit une valeur de contexte
éponyme si elle existe, sinon `?`.

Extensions intégrées au runtime et au langage :

- **Mathématiques** : `Abs`, `Sign`, `Min`, `Max`, `Clamp`, `Sqrt`, `Cbrt`,
  `Pow`, `Exp`, `Log`, `Log10`, `Log2`, `Sin`, `Cos`, `Tan`, `Asin`, `Acos`,
  `Atan`, `Atan2`, `Sinh`, `Cosh`, `Tanh`, `Asinh`, `Acosh`, `Atanh`,
  `Degrees`, `Radians`, `Floor`, `Ceil`, `Trunc`, `Round`, `Frac`, `Mod`,
  `Hypot`, `Factorial`, `Gcd`, `Lcm`, `Pi`, `E`, `IsFinite`.
- **Fichiers** : `FileOpen`, `FileClose`, `FileCloseAll`, `FileRead`,
  `FileReadLine`, `FileEOF`, `FileReadAll`, `FileWrite`, `FileWriteLine`,
  `FileWriteAll`, `FileAppendAll`, `FileExists`, `FileIsFile`,
  `FileIsDirectory`, `FileSize`, `FileDelete`, `FileRename`, `FileMove`,
  `FileCopy`, `FileMkdir`, `FileMkdirs`, `FileRmdir`, `FileList`, `FileSeek`,
  `FileTell`, `FileRewind`, `FileFlush`, `FileLastError`/`LastError`,
  `FilePathJoin`, `FilePathName`, `FilePathDir`, `FilePathExt`.
- **Mise en page console** : `Message` étendu
  (`Message(texte, largeur, alignement, remplissage, style)`), `Print`,
  `NewLine`, `ClearScreen`, `PadLeft`, `PadRight`, `Center`/`CenterText`,
  `WrapText`, `Repeat`/`RepeatText`, `Rule`, `Box`, `FormatNumber`,
  `ReadLine`.
- **Tableaux** : `Array`/`ArrayNew`/`MakeArray`, `ArrayPush`/`Push`,
  `ArrayPop`/`Pop`, `ArrayGet`, `ArraySet`, `ArrayInsert`, `ArrayRemoveAt`,
  `ArrayRemove`, `ArrayClear`, `ArrayContains`, `ArrayIndexOf`, `ArraySlice`,
  `ArrayReverse`, `ArraySort`, `ArrayCopy`, `ArrayJoin`,
  `ArrayFromText`/`Split`, `ArrayLen`/`ArraySize`, `IsArray`, plus `Len` et
  `TypeOf` étendus aux collections.
- **Dictionnaires** : `Dict`/`DictNew`/`NewDict`/`Map`/`MapNew`, `DictGet`,
  `DictSet`, `DictHas`/`DictContains`, `DictRemove`, `DictClear`,
  `DictKeys`, `DictValues`, `DictLen`/`DictSize`, `IsDict`/`IsMap`.
- **Erreurs structurées** : `Throw`/`ThrowError`/`Raise`, `Error`/`Fail`,
  `Assert`, `ErrorInfo`, `ErrorMessage`, `ErrorCode`, `ErrorType`,
  `ErrorValue`, `HasError`, `ClearError` ; syntaxe `TRY`/`CATCH`/`THROW`.
- **Types avancés** : `IsNull`, `Decimal`/`DecimalRound`/`DecimalAbs`/
  `DecimalScale`/`DecimalString`, `Date`/`DateTime`/`DateAdd`/`DateDiff`/
  `DatePart`, `Bytes`/`BytesText`/`ByteLen`/`BytesGet`/`BytesSlice`/
  `BytesConcat`/`BytesBase64`/`BytesHex`/`BytesFromBase64`/`BytesFromHex`,
  `JSONParse`/`JSONStringify`, `IsDecimal`/`IsDate`.
- **Programmation fonctionnelle** : `ArrayMap`, `ArrayFilter`, `ArrayReduce`,
  `Apply`/`Call`.
- **Mémoire** : `GC`, `MemoryStats` ; GC mark-sweep conservateur, tables de
  hachage FNV-1a pour les dictionnaires et le dispatch natif.
- **OS, processus et horloge** : `GetEnv(nom [, defaut])`, `SetEnv(nom, valeur)`,
  `Args()` (arguments CLI hors `--ctx` ; supporte `--` pour les arguments
  littéraux), `Exit([code])`, `Sleep(ms)`, `MonotonicMs()`.
- **Cryptographie, aléatoire et identifiants** (C11 autonome, sans dépendance
  externe) : `Sha256`, `Sha256Bytes`, `HmacSha256`, `HmacSha256Bytes`,
  `RandomBytes(n)`, `Uuid` / `UuidV4`.
- **Expressions régulières** (POSIX `REG_EXTENDED` sous Linux/macOS) :
  `RegexMatch`, `RegexFind`, `RegexFindAll`, `RegexReplace` (`$0`..`$9`, `$$`,
  flags `"i"` / `"1"`), `RegexLastError`.
- **Modules natifs dynamiques** (`dlopen` / `LoadLibrary`) :
  `LoadModule(chemin)`, `LoadedModules()`, `ModuleLastError()`. Les exécutables
  Linux sont liés avec `-rdynamic` et `-ldl` afin que les bibliothèques `.so`
  exportant `MISPL_MODULE_ENTRY(...)` résolvent directement l'ABI publique de
  `mispl_sdk.h`.

La référence détaillée (paramètres, modes, exemples et sorties) se trouve dans
le [`GUIDE_UTILISATEUR_MISPL.md`](GUIDE_UTILISATEUR_MISPL.md) (sections 7 et
8.6 à 8.16), avec des exemples complets dans
[`samples/08_math_fichiers_formatage.mispl`](samples/08_math_fichiers_formatage.mispl)
et
[`samples/09_fonctions_collections_erreurs.mispl`](samples/09_fonctions_collections_erreurs.mispl).
Le dossier [`samples/`](samples/README.md) contient également les cas unitaires
`10_fonctions_utilisateur.mispl` à `21_modules_dynamiques.mispl` (plus le module
C de démonstration `samples/modules/demo_module.c`) couvrant fonctions,
fichiers, répertoires, tableaux, dictionnaires, fonctions natives, erreurs
structurées, boucles `FOREACH`, lambdas/closures, types avancés, socle OS /
crypto / regex et chargement dynamique de modules natifs, avec leurs sorties
`[OK]` documentées.

---

## 10. Tests et validation

```bash
mvn -o test
```

La suite (JUnit 5) contient :

- `CliOptionsTest` : parsing des options, valeurs par défaut, erreurs.
- `LlvmStringsTest` : décodage MISPL et échappement LLVM (UTF-8, `""`, `\`).
- `IrConstructsValidationTest` : formes IR (branches, `phi`, appels runtime)
  et validation `llvm-as` de constructions imbriquées.
- `EndToEndCompilerTest` : compilation **réelle** + exécution des binaires
  (arithmétique, boucles, conditions, logique, chaînes, contexte, modes
  `ir/asm/obj/bc`, `--delete-ir`, erreur de parsing).
- `LlvmAsGateTest` : un faux `llvm-as` en échec prouve que Clang n'est pas
  appelé et que le `.ll` est conservé.
- `BuiltinsExtensionsTest` : compile et exécute les fonctions mathématiques,
  le cycle complet de fichiers/répertoires et la mise en page `Message`
  (largeur, alignement, bordures, styles).
- `UserFunctionsCollectionsErrorsTest` : fonctions utilisateur (paramètres,
  récursion, portée locale), tableaux et dictionnaires natifs, erreurs
  structurées `TRY/CATCH/THROW` (propagation, imbrication, erreur non
  capturée).
- `AdvancedLanguageFeaturesTest` : types `NULL/DECIMAL/DATE/BINARY/JSON`,
  `FOREACH/BREAK/CONTINUE`, lambdas/closures, callbacks de tableaux, imports
  relatifs avec cycles, `CATCH WHEN`/`FINALLY`/pile d'erreur, GC et gros
  dictionnaires hachés.
- `SocketModuleTest` : DNS numérique, client TCP avec serveur Java, UDP
  requête/réponse, serveur MISPL séquentiel avec client Java et timeout
  d'`Accept`.
- `RuntimeNativeConcurrencyTest` : compile un harness C et exécute 4 threads
  utilisant le runtime thread-local, le GC et les erreurs.
- `CorpusCodegenTest` : parse + génère l'IR des scripts de `examples/`. Le
  seuil historique du test est à 4 000 fichiers alors que le dépôt en contient
  actuellement 3 800 ; ce test peut donc échouer uniquement sur ce comptage.
  La génération IR et la validation `llvm-as` ont été vérifiées sur les
  3 800 fichiers présents.

Validation LLVM complète optionnelle du corpus via le test dédié :

```bash
mvn -o test \
  -Dtest=CorpusCodegenTest#everyGeneratedIrPassesLlvmAs \
  -Dmispl.verify.corpus=true
```

Ou directement en ligne de commande :

```bash
java -jar target/MISPLLang-1.0.0.jar --parse-all examples
```

Le contrôle externe `llvm-as` a été appliqué aux 3 800 `.ll` générés à partir
du corpus courant : **3800/3800 valides**.

---

## 11. Structure du projet

```text
MISPLLang/
├── MISPL.g4                         # Grammaire ANTLR 4 (source de vérité)
├── antlr-4.13.0-complete.jar        # Outil/runtime ANTLR local
├── antlr4, grun                     # Wrappers ANTLR/TestRig
├── pom.xml                          # Build Maven + shade (fat-jar)
├── misplc                           # Wrapper compilateur
├── verifier-installation.sh         # Installation & contrôle Linux/macOS (--install)
├── verifier-installation.ps1        # Installation & contrôle Windows (PowerShell)
├── verifier-installation.bat        # Lanceur Windows pour le script PowerShell
├── examples/                        # 3800 scripts MISPL réels (corpus fourni)
├── samples/                         # Exemples pédagogiques + README
├── generated/                       # Sources ANTLR de la génération initiale
└── src/
    ├── main/
    │   ├── java/fr/mispl/
    │   │   ├── parser/              # Lexer/Parser/Visitor ANTLR générés
    │   │   └── compiler/
    │   │       ├── MisplCompilerMain.java   # CLI
    │   │       ├── CliOptions.java          # Options + aide
    │   │       ├── MisplCompiler.java       # Pipeline
    │   │       ├── EmitMode.java
    │   │       ├── OutputPaths.java
    │   │       ├── CompilationResult.java
    │   │       ├── BuildReporter.java
    │   │       ├── CompilerException.java
    │   │       ├── ir/                      # IR builder + visitor MISPL
    │   │       ├── parse/                   # Service ANTLR + corpus
    │   │       ├── target/                  # Cibles ELF/EXE/triples
    │   │       └── toolchain/               # clang/llvm-as + runtime C
    │   └── resources/runtime/
    │       ├── mispl_runtime.c             # Runtime principal + GC + builtins
    │       ├── mispl_sdk.h                 # ABI native publique
    │       └── modules/mispl_socket.c      # Module sockets TCP/UDP
    └── test/java/fr/mispl/compiler/        # Tests JUnit 5
```

---

## 12. Dépannage

| Symptôme | Cause / solution |
|---|---|
| `Impossible d'exécuter clang/llvm-as` | Installez `clang` et `llvm` (paquet `llvm-18`), ou passez `--clang`/`--llvm-as`. |
| `échec ... llvm-as` | Le `.ll` est conservé ; ouvrez-le et regardez le message d'erreur (ligne LLVM). Reproduisez avec `llvm-as fichier.ll`. |
| `'ctype.h' file not found` en cible Windows | Le sysroot MinGW manque pour compiler le runtime C. `sudo apt install gcc-mingw-w64-x86-64`, ou restez en `--format elf`, ou générez `--emit obj/asm`. |
| Le programme n'affiche rien | Un script sans `Message(...)` et avec `RETURN ?` (ou sans `RETURN`) ne produit aucune ligne : c'est le comportement du runtime. |
| Valeurs de contexte inconnues | En dehors du moteur MISPL d'origine, `.Membre` vaut `?` ; injectez des valeurs avec `--ctx cle=valeur`. |
| Besoin de passer des flags Clang précis | Utilisez `--clang-arg=-...` (répétable), ajoutés en fin de commande (après `-o`, donc les `-l` fonctionnent). |

---

## 13. Documentation complémentaire

- [`GUIDE_UTILISATEUR_MISPL.md`](GUIDE_UTILISATEUR_MISPL.md) : guide utilisateur du langage MISPL pour programmeurs débutants (syntaxe, types, opérateurs, fonctions intégrées, contexte, exemples).
- [`GUIDE_ANTLR4.md`](GUIDE_ANTLR4.md) : prise en main d'ANTLR4 et TestRig sur MISPL.
- [`REFERENCE_GRAMMAIRE_ANTLR4.md`](REFERENCE_GRAMMAIRE_ANTLR4.md) : référence ANTLR et détail de la grammaire.
- [`samples/README.md`](samples/README.md) : exemples commentés et sorties attendues.

---

## Licence

TONDEUR, Hervé, copyleft (c) 2027

Ce projet est distribué sous licence **Apache License, Version 2.0**.
Voir le fichier [LICENSE](LICENSE) pour le texte complet de la licence.

Vous ne pouvez utiliser ce fichier que conformément aux termes de la licence :
<http://www.apache.org/licenses/LICENSE-2.0>

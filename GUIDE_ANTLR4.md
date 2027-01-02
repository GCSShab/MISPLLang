# Guide complet ANTLR4 — Appliqué au langage MISPL

Ce guide explique le fonctionnement d'ANTLR4, l'ensemble des commandes de génération, de compilation et de test (via les scripts locaux `./antlr4` et `./grun`), ainsi que des exemples concrets Java basés sur la grammaire [MISPL.g4](MISPL.g4).

---

## 1. Architecture du projet

```text
MISPLLang/
├── MISPL.g4                      # Grammaire ANTLR4 combinée (lexer + parser)
├── antlr-4.13.0-complete.jar     # Outil ANTLR4 + runtime Java + TestRig
├── antlr4                        # Script wrapper vers org.antlr.v4.Tool
├── grun                          # Script wrapper vers org.antlr.v4.gui.TestRig
├── generated/                    # Sources Java générées (lexer, parser, listener, visitor)
├── examples/                     # 3 800 scripts MISPL extraits (.mispl)
├── export_mispl_no_return.txt    # Fichier source d'export
└── GUIDE_ANTLR4.md               # Ce document
```

---

## 2. Comment fonctionne ANTLR4 ?

ANTLR4 (*ANother Tool for Language Recognition*) transforme un texte source en un **arbre syntaxique** (*parse tree*) en deux grandes étapes :

```mermaid
flowchart LR
    A["Script MISPL (.mispl)"] --> B["CharStream"]
    B --> C["MISPLLexer"]
    C --> D["CommonTokenStream (Tokens)"]
    D --> E["MISPLParser"]
    E --> F["ParseTree (Arbre syntaxique)"]
    F --> G["Listener (parcours auto)"]
    F --> H["Visitor (parcours contrôlé)"]
```

1. **Analyse lexicale (*Lexer*)** : découpe la chaîne de caractères en **tokens** typés (`IF`, `IDENTIFIER`, `STRING_LITERAL`, `NUMBER_LITERAL`, `ASSIGN`, etc.) et ignore les espaces et commentaires (`-> skip`).
2. **Analyse syntaxique (*Parser*)** : vérifie que la suite de tokens respecte les règles de la grammaire et construit l'arbre de dérivation (*ParseTree*).
3. **Exploitation de l'arbre** :
   - **Listener** : parcours automatique en profondeur via `ParseTreeWalker`, déclenchant `enter<Règle>` et `exit<Règle>`.
   - **Visitor** : parcours explicite où vous décidez quels sous-arbres visiter et quelle valeur retourner (`T`).

### Grammaire combinée vs séparée

| Approche | Fichiers | Quand l'utiliser |
|---|---|---|
| **Combinée** (choix de MISPL) | `MISPL.g4` (`grammar MISPL;`) | Langage compact, sans modes lexicaux complexes. Une seule commande `./antlr4 MISPL.g4`. |
| **Séparée** | `MISPLLexer.g4` (`lexer grammar`) + `MISPLParser.g4` (`parser grammar` avec `options { tokenVocab = MISPLLexer; }`) | Gros langages, modes lexicaux, ou réutilisation indépendante du lexer. |

### Conventions de nommage dans un `.g4`

- **Règles de parser** : commencent par une **minuscule** (`script`, `statement`, `ifStatement`, `logicExpr`).
- **Règles de lexer (tokens)** : commencent par une **majuscule** (`IF`, `IDENTIFIER`, `STRING_LITERAL`, `WS`).
- **Fragments** (`fragment ...`) : sous-règles lexicales réutilisables qui ne produisent jamais de token directement.
- **Étiquettes d'alternatives** (`# NomLabel`) : génèrent des classes `Context` et des méthodes dédiées dans le listener et le visitor.

---

## 3. Comprendre les règles clés de `MISPL.g4`

### 3.1 Options de grammaire (insensibilité à la casse)

```antlr
grammar MISPL;

options {
    caseInsensitive = true;
}
```

Disponible depuis ANTLR 4.10, cette option fait correspondre tous les mots-clés et identifiants sans tenir compte de la casse : `IF`, `If` et `if` produisent tous le token `IF`. Le texte original exact (`ctx.getText()`) est toutefois préservé.

### 3.2 Priorité et récursivité à gauche

ANTLR4 gère nativement la **récursivité à gauche directe** dans les règles d'expressions. L'ordre des alternatives définit la priorité : **du plus prioritaire (en haut) au moins prioritaire (en bas)**.

```antlr
logicExpr
    : logicExpr DOT IDENTIFIER (LPAREN argumentList? RPAREN)?       # MemberOrMethodExpr
    | logicExpr LBRACK expression RBRACK                            # IndexExpr
    | op=(PLUS | MINUS) logicExpr                                   # UnaryExpr
    | logicExpr op=(STAR | SLASH) logicExpr                         # MulDivExpr
    | logicExpr op=(PLUS | MINUS) logicExpr                         # AddSubExpr
    | logicExpr op=(EQ | NEQ | LT | LE | GT | GE) logicExpr         # ComparisonExpr
    | op=(NOT | BANG) logicExpr                                     # NotExpr
    | logicExpr AND logicExpr                                       # AndExpr
    | logicExpr OR logicExpr                                        # OrExpr
    | primary                                                       # PrimaryExpr
    ;
```

Exemples de groupement résultants :
- `a + b * c` → `a + (b * c)`
- `a OR b AND c` → `a OR (b AND c)`
- `dDatePrel > dDateBlocage AND Lookup(...) > 0` → `(dDatePrel > dDateBlocage) AND (Lookup(...) > 0)`
- `!lIsCovidBloque` → `!(lIsCovidBloque)`
- `a.b().c["x"]` → `((a.b()).c)["x"]`
- `op=(PLUS | MINUS)` crée un champ `ctx.op` (type `Token`) accessible directement en Java.

### 3.3 Lever l'ambiguïté entre `ifStatement` et `ifExpression`

En MISPL, `IF` sert à la fois pour :
- l'**instruction** : `IF cond THEN ... ELSE ... ENDIF;`
- l'**expression inline** (ternaire) : `(IF .LastName <> ? THEN .LastName ELSE .SpouseLastName)`

Pour éviter qu'ANTLR4 ne doive regarder loin devant sur chaque `IF` en début d'instruction :

```antlr
expressionStatement
    : logicExpr SEMI       // Ne commence jamais par IF
    ;

expression
    : ifExpression
    | logicExpr
    ;
```

Résultat : en début d'instruction, le token `IF` dirige **immédiatement** vers `ifStatement` (prédiction **LL(1)**). Les expressions conditionnelles restent autorisées dans `:=`, `RETURN`, les arguments d'appels et entre parenthèses `(IF ... THEN ... ELSE ...)`.

### 3.4 Règles lexicales spécifiques à MISPL

```antlr
// Chaînes : guillemet échappé par doublement (""), antislash littéral
STRING_LITERAL
    : '"' ( '""' | ~["\r\n] )* '"'
    ;

// Nombres : entiers, décimaux et décimaux à point initial (.9)
NUMBER_LITERAL
    : [0-9]+ ( '.' [0-9]+ )?
    | '.' [0-9]+
    ;

// Commentaires blocs imbriqués : /* ... /* ... */ ... */
BLOCK_COMMENT
    : '/*' ( BLOCK_COMMENT | . )*? '*/' -> skip
    ;
```

Points importants :
- **Opérateur non-gourmand `*?`** : dans `BLOCK_COMMENT`, `( ... )*?` s'arrête au premier `*/` correspondant à son niveau d'imbrication.
- **Ordre des règles** : les mots-clés (`IF`, `RETURN`, etc.) sont placés **avant** `IDENTIFIER`, ce qui garantit que `if` devient `IF` tandis que `ifKnownString` devient `IDENTIFIER` (règle du *longest match*).
- **Priorité `.9` vs `.`** : `.9` consomme 2 caractères (`NUMBER_LITERAL`), contre 1 seul pour `DOT`, donc `.9` est bien un nombre et `.Order` reste `DOT` + `IDENTIFIER`.

### 3.5 Canaux (`-> skip` vs `-> channel(HIDDEN)`)

- `-> skip` : supprime définitivement le token (le parser ne le voit jamais). Utilisé actuellement dans `MISPL.g4` pour `WS` et `BLOCK_COMMENT`.
- `-> channel(HIDDEN)` : conserve le token hors de la vue du parser, mais reste accessible dans `CommonTokenStream` (utile si vous développez un formateur de code ou souhaitez préserver les commentaires).

---

## 4. Commande de génération `./antlr4`

Syntaxe générale :

```bash
./antlr4 [options] <fichier.g4>
```

### Options principales

| Option | Description |
|---|---|
| `-o <dir>` | Dossier de sortie des fichiers générés. |
| `-package <pkg>` | Déclare un `package` Java dans les fichiers générés (ex. `-package com.labo.mispl`). |
| `-lib <dir>` | Dossier où chercher les fichiers `.tokens` ou grammaires importées (`tokenVocab`, `import`). |
| `-listener` | Génère `MISPLListener` et `MISPLBaseListener` (**activé par défaut**). |
| `-no-listener` | Ne génère pas le listener. |
| `-visitor` | Génère `MISPLVisitor` et `MISPLBaseVisitor` (**désactivé par défaut**). |
| `-no-visitor` | Ne génère pas le visitor. |
| `-Dlanguage=<lang>` | Langage cible (`Java`, `Python3`, `CSharp`, `JavaScript`, `TypeScript`, `Go`, `Cpp`, etc.). |
| `-encoding <enc>` | Encodage du fichier `.g4` (ex. `UTF-8`). |
| `-Werror` | Traite tout avertissement ANTLR comme une erreur (recommandé en CI). |
| `-long-messages` | Affiche des messages de diagnostic détaillés. |
| `-atn` | Génère des fichiers `.dot` (Graphviz) représentant les automates ATN de chaque règle. |
| `-Xlog` | Active les journaux internes détaillés. |
| `-depend` | Liste les dépendances de fichiers générés (utile pour `make`). |

### Exemples de génération avec MISPL

```bash
# 1. Génération complète (lexer, parser, listener et visitor) dans generated/
./antlr4 -listener -visitor -o generated MISPL.g4

# 2. Génération stricte (échoue au moindre avertissement)
./antlr4 -Werror -listener -visitor -o generated MISPL.g4

# 3. Génération dans un package Java dédié (ex. projet Maven)
./antlr4 -listener -visitor -package fr.chv.mispl -o src/main/java/fr/chv/mispl MISPL.g4

# 4. Génération pour un autre langage (ex. Python 3)
./antlr4 -Dlanguage=Python3 -listener -visitor -o gen_py MISPL.g4

# 5. Génération des graphes ATN (.dot)
./antlr4 -atn -o atn_out MISPL.g4
```

### Fichiers produits

| Fichier | Rôle |
|---|---|
| `MISPLLexer.java` | Analyseur lexical |
| `MISPLParser.java` | Analyseur syntaxique + classes `*Context` |
| `MISPLListener.java` / `MISPLBaseListener.java` | Interface et classe vide du listener |
| `MISPLVisitor.java` / `MISPLBaseVisitor.java` | Interface et classe de base du visitor |
| `MISPL.tokens` / `MISPLLexer.tokens` | Table numérique des tokens |
| `MISPL.interp` / `MISPLLexer.interp` | Données d'interprétation (utilisées par les plugins IDE) |

---

## 5. Compilation et tests avec `./grun` (`TestRig`)

### 5.1 Compilation

```bash
# Compiler les sources générées dans un dossier dédié classes/
mkdir -p classes
javac -cp antlr-4.13.0-complete.jar -d classes generated/*.java
```

### 5.2 Syntaxe générale de `./grun`

```bash
CLASSPATH=classes ./grun <NomGrammaire> <RègleEntrée> [options] [fichier...]
```

Si aucun fichier n'est fourni, `grun` lit sur l'entrée standard (`Ctrl+D` pour terminer sous Linux/macOS).

### 5.3 Options principales de `./grun`

| Option | Description |
|---|---|
| `-tokens` | Affiche la liste complète des tokens avec type, position, ligne et colonne. |
| `-tree` | Affiche l'arbre syntaxique au format texte parenthésé (Lisp). |
| `-gui` | Ouvre une fenêtre graphique interactive affichant l'arbre syntaxique. |
| `-ps <fichier.ps>` | Exporte l'arbre syntaxique au format PostScript. |
| `-encoding <enc>` | Encodage du fichier d'entrée (ex. `UTF-8`). |
| `-trace` | Trace pas à pas chaque entrée/sortie de règle du parser (`enter`/`exit` + token consommé). |
| `-diagnostics` | Active `DiagnosticErrorListener` : signale les ambiguïtés et replis `SLL → LL`. |
| `-SLL` | Force le mode de prédiction rapide `SLL` (sans repli `LL`). |

### 5.4 Exemples pratiques sur les scripts MISPL

```bash
# Afficher les tokens (vérifier les chaînes Windows avec antislash)
CLASSPATH=classes ./grun MISPL script -tokens examples/82_Order_AttachmentFolder.mispl

# Afficher l'arbre syntaxique d'un script court
CLASSPATH=classes ./grun MISPL script -tree examples/129_BillingItem_IPP.mispl

# Ouvrir l'arbre graphique d'un script avec IF inline
CLASSPATH=classes ./grun MISPL script -gui examples/131_Person_MIPS_EXTERNALISATION_DE_LA_PERSONNE_nom_naissance.mispl

# Vérifier l'absence d'ambiguïté sur un script complexe (commentaires imbriqués + .9)
CLASSPATH=classes ./grun MISPL script -diagnostics examples/1360_ResultOutput_V_AJOUT_VIHP24_ALERTE.mispl

# Tracer l'exécution du parser pas à pas
CLASSPATH=classes ./grun MISPL script -trace examples/129_BillingItem_IPP.mispl

# Tester rapidement une instruction depuis stdin
echo 'String s; s := "Bonjour"; RETURN s;' | CLASSPATH=classes ./grun MISPL script -tree

# Tester une sous-règle isolée (ici uniquement une expression)
echo 'a + b * .9' | CLASSPATH=classes ./grun MISPL expression -tree
```

> **Astuce** : tester directement une sous-règle (`expression`, `varDeclaration`, `ifStatement`) avec `grun` est idéal pour déboguer une partie précise de la grammaire.

### 5.5 Lire la sortie `-tokens`

Extrait sur `examples/82_Order_AttachmentFolder.mispl` :

```text
[@0,0:5='STRING',<IDENTIFIER>,1:0]
[@1,7:11='sPath',<IDENTIFIER>,1:7]
[@2,12:12=';',<';'>,1:12]
[@8,49:83='"\\chb-applis\Resultats_labo\Scans"',<STRING_LITERAL>,3:15]
```

Format : `[@index, debut:fin='texte', <TYPE_TOKEN>, ligne:colonne]`.

---

## 6. Exemples de code Java (Listener, Visitor, Production)

Les exemples ci-dessous supposent que `generated/*.java` est compilé dans `classes/`.

### 6.1 Exemple Listener : lister les variables déclarées et les fonctions appelées

Le **Listener** est parfait pour **collecter des informations** sans modifier l'ordre de parcours.

```java
// InspectMisplListener.java
import org.antlr.v4.runtime.*;
import org.antlr.v4.runtime.tree.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;
import java.util.*;

public class InspectMisplListener extends MISPLBaseListener {
    private final List<String> variables = new ArrayList<>();
    private final Set<String> functions = new TreeSet<>();
    private final Set<String> methods = new TreeSet<>();

    @Override
    public void enterVarDeclaration(MISPLParser.VarDeclarationContext ctx) {
        String type = ctx.typeName().getText();
        for (TerminalNode id : ctx.IDENTIFIER()) {
            variables.add(type + " " + id.getText());
        }
    }

    @Override
    public void enterFunctionCallExpr(MISPLParser.FunctionCallExprContext ctx) {
        functions.add(ctx.IDENTIFIER().getText());
    }

    @Override
    public void enterMemberOrMethodExpr(MISPLParser.MemberOrMethodExprContext ctx) {
        if (ctx.LPAREN() != null) {
            methods.add("." + ctx.IDENTIFIER().getText() + "()");
        }
    }

    @Override
    public void enterContextMemberExpr(MISPLParser.ContextMemberExprContext ctx) {
        if (ctx.LPAREN() != null) {
            methods.add("." + ctx.IDENTIFIER().getText() + "()");
        }
    }

    public static void main(String[] args) throws Exception {
        CharStream input = CharStreams.fromPath(Path.of(args[0]), StandardCharsets.UTF_8);
        MISPLLexer lexer = new MISPLLexer(input);
        CommonTokenStream tokens = new CommonTokenStream(lexer);
        MISPLParser parser = new MISPLParser(tokens);

        ParseTree tree = parser.script();
        InspectMisplListener listener = new InspectMisplListener();
        ParseTreeWalker.DEFAULT.walk(listener, tree);

        System.out.println("Variables (" + listener.variables.size() + ") : " + listener.variables);
        System.out.println("Fonctions : " + listener.functions);
        System.out.println("Méthodes  : " + listener.methods);
    }
}
```

Compiler et exécuter :

```bash
javac -cp antlr-4.13.0-complete.jar:classes -d classes InspectMisplListener.java
java -cp antlr-4.13.0-complete.jar:classes InspectMisplListener examples/126_Order_F_GROUPE_DOSSIERS_VISITE.mispl
```

### 6.2 Exemple Visitor : calculer la complexité cyclomatique d'un script

Le **Visitor** est idéal pour **calculer une valeur** à partir de l'arbre (interpréteur, vérificateur de types, transpileur, métriques).

```java
// ComplexityVisitor.java
import org.antlr.v4.runtime.*;
import org.antlr.v4.runtime.tree.ParseTree;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;

public class ComplexityVisitor extends MISPLBaseVisitor<Integer> {
    @Override
    protected Integer defaultResult() {
        return 0;
    }

    @Override
    protected Integer aggregateResult(Integer aggregate, Integer nextResult) {
        return aggregate + nextResult;
    }

    @Override
    public Integer visitIfStatement(MISPLParser.IfStatementContext ctx) {
        return 1 + visitChildren(ctx);
    }

    @Override
    public Integer visitIfExpression(MISPLParser.IfExpressionContext ctx) {
        return 1 + visitChildren(ctx);
    }

    @Override
    public Integer visitWhileStatement(MISPLParser.WhileStatementContext ctx) {
        return 1 + visitChildren(ctx);
    }

    public static void main(String[] args) throws Exception {
        CharStream input = CharStreams.fromPath(Path.of(args[0]), StandardCharsets.UTF_8);
        MISPLLexer lexer = new MISPLLexer(input);
        CommonTokenStream tokens = new CommonTokenStream(lexer);
        MISPLParser parser = new MISPLParser(tokens);

        ParseTree tree = parser.script();
        int branches = new ComplexityVisitor().visit(tree);
        System.out.println("Complexité cyclomatique = " + (1 + branches));
    }
}
```

Compiler et exécuter :

```bash
javac -cp antlr-4.13.0-complete.jar:classes -d classes ComplexityVisitor.java
java -cp antlr-4.13.0-complete.jar:classes ComplexityVisitor examples/131_Person_MIPS_EXTERNALISATION_DE_LA_PERSONNE_nom_naissance.mispl
```

### 6.3 Listener vs Visitor : quand choisir lequel ?

| Critère | Listener | Visitor |
|---|---|---|
| Contrôle du parcours | Automatique (`ParseTreeWalker`) | Explicite (`visit(...)`) |
| Valeur de retour | `void` (état stocké dans des champs) | Générique `T` (ex. `Integer`, `Object`, `String`) |
| Cas d'usage typiques | Extraction, linting, comptage, indexation | Évaluation/interprétation, transpilation, réécriture |

### 6.4 Patron recommandé en production : SLL rapide + repli LL + erreurs propres

En production, le mode `PredictionMode.SLL` est nettement plus rapide que `LL` (sur les 3 800 scripts MISPL, **100 %** passent en pur `SLL`). Le schéma recommandé :

```java
import org.antlr.v4.runtime.*;
import org.antlr.v4.runtime.atn.PredictionMode;
import org.antlr.v4.runtime.tree.ParseTree;
import java.util.*;

public class SafeMisplParse {
    public static ParseTree parse(String code) {
        List<String> errors = new ArrayList<>();
        BaseErrorListener collector = new BaseErrorListener() {
            @Override
            public void syntaxError(Recognizer<?, ?> r, Object sym,
                                    int line, int col, String msg,
                                    RecognitionException e) {
                errors.add("Ligne " + line + ":" + col + " -> " + msg);
            }
        };

        CharStream input = CharStreams.fromString(code);
        MISPLLexer lexer = new MISPLLexer(input);
        lexer.removeErrorListeners();
        lexer.addErrorListener(collector);

        CommonTokenStream tokens = new CommonTokenStream(lexer);
        MISPLParser parser = new MISPLParser(tokens);
        parser.removeErrorListeners();
        parser.addErrorListener(collector);

        // 1re passe rapide en SLL
        parser.getInterpreter().setPredictionMode(PredictionMode.SLL);
        ParseTree tree = parser.script();

        // Repli en LL complet uniquement si nécessaire
        if (!errors.isEmpty()) {
            errors.clear();
            tokens.seek(0);
            parser.reset();
            parser.getInterpreter().setPredictionMode(PredictionMode.LL);
            tree = parser.script();
        }

        if (!errors.isEmpty()) {
            throw new IllegalArgumentException(String.join("\n", errors));
        }
        return tree;
    }
}
```

---

## 7. Bonnes pratiques et pièges courants

| Problème | Cause probable | Solution |
|---|---|---|
| `Can't load MISPL as lexer or parser` | Dossier des `.class` absent du `CLASSPATH` ou pas compilé | Compiler dans `classes/` et lancer `CLASSPATH=classes ./grun ...` |
| `error: rule ... not found` | Mauvais nom de règle d'entrée passée à `grun` | Vérifier la casse exacte (`script`, `expression`, etc.) |
| `caseInsensitive` non reconnu | Version d'ANTLR < 4.10 | Utiliser le jar local `antlr-4.13.0-complete.jar` |
| Token inattendu sur un identifiant | Un mot-clé de lexer capture ce nom | Vérifier l'ordre lexer et éviter de réserver des noms utilisés comme membres (ex. `Order`, `Result`, `Function`) |
| `Visitor` absent après génération | `-visitor` oublié | Relancer `./antlr4 -visitor ...` |
| Ambiguïté signalée par `-diagnostics` | Deux alternatives peuvent reconnaître la même séquence | Factoriser le préfixe commun ou séparer les contextes (comme `expressionStatement : logicExpr SEMI`) |
| Lenteur sur un gros fichier | Prédiction `LL` systématique | Utiliser le patron `SLL` + repli `LL` |
| Commentaire bloc avale la fin du fichier | `.*` gourmand au lieu de `.*?` | Utiliser `( BLOCK_COMMENT \| . )*?` |
| Erreurs non détectées en fin de script | Règle racine sans `EOF` | Toujours terminer la règle de départ par `EOF` (`script : statement* EOF;`) |

---

## 8. Aide-mémoire rapide

```bash
# Générer (avec garde-fou -Werror)
./antlr4 -Werror -listener -visitor -o generated MISPL.g4

# Compiler
mkdir -p classes && javac -cp antlr-4.13.0-complete.jar -d classes generated/*.java

# Voir les tokens
CLASSPATH=classes ./grun MISPL script -tokens examples/129_BillingItem_IPP.mispl

# Voir l'arbre texte
CLASSPATH=classes ./grun MISPL script -tree examples/129_BillingItem_IPP.mispl

# Voir l'arbre graphique
CLASSPATH=classes ./grun MISPL script -gui examples/129_BillingItem_IPP.mispl

# Diagnostic d'ambiguïtés
CLASSPATH=classes ./grun MISPL script -diagnostics examples/1360_ResultOutput_V_AJOUT_VIHP24_ALERTE.mispl

# Tester un bout de code depuis stdin
echo 'RETURN .Order.InternalId;' | CLASSPATH=classes ./grun MISPL script -tree
```

---

## Licence

TONDEUR, Hervé, copyleft (c) 2027

Ce projet est distribué sous licence **Apache License, Version 2.0**.
Voir le fichier [LICENSE](LICENSE) pour le texte complet de la licence.

Vous ne pouvez utiliser ce fichier que conformément aux termes de la licence :
<http://www.apache.org/licenses/LICENSE-2.0>

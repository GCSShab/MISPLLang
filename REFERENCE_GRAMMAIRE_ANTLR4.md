# Référence complète : langage de grammaire ANTLR4, objets du runtime, Listener, Visitor et fichiers générés

Ce document constitue une référence pédagogique approfondie en français sur :

1. Les **notions fondamentales** de l'analyse syntaxique (pour tout comprendre sans prérequis).
2. L'ensemble du **langage de grammaire ANTLR4** (`.g4`), avec des exemples tirés de [MISPL.g4](MISPL.g4) et des exemples complémentaires.
3. **Chaque type d'objet ANTLR4 à connaître** en Java, son rôle précis, ses méthodes utiles et un exemple concret.
4. Le **principe exact du Listener et du Visitor** générés, leur fonctionnement interne et comment choisir entre eux.
5. Le **rôle détaillé de chaque fichier généré** par `./antlr4` dans le dossier [generated](generated).

> Pour les commandes CLI d'utilisation quotidienne (`./antlr4`, `./grun`), voir aussi [GUIDE_ANTLR4.md](GUIDE_ANTLR4.md).

---

## Table des matières

1. [Notions fondamentales complémentaires](#1-notions-fondamentales-complémentaires)
2. [Structure générale d'un fichier de grammaire `.g4`](#2-structure-générale-dun-fichier-de-grammaire-g4)
3. [Le langage des règles lexicales (Lexer)](#3-le-langage-des-règles-lexicales-lexer)
4. [Le langage des règles syntaxiques (Parser)](#4-le-langage-des-règles-syntaxiques-parser)
5. [Fonctionnalités avancées des grammaires ANTLR4](#5-fonctionnalités-avancées-des-grammaires-antlr4)
6. [Tous les types d'objets ANTLR4 à connaître (Runtime Java)](#6-tous-les-types-dobjets-antlr4-à-connaître-runtime-java)
7. [Principe détaillé du Listener et du Visitor](#7-principe-détaillé-du-listener-et-du-visitor)
8. [Rôle de chaque fichier généré](#8-rôle-de-chaque-fichier-généré)

---

## 1. Notions fondamentales complémentaires

Avant d'écrire ou lire une grammaire ANTLR4, il est utile de maîtriser quelques concepts classiques de la théorie des compilateurs :

### 1.1 Lexème, Token et Règle

Prenons la ligne MISPL suivante :

```mispl
sNom := "Dupont";
```

- **Lexème** : la suite brute de caractères extraite du texte source (`sNom`, `:=`, `"Dupont"`, `;`).
- **Token** (*unité lexicale* ou *jeton*) : l'objet structuré produit à partir du lexème. Il contient un **type numérique** (ex. `IDENTIFIER = 38`), son **texte** (`"sNom"`), sa **position** (ligne, colonne, index de caractères) et son **canal** (*channel*).
- **Règle lexicale** : explique comment regrouper les caractères en tokens.
- **Règle syntaxique** : explique comment combiner les tokens en phrases valides (instructions, expressions, boucles…).

### 1.2 Grammaire formelle, BNF et EBNF

Une grammaire ANTLR4 est une notation proche de l'**EBNF** (*Extended Backus-Naur Form*) : chaque règle associe un nom à un motif.

```text
ifStatement : IF expression THEN statement* (ELSE statement*)? ENDIF SEMI ;
```

Lecture en français :
> « Une instruction `IF` est composée du token `IF`, suivi d'une `expression`, du token `THEN`, de zéro ou plusieurs `statement`, optionnellement du token `ELSE` suivi de zéro ou plusieurs `statement`, puis des tokens `ENDIF` et `;`. »

### 1.3 Arbre syntaxique concret (*Parse Tree*) vs arbre abstrait (*AST*)

- **Parse Tree (arbre d'analyse syntaxique)** : produit **automatiquement** par ANTLR4. Il reflète fidèlement la grammaire, y compris les parenthèses, les virgules et les points-virgules (`LPAREN`, `SEMI`, etc.).
- **AST (Abstract Syntax Tree)** : représentation simplifiée que vous construisez vous-même (souvent avec un Visitor) en ne gardant que la sémantique utile (ex. un nœud `Addition(a, b)` sans les parenthèses).

### 1.4 Ambiguïté

Une grammaire est **ambiguë** si une même phrase peut être analysée de plusieurs façons différentes. Exemple classique :

```text
IF a THEN IF b THEN s1 ELSE s2
```

Sans délimiteur explicite (`ENDIF`), le `ELSE` peut se rattacher au premier ou au second `IF`. En MISPL, `ENDIF` supprime cette ambiguïté. En revanche, l'usage de `IF` à la fois pour une instruction (`IF ... ENDIF;`) et pour une expression inline (`IF ... THEN ... ELSE ...`) aurait créé une ambiguïté en début d'instruction si `expressionStatement` avait autorisé `ifExpression` directement.

### 1.5 Récursivité à gauche

Une règle est **récursive à gauche** si elle commence par s'appeler elle-même :

```antlr
expr : expr '+' expr
     | NUMBER
     ;
```

Les anciens parseurs LL(k) bouclaient à l'infini sur cette forme. **ANTLR4 réécrit automatiquement la récursivité à gauche directe** pour gérer proprement la priorité et l'associativité des opérateurs.

> Attention : la récursivité à gauche **indirecte** (`a : b 'x'; b : a 'y';`) n'est pas autorisée par ANTLR4.

### 1.6 ALL(*), LL et SLL

ANTLR4 repose sur un algorithme appelé **ALL(*)** (*Adaptive LL(*)*) qui utilise des automates appelés **ATN** (*Augmented Transition Networks*) :

- **SLL** (*Strong LL*) : mode prédictif très rapide qui ne regarde pas la pile d'appels de règles. Suffit dans la grande majorité des cas (**100 % des 3 800 scripts MISPL** passent en `SLL`).
- **LL complet** : mode exact qui prend en compte tout le contexte d'appels, plus lent mais capable de résoudre des ambiguïtés que `SLL` ne distingue pas.
- **Stratégie optimale** : tenter `SLL` d'abord, et ne basculer en `LL` qu'en cas d'erreur.

---

## 2. Structure générale d'un fichier de grammaire `.g4`

Un fichier `.g4` respecte un ordre logique :

1. En-tête de déclaration (`grammar`, `lexer grammar` ou `parser grammar`).
2. `options { ... }`
3. `import ...;`
4. `tokens { ... }`
5. `channels { ... }`
6. Blocs d'actions nommées (`@header`, `@members`, `@lexer::header`, etc.).
7. Règles de **parser** (commencent par une minuscule).
8. Règles de **lexer** (commencent par une majuscule).
9. Modes lexicaux éventuels (`mode ...;`).

### 2.1 Types de grammaires

```antlr
// 1. Grammaire combinée : lexer et parser dans un seul fichier (cas de MISPL.g4)
grammar MISPL;

// 2. Grammaire lexicale seule (produira uniquement un lexer)
lexer grammar MISPLLexer;

// 3. Grammaire syntaxique seule (réutilise le vocabulaire de MISPLLexer)
parser grammar MISPLParser;
options {
    tokenVocab = MISPLLexer;
}
```

### 2.2 Composition via `import`

Permet de découper une grosse grammaire en sous-grammaires réutilisables :

```antlr
grammar MonLangage;
import TypesCommuns, ExpressionsBase;
```

En cas de règle portant le même nom, la grammaire qui importe **surcharge** la règle importée.

### 2.3 Bloc `options { ... }`

| Option | Cible | Rôle |
|---|---|---|
| `caseInsensitive = true;` | Lexer / Combinée | Rend la correspondance des caractères insensible à la casse (ANTLR 4.10+). |
| `language = Java;` | Toutes | Fixe le langage cible (`Java`, `Python3`, `CSharp`, `JavaScript`, `TypeScript`, `Go`, `Cpp`). |
| `tokenVocab = MonLexer;` | Parser | Réutilise les définitions numériques de tokens d'un fichier `.tokens` externe. |
| `superClass = MaClasse;` | Parser / Lexer | Change la classe parente du parser/lexer généré. |
| `TokenLabelType = MonToken;` | Parser | Remplace le type Java des étiquettes de tokens (`op=...`). |
| `contextSuperClass = MonCtx;` | Parser | Change la classe parente de tous les `*Context`. |

### 2.4 Bloc `tokens { ... }`

Déclare des **tokens virtuels** (ou imaginaires) qui n'ont pas de règle lexicale associée, souvent utilisés avec `-> type(...)` ou pour manipuler des arbres :

```antlr
tokens { INDENT, DEDENT }
```

### 2.5 Bloc `channels { ... }`

Déclare des canaux nommés supplémentaires (en plus de `DEFAULT_TOKEN_CHANNEL = 0` et `HIDDEN = 1`) :

```antlr
channels { COMMENTS_CHANNEL, WHITESPACE_CHANNEL }

BLOCK_COMMENT : '/*' ( BLOCK_COMMENT | . )*? '*/' -> channel(COMMENTS_CHANNEL) ;
WS            : [ \t\r\n]+ -> channel(WHITESPACE_CHANNEL) ;
```

### 2.6 Blocs `@header` et `@members`

Injectent du code natif (Java, Python, etc.) directement dans les classes générées :

```antlr
@header {
    package fr.chv.mispl;
}

@members {
    // Méthode ou champ ajouté dans MISPLParser
    private int depth = 0;
}

@lexer::members {
    // Champ ajouté uniquement dans MISPLLexer
    private boolean insideTag = false;
}
```

> Conseil : autant que possible, gardez une grammaire **indépendante du langage cible** (sans `@members` ni actions Java) afin qu'elle reste réutilisable en Python, C#, TypeScript, etc. C'est le cas de [MISPL.g4](MISPL.g4).

---

## 3. Le langage des règles lexicales (Lexer)

Les règles lexicales commencent **impérativement par une majuscule**.

### 3.1 Motifs de base

| Syntaxe | Signification | Exemple |
|---|---|---|
| `'abc'` | Chaîne littérale exacte | `ASSIGN : ':=' ;` |
| `[a-z]` | Classe de caractères (plage) | `[a-z0-9_]` |
| `[ \t\r\n]` | Un caractère parmi ceux listés | `WS : [ \t\r\n\f]+ -> skip ;` |
| `\u00E9` | Caractère Unicode | Lettre `é` |
| `~["\r\n]` | **Négation** : tout caractère sauf `"`, `\r`, `\n` | Intérieur d'une chaîne MISPL |
| `.` | **Joker** : n'importe quel caractère (y compris fin de ligne) | Intérieur de `BLOCK_COMMENT` |
| `A B` | Séquence (`A` suivi de `B`) | `'"' ... '"'` |
| `A \| B` | Alternative (`A` ou `B`) | `NUMBER_LITERAL` |
| `( ... )` | Regroupement | `( '""' \| ~["\r\n] )` |

### 3.2 Quantificateurs (gourmands vs non-gourmands)

| Quantificateur | Signification | Mode |
|---|---|---|
| `x?` | 0 ou 1 fois (optionnel) | Gourmand |
| `x*` | 0, 1 ou plusieurs fois | Gourmand |
| `x+` | 1 ou plusieurs fois | Gourmand |
| `x*?` | 0 ou plusieurs fois (s'arrête dès que la suite correspond) | **Non-gourmand** |
| `x+?` | 1 ou plusieurs fois (s'arrête dès que la suite correspond) | **Non-gourmand** |
| `x??` | 0 ou 1 fois (préfère 0 si possible) | **Non-gourmand** |

Exemple concret de [MISPL.g4](MISPL.g4) :

```antlr
BLOCK_COMMENT
    : '/*' ( BLOCK_COMMENT | . )*? '*/' -> skip
    ;
```

- Avec `.*` (gourmand), `/* a */ x := 1; /* b */` serait avalé en **un seul commentaire** de `/* a` jusqu'à `b */` !
- Avec `.*?` (non-gourmand), le lexer s'arrête au premier `*/` correspondant à son niveau d'imbrication.

### 3.3 Règles `fragment`

Un `fragment` est une brique de construction réutilisable : elle **ne devient jamais un token**.

```antlr
fragment DIGIT : [0-9] ;
fragment EXP   : [eE] [+-]? DIGIT+ ;

// Exemple pédagogique (non présent en MISPL) : nombre scientifique
SCI_NUMBER : DIGIT+ ( '.' DIGIT+ )? EXP? ;
```

### 3.4 Comment le lexer choisit-il le token gagnant ?

Deux règles absolues gouvernent le lexer ANTLR4 :

1. **Plus longue correspondance (*Longest Match* / *Maximal Munch*)** :
   - Sur `<=`, `LE` (`<=`, 2 caractères) gagne contre `LT` (`<`, 1 caractère).
   - Sur `ifKnownString`, `IDENTIFIER` (13 caractères) gagne contre `IF` (2 caractères).
   - Sur `.9`, `NUMBER_LITERAL` (2 caractères) gagne contre `DOT` (1 caractère).
2. **En cas d'égalité de longueur, la première règle déclarée gagne** :
   - Sur `if`, `IF` (2 caractères) et `IDENTIFIER` (2 caractères) ont la même longueur → `IF` gagne car il est déclaré **avant** `IDENTIFIER`.

> Si vous placez `IDENTIFIER` **avant** `IF`, aucun mot-clé ne sera jamais reconnu !

### 3.5 Commandes lexicales (`-> ...`)

On peut attacher une ou plusieurs commandes séparées par des virgules à la fin d'une règle lexicale :

| Commande | Effet | Exemple |
|---|---|---|
| `-> skip` | Ignore et jette le texte reconnu (n'atteint ni le parser ni le flux). | `WS : [ \t\r\n\f]+ -> skip ;` |
| `-> channel(HID)` | Envoie le token sur un canal secondaire (`HIDDEN` ou personnalisé). | `COMMENT : '//' ~[\r\n]* -> channel(HIDDEN) ;` |
| `-> type(TOK)` | Change le type du token produit. | `SEMI_ALT : ';;' -> type(SEMI) ;` |
| `-> more` | Continue de lire le prochain token et **concatène** son texte. | Construction progressive d'un token |
| `-> mode(NOM)` | Bascule le lexer vers le mode lexical `NOM`. | Entrée dans un bloc XML/SQL |
| `-> pushMode(NOM)` | Empile le mode actuel et entre dans `NOM`. | Chaînes interpolées `"bonjour ${x}"` |
| `-> popMode` | Revient au mode précédent (dépile). | Sortie d'une interpolation |

### 3.6 Modes lexicaux (`mode ...;`)

Utiles pour les **langages imbriqués** ou l'**interpolation de chaînes** (ex. HTML dans du code, ou `"Bonjour ${nom}"`).

```antlr
lexer grammar TemplateLexer;

// Mode par défaut
OPEN_TAG : '<' -> pushMode(TAG) ;
TEXT     : ~'<'+ ;

// Mode spécifique à l'intérieur d'une balise <...>
mode TAG;
CLOSE_TAG : '>' -> popMode ;
ATTR_NAME : [a-zA-Z_][a-zA-Z0-9_-]* ;
EQUALS    : '=' ;
TAG_WS    : [ \t\r\n]+ -> skip ;
```

*(Non nécessaire dans [MISPL.g4](MISPL.g4), car MISPL n'a ni balises ni chaînes interpolées.)*

---

## 4. Le langage des règles syntaxiques (Parser)

Les règles syntaxiques commencent **impérativement par une minuscule**.

### 4.1 Séquences, alternatives, quantificateurs et `EOF`

```antlr
// Séquence + quantificateur * + fin explicite de fichier EOF
script
    : statement* EOF
    ;

// Alternative | entre plusieurs formes
literal
    : STRING_LITERAL    # StringLit
    | NUMBER_LITERAL    # NumberLit
    | booleanLiteral    # BoolLit
    | QUESTION          # UnknownLit
    ;

// Optionnel ? et répétition avec séparateur
varDeclaration
    : typeName IDENTIFIER (COMMA IDENTIFIER)* SEMI
    ;

// Règle pouvant être vide (epsilon)
optionalSemi
    : SEMI?
    ;
```

> **Pourquoi toujours mettre `EOF` dans la règle racine ?**
> Sans `EOF`, si un script se termine par du texte invalide après une instruction correcte, le parser s'arrête dès qu'il a fini une correspondance valide et **ignore silencieusement** le reste du fichier !

### 4.2 Référencer un token dans une règle de parser

On peut référencer un token de deux façons :

1. **Par son nom de règle lexicale** (recommandé, très clair et propre) :
   `assignmentStatement : assignableTarget ASSIGN expression SEMI ;`
2. **Par son littéral entre apostrophes** :
   `assignmentStatement : assignableTarget ':=' expression ';' ;`

> Attention : dans une **grammaire séparée**, un parser ne peut utiliser `'...'` que si ce littéral exact est déjà défini dans la grammaire lexicale.

### 4.3 Étiquettes d'alternatives (`# Label`)

Sans étiquette, une règle avec `|` génère une seule classe `StatementContext`. Avec des étiquettes, ANTLR4 génère une **sous-classe dédiée** et des méthodes dédiées dans le Listener et le Visitor :

```antlr
statement
    : varDeclaration        # VarDeclStmt
    | assignmentStatement   # AssignStmt
    | ifStatement           # IfStmt
    | whileStatement        # WhileStmt
    | returnStatement       # ReturnStmt
    | expressionStatement   # ExprStmt
    | emptyStatement        # EmptyStmt
    ;
```

Génère automatiquement :
- `VarDeclStmtContext`, `enterVarDeclStmt(...)`, `exitVarDeclStmt(...)`, `visitVarDeclStmt(...)`
- `AssignStmtContext`, `enterAssignStmt(...)`, `exitAssignStmt(...)`, `visitAssignStmt(...)`
- etc.

> Règle ANTLR4 : sur une règle donnée, soit **toutes** les alternatives portent une étiquette `#`, soit **aucune**.

### 4.4 Étiquettes d'éléments (`=`, `+=`)

Permettent de nommer des tokens ou sous-règles précis pour y accéder facilement en Java :

```antlr
// Étiquette simple sur un token ou un groupe de tokens
| op=(PLUS | MINUS) logicExpr          // crée ctx.op (type Token)

// Étiquette simple sur une sous-règle
ifExpr
    : IF cond=expression THEN whenTrue=expression ELSE whenFalse=expression
    ;                                  // crée ctx.cond, ctx.whenTrue, ctx.whenFalse

// Étiquette de liste (+=) : accumule toutes les occurrences dans une List<...>
block
    : stmts+=statement*
    ;                                  // crée ctx.stmts (type List<StatementContext>)
```

Exemple d'usage en Java sur `AddSubExprContext` (de [MISPL.g4](MISPL.g4)) :

```java
String operateur = ctx.op.getText();          // "+" ou "-"
int typeToken    = ctx.op.getType();          // MISPLParser.PLUS ou MISPLParser.MINUS
MISPLParser.LogicExprContext gauche = ctx.logicExpr(0);
MISPLParser.LogicExprContext droite = ctx.logicExpr(1);
```

### 4.5 Priorité et associativité des opérateurs (`<assoc=right>`)

Dans une règle récursive à gauche :
- **Plus haut = plus prioritaire**.
- Par défaut, les opérateurs binaires sont **associatifs à gauche** : `a - b - c` donne `(a - b) - c`.
- Pour un opérateur **associatif à droite** (comme la puissance `^` ou une affectation chaînée `a = b = c`), on ajoute l'option `<assoc=right>` :

```antlr
expr
    : <assoc=right> expr '^' expr    // 2 ^ 3 ^ 2 = 2 ^ (3 ^ 2) = 512
    | expr ('*' | '/') expr          // gauche : (a / b) * c
    | expr ('+' | '-') expr          // gauche : (a - b) + c
    | NUMBER
    ;
```

### 4.6 Règles de réutilisation de mots-clés comme identifiants

Certains langages autorisent des mots-clés comme noms de propriétés (ex. `.order.select`). Ce n'est pas nécessaire dans MISPL (aucun mot-clé n'apparaît après `.` sur les 3 800 scripts), mais voici la technique standard ANTLR4 si besoin :

```antlr
identifier
    : IDENTIFIER
    | ORDER
    | SELECT
    ;
```

### 4.7 Options de règle

Une règle peut aussi recevoir une option locale entre `options { ... }` (plus rarement utile en ANTLR4 moderne), ou être marquée par des éléments de commande de syntaxe.

---

## 5. Fonctionnalités avancées des grammaires ANTLR4

### 5.1 Prédicats sémantiques (`{ condition }?`)

Permettent d'activer ou désactiver dynamiquement une alternative selon un état d'exécution :

```antlr
// Exemple pédagogique : n'autoriser la syntaxe "async" qu'en mode ES2017+
asyncModifier : { version >= 2017 }? 'async' ;
```

> Les prédicats lient la grammaire à un langage cible. À réserver aux cas impossibles à exprimer purement syntaxiquement.

### 5.2 Actions embarquées (`{ code }`)

Du code natif exécuté directement pendant le parsing :

```antlr
line
    : 'print' e=expr { System.out.println($e.text); } ';'
    ;
```

> En ANTLR4, la bonne pratique consiste à **éviter les actions embarquées** et à placer toute la logique métier dans un **Listener** ou un **Visitor** séparé.

### 5.3 Arguments, valeurs de retour et variables locales

Une règle peut déclarer des paramètres, des retours et des variables locales :

```antlr
// Exemple pédagogique en Java
expr returns [int value]
    locals [int temp = 0]
    : a=INT '+' b=INT  { $temp = $a.int + $b.int; $value = $temp; }
    ;
```

### 5.4 Références d'attributs dans une règle (`$x.text`, `$x.line`, …)

| Attribut | Sur un Token `$t` | Sur une règle `$r` |
|---|---|---|
| `.text` | Texte reconnu | Tout le texte de la sous-règle |
| `.type` | Code numérique du token | — |
| `.line` | Numéro de ligne (début 1) | — |
| `.pos` | Colonne (début 0) | — |
| `.index` | Position dans le flux de tokens | — |
| `.start` / `.stop` | — | Premier / dernier `Token` couvert |
| `.ctx` | — | L'objet `ParserRuleContext` associé |

---

## 6. Tous les types d'objets ANTLR4 à connaître (Runtime Java)

Package principal : `org.antlr.v4.runtime.*` (et sous-packages `.tree`, `.atn`, `.dfa`, `.misc`).

Voici la vue d'ensemble des relations entre ces objets :

```mermaid
classDiagram
    class CharStream
    class Lexer
    class Token
    class TokenStream
    class Parser
    class ParseTree
    class RuleContext
    class ParserRuleContext
    class TerminalNode
    class ErrorNode
    class ParseTreeListener
    class ParseTreeVisitor

    CharStream --> Lexer : alimente
    Lexer --> Token : produit
    Token --> TokenStream : stocke dans
    TokenStream --> Parser : lit depuis
    Parser --> ParserRuleContext : construit

    ParseTree <|-- RuleContext
    ParseTree <|-- TerminalNode
    TerminalNode <|-- ErrorNode
    RuleContext <|-- ParserRuleContext
    ParseTreeListener ..> ParseTree : observe
    ParseTreeVisitor ..> ParseTree : visite
```

---

### 6.1 `CharStream` et `CharStreams`

- **Rôle** : flux de caractères en entrée du lexer (abstrait la source : fichier, chaîne, `InputStream`, `Reader`, réseau).
- **Méthodes clés** :
  - `CharStreams.fromFileName(String path)` / `CharStreams.fromPath(Path p, Charset cs)`
  - `CharStreams.fromString(String s)`
  - `CharStreams.fromStream(InputStream in, Charset cs)`
  - `getSourceName()` : nom de la source (affiché dans les erreurs)
  - `getText(Interval)` : extrait une tranche de caractères originale
- **Exemple MISPL** :
  ```java
  CharStream input = CharStreams.fromPath(
      Path.of("examples/82_Order_AttachmentFolder.mispl"),
      StandardCharsets.UTF_8
  );
  ```

---

### 6.2 `Lexer` (et sa sous-classe `MISPLLexer`)

- **Rôle** : consomme un `CharStream` et produit une séquence de `Token` (implémente `TokenSource`).
- **Méthodes clés** :
  - `nextToken()` : lit et retourne le prochain token
  - `getAllTokens()` : lit tous les tokens (sauf `EOF`) dans une `List<? extends Token>`
  - `getVocabulary()` : retourne le `Vocabulary` (noms des tokens)
  - `getLine()` / `getCharPositionInLine()` : position courante
  - `removeErrorListeners()` / `addErrorListener(...)` : personnalise le signalement des erreurs lexicales
- **Exemple** :
  ```java
  MISPLLexer lexer = new MISPLLexer(input);
  Token tok;
  while ((tok = lexer.nextToken()).getType() != Token.EOF) {
      String nom = lexer.getVocabulary().getSymbolicName(tok.getType());
      System.out.printf("L%d:%d  %-16s %s%n",
          tok.getLine(), tok.getCharPositionInLine(), nom, tok.getText());
  }
  ```

---

### 6.3 `Token` et `CommonToken`

- **Rôle** : représente **un** token produit par le lexer. `CommonToken` est l'implémentation standard en mémoire (mutable via `WritableToken`).
- **Méthodes clés** :
  - `getType()` : entier identifiant le type (`MISPLLexer.IF`, `Token.EOF = -1`)
  - `getText()` : lexème exact (ex. `"\"I_DEMO\""`)
  - `getLine()` : numéro de ligne (**commence à 1**)
  - `getCharPositionInLine()` : numéro de colonne (**commence à 0**)
  - `getStartIndex()` / `getStopIndex()` : indices de caractères dans le `CharStream`
  - `getChannel()` : canal (`Token.DEFAULT_CHANNEL = 0`, `Token.HIDDEN_CHANNEL = 1`)
  - `getTokenIndex()` : position du token dans le flux (0, 1, 2, …)
- **Objectif** : localiser précisément une erreur, extraire un identifiant, comparer un opérateur (`ctx.op`), ou réécrire une portion de code source.

---

### 6.4 `Vocabulary`

- **Rôle** : table de correspondance entre les entiers de type de token (`1`, `16`, `38`) et leurs noms lisibles (`IF`, `':='`, `IDENTIFIER`).
- **Méthodes clés** :
  - `getSymbolicName(int tokenType)` → `"ASSIGN"`, `"IDENTIFIER"`
  - `getLiteralName(int tokenType)` → `"'if'"`, `"':='"` (ou `null` pour `IDENTIFIER`)
  - `getDisplayName(int tokenType)` → nom le plus parlant disponible
  - `getMaxTokenType()` → plus grand numéro de token (40 pour MISPL)

---

### 6.5 `TokenStream`, `BufferedTokenStream` et `CommonTokenStream`

- **Rôle** : tamponne les tokens produits par le lexer pour que le parser puisse **avancer, regarder devant (*lookahead*) et revenir en arrière**.
  - `BufferedTokenStream` : conserve tous les tokens (tous canaux confondus).
  - `CommonTokenStream` : sous-classe standard qui **filtre** les tokens sur un seul canal (`DEFAULT_TOKEN_CHANNEL` par défaut), tout en gardant les autres canaux accessibles à la demande.
- **Méthodes clés** :
  - `fill()` : force la lecture immédiate de tous les tokens jusqu'à `EOF`
  - `getTokens()` : retourne tous les tokens déjà lus (tous canaux)
  - `getHiddenTokensToLeft(int tokenIndex)` / `getHiddenTokensToRight(...)` : récupère les tokens cachés (commentaires, espaces) adjacents à un token
  - `getText(ParseTree)` / `getText(Interval)` : reconstruit le texte exact
  - `seek(int index)` : replace le curseur (utile pour un repli `SLL → LL`)
  - `LA(int k)` / `LT(int k)` : inspecte le k-ième type / token à venir
- **Exemple** :
  ```java
  CommonTokenStream tokens = new CommonTokenStream(lexer);
  tokens.fill();
  System.out.println("Nombre total de tokens : " + (tokens.size() - 1));
  ```

---

### 6.6 `Parser` (et sa sous-classe `MISPLParser`)

- **Rôle** : lit un `TokenStream`, vérifie la grammaire et construit l'arbre `ParseTree`.
- **Méthodes clés** :
  - Une méthode par règle de grammaire : `parser.script()`, `parser.expression()`, `parser.ifStatement()`, etc.
  - `getInterpreter()` : accède au `ParserATNSimulator` (pour régler `PredictionMode.SLL` / `LL`)
  - `reset()` : réinitialise l'état avant une nouvelle passe
  - `getNumberOfSyntaxErrors()` : compteur d'erreurs rencontrées
  - `removeErrorListeners()` / `addErrorListener(...)` : remplace la sortie console par votre gestionnaire
  - `setErrorHandler(ANTLRErrorStrategy)` : change la stratégie de récupération d'erreur
  - `setBuildParseTree(boolean)` : à `false`, ne construit pas l'arbre (utile pour valider rapidement la syntaxe sans consommer de mémoire)
  - `setTrace(boolean)` : équivalent programmatique de `grun -trace`

---

### 6.7 Hiérarchie des nœuds d'arbre : `Tree`, `SyntaxTree`, `ParseTree`, `RuleContext`, `ParserRuleContext`

- **`Tree`** : interface générique d'arbre (`getChild(i)`, `getChildCount()`, `getParent()`, `getPayload()`).
- **`SyntaxTree`** : ajoute `getSourceInterval()` (plage de tokens couverte).
- **`ParseTree`** : interface de tout nœud d'un arbre ANTLR4 (`getText()`, `accept(ParseTreeVisitor)`, `toStringTree(Parser)`).
- **`RuleContext`** : nœud interne représentant l'exécution d'une règle (`getRuleIndex()`, `depth()`, `isEmpty()`).
- **`ParserRuleContext`** : implémentation concrète enrichie de la liste `children` et des bornes `getStart()` / `getStop()` (premier et dernier `Token`).
- **Sous-classes `*Context` générées** : une par règle et une par étiquette `#Label` (ex. `MISPLParser.VarDeclarationContext`, `MISPLParser.AddSubExprContext`).

**Méthodes utiles sur un `*Context`** :

```java
// Sur MISPLParser.VarDeclarationContext (ex: "STRING sA, sB;")
ctx.typeName().getText();          // "STRING"
ctx.IDENTIFIER();                  // List<TerminalNode> -> [sA, sB]
ctx.IDENTIFIER(0).getText();       // "sA"
ctx.SEMI().getSymbol().getLine();  // numéro de ligne du ";"
ctx.getStart();                    // Token "STRING"
ctx.getStop();                     // Token ";"
ctx.getParent();                   // VarDeclStmtContext
ctx.getChildCount();               // nombre total d'enfants (tokens + sous-règles)
ctx.toStringTree(parser);          // représentation parenthésée du sous-arbre
```

---

### 6.8 `TerminalNode` et `ErrorNode`

- **`TerminalNode`** : feuille de l'arbre représentant **un token** (ex. `IF`, `IDENTIFIER`, `SEMI`).
  - `getSymbol()` : retourne le `Token` sous-jacent (pour lire ligne, colonne, type).
  - `getText()` : raccourci pour `getSymbol().getText()`.
- **`ErrorNode`** : sous-interface de `TerminalNode` créée lorsqu'un token inattendu ou manquant est rencontré pendant la récupération d'erreur. Permet à un Listener/Visitor de détecter les nœuds erronés (`visitErrorNode` / `visitTerminal`).

---

### 6.9 Gestion des erreurs : `ANTLRErrorListener` et ses implémentations

- **`ANTLRErrorListener`** : interface notifiée des erreurs et diagnostics :
  - `syntaxError(...)` : erreur lexicale ou syntaxique
  - `reportAmbiguity(...)` : ambiguïté détectée en mode `LL`
  - `reportAttemptingFullContext(...)` : bascule `SLL → LL`
  - `reportContextSensitivity(...)` : la décision dépend du contexte d'appel
- **`ConsoleErrorListener`** : listener par défaut (écrit sur `System.err`).
- **`BaseErrorListener`** : classe de base avec méthodes vides à étendre.
- **`DiagnosticErrorListener`** : affiche tous les diagnostics d'ambiguïté (utilisé par `grun -diagnostics`).

**Exemple** :

```java
parser.removeErrorListeners(); // supprime ConsoleErrorListener
parser.addErrorListener(new BaseErrorListener() {
    @Override
    public void syntaxError(Recognizer<?, ?> r, Object offendingSymbol,
                            int line, int charPos, String msg,
                            RecognitionException e) {
        System.err.printf("Erreur MISPL à la ligne %d:%d -> %s%n", line, charPos, msg);
    }
});
```

---

### 6.10 Stratégies de récupération : `ANTLRErrorStrategy`

- **`DefaultErrorStrategy`** (par défaut) : tente de **continuer** après une erreur (insertion/suppression virtuelle de token, resynchronisation sur `;` ou `ENDIF`) afin de signaler plusieurs erreurs en une seule passe.
- **`BailErrorStrategy`** : s'arrête **immédiatement** à la première erreur en levant une `ParseCancellationException`. Très utile combiné avec `PredictionMode.SLL` (échouer vite pour retenter aussitôt en `LL`).

```java
parser.setErrorHandler(new BailErrorStrategy());
```

---

### 6.11 Exceptions : `RecognitionException`

Levées lorsqu'un token ou caractère ne respecte pas la grammaire :

| Classe | Quand elle survient |
|---|---|
| `LexerNoViableAltException` | Caractère inattendu (ex. `@` ou chaîne non fermée en MISPL). |
| `NoViableAltException` | Le parser ne sait pas quelle alternative choisir. |
| `InputMismatchException` | Le token courant ne correspond pas au token attendu (ex. `;` manquant). |
| `FailedPredicateException` | Un prédicat sémantique `{ ... }?` a retourné `false`. |

---

### 6.12 `PredictionMode`

Enumération réglant la précision/vitesse de prédiction :

- `PredictionMode.SLL` : le plus rapide (recommandé en 1re passe).
- `PredictionMode.LL` : exact, utilisé en repli si `SLL` échoue.
- `PredictionMode.LL_EXACT_AMBIG_DETECTION` : le plus strict (pour tester une grammaire et détecter toutes les ambiguïtés réelles).

---

### 6.13 `ParseTreeWalker` et `ParseTreeListener`

- **`ParseTreeWalker`** : moteur qui parcourt un `ParseTree` en profondeur (gauche → droite) et appelle les méthodes `enter*` / `exit*` d'un `ParseTreeListener`.
- **`ParseTreeWalker.DEFAULT`** : instance prête à l'emploi.
- On peut aussi utiliser `ParseTreeWalker.DEFAULT.walk(listener, sousArbre)` sur n'importe quel nœud, pas uniquement la racine !

---

### 6.14 `ParseTreeProperty<V>`

- **Rôle** : table d'annotation associant une valeur typée `V` à chaque nœud `ParseTree` (basée sur un `IdentityHashMap`).
- **Objectif** : indispensable pour **attacher des résultats intermédiaires** à un arbre lors d'un parcours avec un **Listener** (qui retourne `void`).
- **Exemple** : évaluer des expressions ou annoter chaque expression avec son type (`"STRING"`, `"INTEGER"`, `"LOGICAL"`).

```java
ParseTreeProperty<String> types = new ParseTreeProperty<>();

// Dans un Listener :
@Override
public void exitStringLit(MISPLParser.StringLitContext ctx) {
    types.put(ctx, "STRING");
}

@Override
public void exitLiteralExpr(MISPLParser.LiteralExprContext ctx) {
    types.put(ctx, types.get(ctx.literal()));
}
```

---

### 6.15 `TokenStreamRewriter`

- **Rôle** : modifie du code source (renommage, insertion, suppression) **en conservant exactement le formatage et les commentaires d'origine**, sans avoir à réécrire un pretty-printer !
- **Méthodes clés** :
  - `replace(Token start, Token stop, Object text)`
  - `insertBefore(Token t, Object text)` / `insertAfter(Token t, Object text)`
  - `delete(Token start, Token stop)`
  - `getText()` : retourne le code source transformé
- **Exemple MISPL** : remplacer le mot-clé `YES` par `TRUE` et `NO` par `FALSE` dans un script :

```java
CommonTokenStream tokens = new CommonTokenStream(lexer);
MISPLParser parser = new MISPLParser(tokens);
ParseTree tree = parser.script();
TokenStreamRewriter rewriter = new TokenStreamRewriter(tokens);

ParseTreeWalker.DEFAULT.walk(new MISPLBaseListener() {
    @Override
    public void enterBooleanLiteral(MISPLParser.BooleanLiteralContext ctx) {
        if (ctx.YES() != null) {
            rewriter.replace(ctx.YES().getSymbol(), "TRUE");
        } else if (ctx.NO() != null) {
            rewriter.replace(ctx.NO().getSymbol(), "FALSE");
        }
    }
}, tree);

System.out.println(rewriter.getText());
```

---

## 7. Principe détaillé du Listener et du Visitor

Prenons le script MISPL minimal :

```mispl
STRING s;
s := "OK";
```

Son arbre syntaxique simplifié est :

```mermaid
flowchart TD
    S["script"] --> D["statement (#VarDeclStmt)"]
    S --> A["statement (#AssignStmt)"]
    D --> VD["varDeclaration"]
    VD --> T["typeName: STRING"]
    VD --> ID["IDENTIFIER: s"]
    VD --> SE1["SEMI: ;"]
    A --> AS["assignmentStatement"]
    AS --> TG["assignableTarget: s"]
    AS --> EQ["ASSIGN: :="]
    AS --> EX["expression -> 'OK'"]
    AS --> SE2["SEMI: ;"]
```

### 7.1 Fonctionnement du Listener (modèle événementiel / *push*)

Le Listener fonctionne comme un **parcours guidé automatique** (similaire à SAX en XML) :

1. Vous appelez `ParseTreeWalker.DEFAULT.walk(monListener, tree)`.
2. Pour chaque nœud visité, ANTLR4 appelle :
   - `enterEveryRule(ctx)` puis `enter<Règle>(ctx)` en **descendant** ;
   - les méthodes `enter`/`exit` de tous ses enfants (ou `visitTerminal` pour chaque token) ;
   - `exit<Règle>(ctx)` puis `exitEveryRule(ctx)` en **remontant**.

**Trace d'appel sur `STRING s; s := "OK";`** :

```text
enterScript(ctx)
  enterVarDeclStmt(ctx)
    enterVarDeclaration(ctx)
      enterTypeName(ctx)
        visitTerminal("STRING")
      exitTypeName(ctx)
      visitTerminal("s")
      visitTerminal(";")
    exitVarDeclaration(ctx)
  exitVarDeclStmt(ctx)
  enterAssignStmt(ctx)
    enterAssignmentStatement(ctx)
      ...
    exitAssignmentStatement(ctx)
  exitAssignStmt(ctx)
exitScript(ctx)
```

**Caractéristiques** :
- Le Listener ne **décide pas** quels enfants sont parcourus (tout l'arbre est visité).
- Toutes les méthodes retournent `void` → on accumule les résultats dans des champs ou via `ParseTreeProperty<V>`.
- On utilise `MISPLBaseListener` pour ne surcharger **que** les méthodes qui nous intéressent.
- **Idéal pour** : validation, linting, collecte de symboles/dépendances, métriques simples, réécriture avec `TokenStreamRewriter`.

### 7.2 Fonctionnement du Visitor (modèle récursif / *pull*)

Le Visitor fonctionne comme un **parcours contrôlé manuellement** (design pattern *Visitor* classique) :

1. Vous appelez `Object resultat = monVisitor.visit(tree)`.
2. Chaque nœud possède une méthode générée `accept(ParseTreeVisitor)` qui appelle la bonne méthode `visit<Règle>(this)`.
3. **C'est votre méthode `visit...` qui décide** :
   - si elle visite les enfants (via `visit(ctx.enfant())` ou `visitChildren(ctx)`) ;
   - dans quel ordre (indispensable pour évaluer `IF cond THEN a ELSE b` sans exécuter les deux branches !) ;
   - quelle valeur de type `T` elle retourne.

**Mécanisme interne de `MISPLBaseVisitor<T>`** :

- Par défaut, `visitXxx(ctx)` appelle `visitChildren(ctx)`.
- `visitChildren(ctx)` boucle sur tous les enfants et combine leurs retours via :
  - `defaultResult()` → retourne `null` par défaut (souvent redéfini à `0`, `""`, etc.).
  - `aggregateResult(aggregate, nextResult)` → retourne `nextResult` par défaut (redéfini pour additionner, concaténer…).
  - `shouldVisitNextChild(node, currentResult)` → permet d'arrêter prématurément la boucle (court-circuit).

**Exemple concret : pourquoi `IF` impose un Visitor ?**

Dans un interpréteur MISPL :

```java
@Override
public Object visitIfExpression(MISPLParser.IfExpressionContext ctx) {
    Boolean cond = (Boolean) visit(ctx.expression(0));
    if (Boolean.TRUE.equals(cond)) {
        return visit(ctx.expression(1)); // n'évalue QUE la branche THEN !
    } else {
        return visit(ctx.expression(2)); // n'évalue QUE la branche ELSE !
    }
}
```

Avec un Listener, les deux branches auraient été parcourues automatiquement.

### 7.3 Synthèse : Listener vs Visitor vs TokenStreamRewriter

| Besoin | Meilleur outil |
|---|---|
| Lister toutes les variables / fonctions / appels d'un script | **Listener** (`MISPLBaseListener`) |
| Collecter des erreurs sémantiques sur tout l'arbre | **Listener** |
| Annoter les types de chaque expression | **Listener** + `ParseTreeProperty<String>` |
| Interpréter / évaluer un script (avec `IF`, `WHILE`) | **Visitor** (`MISPLBaseVisitor<Object>`) |
| Transformer un arbre en AST métier ou traduire MISPL → Java/SQL | **Visitor** (`MISPLBaseVisitor<Node>`) |
| Calculer une métrique agrégée (ex. complexité cyclomatique) | **Visitor** (`MISPLBaseVisitor<Integer>`) |
| Modifier ponctuellement un script en gardant commentaires et espaces | **Listener** + `TokenStreamRewriter` |

---

## 8. Rôle de chaque fichier généré

Lorsque vous lancez :

```bash
./antlr4 -listener -visitor -o generated MISPL.g4
```

ANTLR4 produit **10 fichiers** dans [generated](generated). Voici le rôle exact de chacun :

### 8.1 `MISPLLexer.java`

- Sous-classe de `org.antlr.v4.runtime.Lexer`.
- Contient :
  - les constantes numériques des tokens (`IF = 1`, `ASSIGN = 16`, `IDENTIFIER = 38`, `WS = 40`, …) ;
  - la table `VOCABULARY` (noms littéraux et symboliques) ;
  - les noms des règles (`ruleNames`), des canaux (`channelNames`) et des modes (`modeNames`) ;
  - l'automate lexical compressé (`_serializedATN`) et le cache DFA (`_decisionToDFA`) permettant une tokenisation très rapide.

### 8.2 `MISPLParser.java`

- Sous-classe de `org.antlr.v4.runtime.Parser`.
- Contient :
  - les mêmes constantes de tokens (`IF = 1`, …) ;
  - les indices de règles (`RULE_script = 0`, `RULE_statement = 1`, …, `RULE_booleanLiteral = 17`) ;
  - **une méthode Java par règle** (`script()`, `statement()`, `varDeclaration()`, `logicExpr()`, …) ;
  - **une classe interne statique `*Context` par règle et par étiquette `#Label`** (ex. `ScriptContext`, `VarDeclStmtContext`, `MemberOrMethodExprContext`), avec :
    - des accesseurs typés vers les sous-règles et tokens enfants ;
    - `enterRule(ParseTreeListener)` / `exitRule(ParseTreeListener)` (branchement du Listener) ;
    - `accept(ParseTreeVisitor<T>)` (branchement du Visitor) ;
  - l'automate syntaxique compressé (`_serializedATN`) et le cache DFA partagé (`_sharedContextCache`).

### 8.3 `MISPLListener.java`

- **Interface** étendant `ParseTreeListener`.
- Déclare une paire de méthodes `enter<Nom>(...)` et `exit<Nom>(...)` pour **chaque règle et chaque étiquette `#Label`** de [MISPL.g4](MISPL.g4) (ex. `enterVarDeclaration` / `exitVarDeclaration`, `enterIfStmt` / `exitIfStmt`).
- À implémenter directement si vous voulez être forcé par le compilateur Java de traiter **100 %** des règles (utile pour ne rien oublier lors d'une refonte de grammaire).

### 8.4 `MISPLBaseListener.java`

- **Classe concrète** implémentant `MISPLListener` avec des méthodes **vides** `{ }`.
- Contient aussi les méthodes génériques `enterEveryRule`, `exitEveryRule`, `visitTerminal` et `visitErrorNode`.
- **C'est la classe à étendre dans 95 % des cas**, afin de ne surcharger que les quelques règles utiles.

### 8.5 `MISPLVisitor.java`

- **Interface générique** `MISPLVisitor<T>` étendant `ParseTreeVisitor<T>`.
- Déclare une méthode `T visit<Nom>(...)` pour **chaque règle et chaque étiquette `#Label`** (ex. `T visitScript(ScriptContext ctx)`, `T visitAddSubExpr(AddSubExprContext ctx)`).
- Le paramètre `T` est le type retourné par votre visite (`Integer`, `String`, `Object`, `Void`, ou une classe AST maison).

### 8.6 `MISPLBaseVisitor.java`

- **Classe concrète générique** `MISPLBaseVisitor<T>` étendant `AbstractParseTreeVisitor<T>` et implémentant `MISPLVisitor<T>`.
- Chaque méthode `visit<Nom>(ctx)` y est implémentée par défaut comme :
  ```java
  @Override
  public T visitVarDeclaration(MISPLParser.VarDeclarationContext ctx) {
      return visitChildren(ctx);
  }
  ```
- **C'est la classe à étendre** pour écrire un visiteur personnalisé sans devoir implémenter les ~40 méthodes manuellement.

### 8.7 `MISPL.tokens` et `MISPLLexer.tokens`

- Fichiers texte associant chaque nom de token et chaque littéral à son **identifiant numérique entier**.
- Extrait réel de [generated/MISPL.tokens](generated/MISPL.tokens) :
  ```text
  IF=1
  THEN=2
  ...
  ASSIGN=16
  ...
  STRING_LITERAL=36
  NUMBER_LITERAL=37
  IDENTIFIER=38
  BLOCK_COMMENT=39
  WS=40
  'if'=1
  'then'=2
  ```
- **À quoi ils servent ?**
  - Permettent à une autre grammaire (ex. une grammaire parser séparée avec `options { tokenVocab = MISPLLexer; }`) de partager exactement les mêmes codes numériques de tokens.
  - Dans une grammaire combinée, `MISPL.tokens` et `MISPLLexer.tokens` sont identiques (générés par symétrie avec le mode séparé).

### 8.8 `MISPL.interp` et `MISPLLexer.interp`

- Fichiers texte décrivant les métadonnées internes (noms de tokens, règles, canaux, modes et **ATN sérialisé** sous forme lisible/numérique).
- **À quoi ils servent ?**
  - Utilisés par les **plugins d'IDE** (IntelliJ ANTLR plugin, extension VS Code ANTLR4), le débogueur ANTLR et les classes `LexerInterpreter` / `ParserInterpreter` pour interpréter et tester une grammaire **sans devoir compiler le code Java**.

### 8.9 Tableau récapitulatif

| Fichier | Indispensable à l'exécution Java ? | Rôle principal |
|---|---|---|
| `MISPLLexer.java` | **Oui** | Transforme les caractères en tokens |
| `MISPLParser.java` | **Oui** | Transforme les tokens en `ParseTree` |
| `MISPLListener.java` | Oui (si Listener utilisé) | Contrat complet du Listener |
| `MISPLBaseListener.java` | Recommandé (si Listener utilisé) | Classe de base vide du Listener |
| `MISPLVisitor.java` | Oui (si Visitor utilisé) | Contrat générique `<T>` du Visitor |
| `MISPLBaseVisitor.java` | Recommandé (si Visitor utilisé) | Classe de base par défaut du Visitor |
| `MISPL.tokens` / `MISPLLexer.tokens` | Non à l'exécution (utile au build) | Table des IDs numériques de tokens (`tokenVocab`) |
| `MISPL.interp` / `MISPLLexer.interp` | Non à l'exécution (utile aux IDE) | Interprétation ATN sans compilation |

---

## Pour aller plus loin dans ce dépôt

- Tester et lancer les commandes au quotidien : [GUIDE_ANTLR4.md](GUIDE_ANTLR4.md)
- Consulter la grammaire complète commentée : [MISPL.g4](MISPL.g4)
- Explorer les 3 800 scripts réels : dossier [examples](examples)
- Inspecter les sources générées : dossier [generated](generated)

---

## Licence

TONDEUR, Hervé, copyleft (c) 2027

Ce projet est distribué sous licence **Apache License, Version 2.0**.
Voir le fichier [LICENSE](LICENSE) pour le texte complet de la licence.

Vous ne pouvez utiliser ce fichier que conformément aux termes de la licence :
<http://www.apache.org/licenses/LICENSE-2.0>

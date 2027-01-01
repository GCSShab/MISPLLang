# Guide utilisateur du langage MISPL

Ce guide s'adresse à des programmeurs qui découvrent **MISPL** et souhaitent
écrire ou lire des scripts sans connaître le langage. Il décrit la syntaxe
acceptée par la grammaire [`MISPL.g4`](MISPL.g4) et le comportement du
compilateur/runtime **MISPLLang** fourni dans ce dépôt.

> **À propos du périmètre.** MISPL est un langage de script à typage dynamique
> utilisé pour décrire des règles métier (notamment en biologie médicale). La
> grammaire définit la syntaxe du langage ; les fonctions et objets métier
> (`.Order`, `.Result`, `AddRequest`, etc.) sont fournis par le moteur hôte.
> Le runtime autonome de ce dépôt implémente les fonctions intégrées décrites
> plus loin et permet d'injecter des valeurs de contexte avec `--ctx`. Sans
> moteur hôte ni contexte, un membre ou une fonction externe vaut `?`.

## Table des matières

1. [Découvrir MISPL en cinq minutes](#1-découvrir-mispl-en-cinq-minutes)
2. [Règles d'écriture du code](#2-règles-décriture-du-code)
3. [Valeurs et types](#3-valeurs-et-types)
4. [Variables et affectation](#4-variables-et-affectation)
5. [Expressions et opérateurs](#5-expressions-et-opérateurs)
6. [Conditions](#6-conditions)
7. [Boucles](#7-boucles)
8. [Fonctions et bibliothèque intégrée](#8-fonctions-et-bibliothèque-intégrée)
9. [Objets, contexte et indexation](#9-objets-contexte-et-indexation)
10. [Exemples complets (dont un exemple complexe)](#10-exemples-complets)
11. [Limites, pièges et bonnes pratiques](#11-limites-pièges-et-bonnes-pratiques)
12. [Résumé syntaxique](#12-résumé-syntaxique)

---

## 1. Découvrir MISPL en cinq minutes

Un programme MISPL est un fichier texte d'extension `.mispl`, constitué d'une
suite d'**instructions** exécutées de haut en bas. Il n'y a pas de fonction
utilisateur à déclarer : le script lui-même est le programme. La valeur finale
est produite par l'instruction `RETURN`.

### Premier programme

Créez le fichier `bonjour.mispl` :

```mispl
/* Mon premier programme MISPL */
Message("Bonjour, MISPL !");
RETURN 21 * 2;
```

Compilez et exécutez-le depuis la racine du dépôt :

```bash
./misplc -r bonjour.mispl
```

Sortie :

```text
Bonjour, MISPL !
42
```

Explication ligne par ligne :

| Élément | Rôle |
|---|---|
| `/* ... */` | Commentaire ignoré par le compilateur. |
| `Message("Bonjour, MISPL !");` | Appelle la fonction intégrée `Message`, qui affiche une ligne. |
| `RETURN 21 * 2;` | Termine le script en renvoyant le résultat de `21 * 2`. Le runtime imprime la valeur retournée (`42`). |

Une instruction se termine en général par un **point-virgule** `;`, y compris
les blocs `IF ... ENDIF;` et `WHILE ... DONE;`.

### Ce que MISPL n'est pas

Pour un programmeur habitué à C, Java, Python ou JavaScript, quelques
différences sont importantes :

- l'affectation s'écrit `:=` et l'égalité s'écrit `=` ;
- les blocs utilisent des mots-clés explicites : `IF ... THEN ... ENDIF;` et
  `WHILE ... DO ... DONE;` ;
- les mots-clés, noms de variables et noms de fonctions sont **insensibles à la
  casse** ;
- les types déclarés sont indicatifs : les valeurs sont **typées dynamiquement** ;
- il n'y a **pas** de fonctions utilisateur, de tableaux, de `switch`, de
  `for`, de `break` ni de `continue` ;
- la valeur inconnue `?` fait partie du langage.

### Où trouver des exemples

- `samples/` contient six exemples pédagogiques compilables et exécutables ;
- `examples/` contient un grand corpus de scripts métier réels ;
- les sections suivantes proposent de nombreux exemples autonomes.

---

## 2. Règles d'écriture du code

### 2.1 Casse et espaces

MISPL ne distingue pas les majuscules et les minuscules pour les **mots-clés**,
les **identifiants**, les **noms de fonctions** et les **noms de types**. Les
trois écritures suivantes de l'ouverture d'un bloc `IF` sont équivalentes :

```mispl
IF Total > 10 THEN
if total > 10 then
If TOTAL > 10 Then
```

En revanche, la casse est conservée dans les **chaînes de caractères** :
`"Bonjour"` et `"bonjour"` sont deux textes différents. Les comparaisons `=` et
`<>` sur les chaînes tiennent compte de la casse.

Les espaces, tabulations et retours à la ligne sont libres : ils séparent les
éléments mais n'ont pas d'autre effet. Une instruction peut donc être écrite
sur plusieurs lignes.

### 2.2 Commentaires

MISPL ne reconnaît que les commentaires de bloc `/* ... */`. Ils peuvent être
imbriqués :

```mispl
/* Commentaire principal
   /* commentaire imbriqué */
   fin du commentaire principal */
Message("Visible");
```

Il n'existe pas de commentaire de ligne `//` ni `--`. Le contenu d'un
commentaire n'est pas exécuté.

### 2.3 Identifiants

Un identifiant (variable, type, fonction, membre) commence par une lettre ou
un souligné `_`, puis contient des lettres, des chiffres ou des soulignés :

```text
sNom, total_1, _temporaire, cRES
```

Les caractères accentués ne sont pas autorisés dans les identifiants. Les
mots-clés (`IF`, `THEN`, `YES`, `RETURN`, etc.) ne peuvent pas servir
d'identifiants.

### 2.4 Ponctuation et symboles

| Symbole | Usage |
|---|---|
| `;` | Fin d'instruction ou de bloc. |
| `:=` | Affectation. |
| `=` | Test d'égalité. |
| `<>` | Test d'inégalité (« différent de »). |
| `(` `)` | Appel de fonction, regroupement d'expressions, conditionnelle en ligne. |
| `[` `]` | Indexation (sélection énumérée, voir section 9.5). |
| `.` | Accès à un membre de contexte ou à une méthode. |
| `,` | Séparation des arguments ou des variables déclarées. |

---

## 3. Valeurs et types

### 3.1 Typage dynamique et déclarations indicatives

Une variable peut contenir successivement un entier, une chaîne ou un booléen :
le type n'est pas vérifié à l'exécution. Une déclaration comme `INTEGER n;`
sert à documenter l'intention du programmeur et à créer la variable ; elle
n'impose rien.

Les noms de types conventionnels rencontrés dans les scripts sont :

| Type déclaré | Valeur généralement associée | Exemple de valeur |
|---|---|---|
| `INTEGER` | Nombre entier | `42`, `-7` |
| `FRACTIONAL` | Nombre décimal | `3.14`, `.5` |
| `STRING` | Chaîne de caractères | `"texte"` |
| `LOGICAL` | Booléen | `YES`, `NO`, `TRUE`, `FALSE` |
| `DATE`, `DATETIME` | Date ou horodatage (souvent texte ou entier) | `"2027-01-01"` |
| `ENUMERATED` | Valeur énumérée | `MailPriority["High"]` |
| `ORDER`, `RESULT`, `SPECIMEN`, `PERSON`, `WARD`, ... | Objet métier ou chemin de contexte | `.Order`, `.Result` |

Un nom de type est en fait n'importe quel identifiant : la grammaire accepte
aussi bien `INTEGER x;` que `ORDER cOrder;` ou `MON_TYPE x;`.

### 3.2 Littéraux

| Type de valeur | Syntaxe | Exemples |
|---|---|---|
| Entier | Suite de chiffres | `0`, `42`, `1000000` |
| Fractionnel | Chiffres, point, chiffres ; point initial accepté | `3.14`, `.5`, `0.25` |
| Chaîne | Entre guillemets doubles | `"Bonjour"`, `""` |
| Booléen | `YES`, `NO`, `TRUE`, `FALSE` (insensibles à la casse) | `YES`, `false` |
| Inconnu | `?` | `?` |

Points à retenir :

- il n'y a **pas de guillemets simples** pour les chaînes ;
- `1.` n'est pas un nombre valide (il faut un chiffre après le point) ;
- la notation exponentielle (`1e3`) n'existe pas ;
- `YES` et `TRUE` sont équivalents, ainsi que `NO` et `FALSE` ;
- un signe `-` devant un nombre est un opérateur unaire : `-5` est l'expression
  « moins appliqué à 5 ».

### 3.3 Chaînes de caractères

Une chaîne est délimitée par des guillemets doubles. Pour inclure un guillemet
double dans la chaîne, on le double (`""`). L'antislash `\` est un caractère
ordinaire : il n'introduit **aucune séquence d'échappement**.

```mispl
Message("Il a dit ""bonjour"".");
Message("Chemin : C:\dossier\fichier.txt");
Message("Ligne 1" + Chr(10) + "Ligne 2");
```

Sortie :

```text
Il a dit "bonjour".
Chemin : C:\dossier\fichier.txt
Ligne 1
Ligne 2
```

Une chaîne ne peut pas contenir de retour à la ligne littéral : pour produire
un saut de ligne, utilisez `Chr(10)`.

### 3.4 Valeur inconnue `?`

`?` représente une valeur absente ou non calculable. C'est notamment la valeur
initiale d'une variable déclarée, le résultat d'un accès à un membre absent du
contexte, d'une fonction externe non fournie ou d'une opération impossible
(division par zéro, conversion invalide).

```mispl
INTEGER x;
Message("x vaut ? : " + (x = ?));
x := 10;
Message("x vaut " + x);
```

Sortie :

```text
x vaut ? : TRUE
x vaut 10
```

### 3.5 Conversion en texte

Lorsqu'une valeur est affichée ou concaténée à une chaîne avec `+` :

| Valeur | Texte produit |
|---|---|
| Entier | Écriture décimale (`42`) |
| Fractionnel | Format court, jusqu'à 15 chiffres significatifs (`3.5`, `0.25`) |
| Booléen | `TRUE` ou `FALSE` |
| Chaîne | Son contenu, sans guillemets |
| Inconnu `?` | Chaîne vide `""` |
| Objet de contexte | Chemin ou texte de l'objet |

Pour un affichage contrôlé, utilisez `ToString`, `IntegerToString` ou
`FractionalToString` (section 8).

### 3.6 Valeurs considérées comme vraies ou fausses

Les conditions (`IF`, `WHILE`, `AND`, `OR`, `NOT`) n'exigent pas un booléen
strict : toute valeur est interprétée selon sa « vérité ».

| Valeur | Interprétation |
|---|---|
| `?` | Faux |
| `NO`, `FALSE` | Faux |
| `0`, `0.0` | Faux |
| `""` (chaîne vide) | Faux |
| `YES`, `TRUE` | Vrai |
| Nombre non nul | Vrai |
| Chaîne non vide | Vrai |
| Objet de contexte | Vrai |

```mispl
IF "texte" THEN
    Message("Une chaîne non vide est vraie");
ENDIF;
IF 0 THEN
    Message("Jamais affiché");
ELSE
    Message("Zéro est faux");
ENDIF;
```

Sortie :

```text
Une chaîne non vide est vraie
Zéro est faux
```

---

## 4. Variables et affectation

### 4.1 Déclaration

On déclare une ou plusieurs variables avec un nom de type suivi d'un ou
plusieurs identifiants séparés par des virgules :

```mispl
INTEGER compteur;
STRING nom, prenom;
FRACTIONAL prix, remise;
LOGICAL actif;
```

Une déclaration ne permet pas d'affecter une valeur initiale :

```mispl
INTEGER x := 10;     /* incorrect */
INTEGER x;           /* correct */
x := 10;
```

Une variable déclarée vaut `?` jusqu'à sa première affectation. La déclaration
est ignorée par la suite : `STRING n; n := 42;` est accepté.

### 4.2 Affectation

L'opérateur d'affectation est `:=` :

```mispl
INTEGER age;
age := 30;
age := age + 1;
Message("Âge : " + age);
```

Sortie :

```text
Âge : 31
```

L'expression de droite est évaluée avant l'affectation. Une affectation est une
instruction : elle se termine par `;` et ne produit pas de valeur utilisable
dans une expression.

### 4.3 Variables et casse

Les noms de variables sont insensibles à la casse :

```mispl
INTEGER Total;
total := 10;
TOTAL := Total + 5;
Message(total);      /* affiche 15 */
```

### 4.4 Portée des variables

Les variables ont une portée de script : une variable déclarée ou affectée dans
un `IF` ou une boucle reste accessible après le bloc.

```mispl
IF YES THEN
    x := 10;
    INTEGER y;
    y := 2;
ENDIF;
RETURN x + y;    /* 12 */
```

La grammaire n'oblige pas à déclarer une variable avant de l'utiliser. Dans le
compilateur MISPLLang, une variable non déclarée est créée automatiquement avec
la valeur `?`. Déclarer les variables reste une bonne pratique de lisibilité.

### 4.5 Affectation d'un membre de contexte

La cible d'une affectation peut être un chemin de membres, avec ou sans point
initial (voir section 9) :

```mispl
.Counter := 10;
.Counter := .Counter + 5;
```

Une affectation à `.Membre` modifie le **contexte**, pas une variable locale.
`Counter` vaut alors `15` dans le contexte.

---

## 5. Expressions et opérateurs

### 5.1 Opérateurs disponibles

| Catégorie | Opérateurs | Exemple | Résultat |
|---|---|---|---|
| Arithmétique | `+`, `-`, `*`, `/` | `(1 + 2) * 3` | `9` |
| Concaténation | `+` | `"Total : " + 42` | `"Total : 42"` |
| Unaires | `+`, `-` | `-5`, `-(2 + 3)` | `-5`, `-5` |
| Comparaison | `=`, `<>`, `<`, `<=`, `>`, `>=` | `3 <= 3` | `TRUE` |
| Négation | `NOT`, `!` | `NOT (x = 0)` | Booléen |
| Et logique | `AND` | `x > 0 AND x < 10` | Booléen |
| Ou logique | `OR` | `x = 1 OR x = 2` | Booléen |
| Regroupement | `( ... )` | `(a + b) * c` | Priorité modifiée |
| Conditionnelle | `IF ... THEN ... ELSE ...` | `(IF ok THEN 1 ELSE 0)` | Selon la condition |
| Accès membre | `.` | `.Order.Issuer` | Valeur du contexte |
| Appel de méthode | `.` et `( ... )` | `.Issuer.IsGroupMember("P1")` | Valeur du contexte |
| Indexation | `[ ... ]` | `MailPriority["High"]` | `"High"` |

Il n'existe pas d'opérateur modulo `%`, de puissance `**`, d'incrémentation
`++`, ni d'affectation composée `+=`. Écrivez par exemple :

```mispl
x := x + 1;
```

### 5.2 Priorité des opérateurs

Du plus prioritaire au moins prioritaire :

| Priorité | Opérateurs | Associativité |
|---|---|---|
| 1 (la plus forte) | `.` (membre, méthode), `[ ]` (indexation) | De gauche à droite |
| 2 | `+`, `-` unaires | Préfixes |
| 3 | `*`, `/` | De gauche à droite |
| 4 | `+`, `-` binaires | De gauche à droite |
| 5 | `=`, `<>`, `<`, `<=`, `>`, `>=` | De gauche à droite |
| 6 | `NOT`, `!` | Préfixe |
| 7 | `AND` | De gauche à droite |
| 8 (la plus faible) | `OR` | De gauche à droite |

Conséquences utiles :

- `2 + 3 * 4` vaut `14`, pas `20` ;
- `NOT a = b` signifie `NOT (a = b)`, car la comparaison est plus prioritaire
  que `NOT` ;
- `a AND b OR c` signifie `(a AND b) OR c` ;
- en cas de doute, ajoutez des parenthèses.

Les comparaisons enchaînées comme `1 < x < 10` ne doivent pas être utilisées :
elles s'évaluent de gauche à droite et donnent un résultat inattendu. Écrivez
`x > 1 AND x < 10`.

### 5.3 Arithmétique et concaténation

- `+`, `-`, `*`, `/` opèrent sur les nombres.
- Si l'un des opérandes de `+` est une chaîne, `+` **concatène** les deux
  valeurs converties en texte.
- La division de deux entiers donne un entier si le quotient est exact, sinon
  un fractionnel : `6 / 3` vaut `2`, `7 / 2` vaut `3.5`.
- Une division par zéro produit `?`.
- Une opération impossible (par exemple numérique sur un texte non convertible)
  produit `?`.

```mispl
Message(6 / 3);
Message(7 / 2);
Message("Division par zéro : [" + (1 / 0) + "]");
Message("Résultat : " + 7 / 2);
```

Sortie :

```text
2
3.5
Division par zéro : []
Résultat : 3.5
```

Dans la dernière ligne, `/` est plus prioritaire que `+` : l'expression
`"Résultat : " + 7 / 2` équivaut donc à `"Résultat : " + (7 / 2)`, et non à
`("Résultat : " + 7) / 2`. Pour rendre l'intention évidente, écrivez
explicitement :

```mispl
Message("Résultat : " + (7 / 2));    /* Résultat : 3.5 */
```

Autres exemples :

```mispl
Message("Total : " + 42);            /* Total : 42 */
Message("1" + 2);                    /* 12, concaténation */
Message(1 + 2);                      /* 3, addition */
Message("Inconnu : [" + ? + "]");    /* Inconnu : [] */
```

### 5.4 Comparaisons

Les opérateurs de comparaison renvoient un booléen (`TRUE` ou `FALSE`).

- Deux nombres sont comparés numériquement (`2 < 10` est vrai).
- Deux chaînes sont comparées lexicalement, **en tenant compte de la casse**.
- Deux booléens sont comparés entre eux.
- Pour des valeurs de types différents, la comparaison se fait sur leur texte.
- `?` se compare comme une valeur inconnue :
  - `? = ?` vaut `TRUE` ;
  - `? = 5` vaut `FALSE` ;
  - `? <> 5` vaut `TRUE` ;
  - `? < 5`, `? > 5`, etc. valent `FALSE`.

```mispl
Message("A" = "a");           /* FALSE */
Message("A" <> "a");          /* TRUE */
Message(5 = "5");             /* TRUE (comparaison textuelle) */
Message(? <> 0);              /* TRUE */
```

Pour tester si une valeur est connue, comparez-la à `?` :

```mispl
IF valeur <> ? AND valeur <> "" THEN
    Message("Valeur renseignée : " + valeur);
ENDIF;
```

### 5.5 Opérateurs logiques

`AND` et `OR` utilisent l'évaluation **court-circuitée** :

- dans `A AND B`, `B` n'est évalué que si `A` est vrai ;
- dans `A OR B`, `B` n'est évalué que si `A` est faux.

Le résultat est toujours un booléen (`TRUE` ou `FALSE`), même si les opérandes
ne sont pas des booléens :

```mispl
Message(5 AND 7);            /* TRUE */
Message("" OR 0);            /* FALSE */
Message(NOT ?);              /* TRUE */
Message(! (1 = 2));          /* TRUE */
```

L'évaluation court-circuitée permet d'écrire des tests sûrs :

```mispl
IF liste <> ? AND Len(liste) > 0 THEN
    Message("Liste non vide");
ENDIF;
```

Si `liste` vaut `?`, la comparaison `liste <> ?` est fausse et `Len(liste)`
n'est pas évalué.

---

## 6. Conditions

### 6.1 Instruction `IF`

Syntaxe :

```text
IF condition THEN
    instructions
ELSE
    instructions
ENDIF;
```

La partie `ELSE` est optionnelle. `ENDIF` est obligatoire et doit être suivi
d'un point-virgule.

```mispl
INTEGER note;
STRING mention;

note := 14;

IF note >= 16 THEN
    mention := "Très bien";
ELSE
    mention := "Bien ou moins";
ENDIF;

Message("Mention : " + mention);
```

Sortie :

```text
Mention : Bien ou moins
```

Pour tester plusieurs cas, imbriquez les `IF`. Il n'existe pas de mot-clé
`ELSIF` ou `ELSEIF` :

```mispl
IF note >= 16 THEN
    mention := "Très bien";
ELSE
    IF note >= 14 THEN
        mention := "Bien";
    ELSE
        IF note >= 12 THEN
            mention := "Assez bien";
        ELSE
            mention := "Passable ou insuffisant";
        ENDIF;
    ENDIF;
ENDIF;
```

Une condition peut être n'importe quelle expression : entier, chaîne, booléen,
appel de fonction, comparaison, combinaison logique, etc.

### 6.2 Conditionnelle en ligne

Il existe aussi une forme **expression** de `IF`, utilisable dans une
affectation, un `RETURN`, un argument de fonction ou entre parenthèses :

```text
IF condition THEN valeur_si_vrai ELSE valeur_si_faux
```

Contrairement à l'instruction `IF`, elle ne forme pas un bloc terminé par
`ENDIF;` et **exige toujours un `ELSE`**.

```mispl
INTEGER age;
STRING statut;

age := 20;
statut := IF age >= 18 THEN "majeur" ELSE "mineur";
Message("Statut : " + statut);

Message("Alerte : " + (IF age < 18 THEN "oui" ELSE "non"));
```

Sortie :

```text
Statut : majeur
Alerte : non
```

Règles d'usage :

- en début d'instruction, `IF` est interprété comme l'instruction de bloc ; une
  conditionnelle en ligne ne peut donc pas constituer une instruction seule ;
- lorsqu'elle est utilisée comme opérande d'une opération plus large, mettez-la
  entre parenthèses : `(IF c THEN a ELSE b) + 1` ;
- les conditionnelles en ligne peuvent être imbriquées, par exemple
  `IF a THEN 1 ELSE IF b THEN 2 ELSE 3`, mais des parenthèses améliorent la
  lisibilité.

---

## 7. Boucles

### 7.1 Instruction `WHILE`

Syntaxe :

```text
WHILE condition DO
    instructions
DONE;
```

La condition est évaluée avant chaque tour. Si elle est vraie (au sens de la
section 3.6), le corps est exécuté ; sinon la boucle s'arrête. `DONE` est
obligatoire et doit être suivi d'un point-virgule.

```mispl
INTEGER n;
INTEGER total;

n := 5;
total := 0;

WHILE n > 0 DO
    total := total + n;
    n := n - 1;
DONE;

Message("Somme de 1 à 5 = " + total);
RETURN total;
```

Sortie :

```text
Somme de 1 à 5 = 15
15
```

### 7.2 Utiliser une boucle

Pour parcourir des éléments, faites évoluer un compteur :

```mispl
INTEGER i;
i := 1;

WHILE i <= 3 DO
    Message("Tour n°" + i);
    i := i + 1;
DONE;
```

Sortie :

```text
Tour n°1
Tour n°2
Tour n°3
```

Points importants :

- il n'existe **ni `FOR`, ni `BREAK`, ni `CONTINUE`** ;
- `RETURN` à l'intérieur d'une boucle termine tout le script, pas seulement la
  boucle ;
- pour sortir d'une boucle sans terminer le script, ajoutez une condition au
  `WHILE` ou un `IF` autour des instructions à ignorer ;
- il n'y a pas d'opérateur modulo `%` ; pour un compteur cyclique, initialisez
  et réinitialisez le compteur manuellement ;
- vérifiez que la condition finit par devenir fausse pour éviter une boucle
  infinie.

Exemple de compteur cyclique `1, 2, 0, 1, 2, 0, ...` sans modulo :

```mispl
INTEGER i;
INTEGER cycle;

i := 1;
cycle := 0;

WHILE i <= 6 DO
    cycle := cycle + 1;
    IF cycle = 3 THEN
        cycle := 0;
    ENDIF;
    Message("i=" + i + " cycle=" + cycle);
    i := i + 1;
DONE;
```

---

## 8. Fonctions et bibliothèque intégrée

### 8.1 Appeler une fonction

Une fonction s'appelle avec son nom suivi d'arguments entre parenthèses,
séparés par des virgules :

```mispl
Message("Bonjour");
Len("Bonjour");
SubStr("Bonjour", 2, 4);
```

Les noms de fonctions sont insensibles à la casse : `Message`, `MESSAGE` et
`message` désignent la même fonction. Les arguments sont des expressions
(littéraux, variables, calculs, appels, conditionnelles en ligne).

**MISPL ne permet pas de définir ses propres fonctions dans un script.** Les
appels possibles sont :

1. les **fonctions intégrées** du runtime, décrites ci-dessous ;
2. les **fonctions externes** fournies par le moteur hôte ou le contexte
   (voir section 8.5) ;
3. les **méthodes d'objets de contexte** appelées avec la syntaxe `.Methode(...)`
   (voir section 9).

### 8.2 `Message` et `RETURN`

Deux mécanismes produisent une sortie dans le runtime MISPLLang :

- `Message(expression);` affiche immédiatement une ligne sur la sortie standard
  et renvoie `TRUE` ;
- `RETURN expression;` termine le script et renvoie la valeur. Le runtime
  natif imprime cette valeur à la fin du programme, sauf si elle vaut `?`.

```mispl
Message("Calcul terminé");
RETURN 40 + 2;
```

Sortie :

```text
Calcul terminé
42
```

Cas particuliers de `RETURN` :

| Forme | Effet |
|---|---|
| `RETURN 42;` | Renvoie l'entier `42` ; le runtime affiche `42`. |
| `RETURN "ok";` | Renvoie la chaîne ; le runtime affiche `ok`. |
| `RETURN YES;` | Renvoie vrai ; le runtime affiche `TRUE`. |
| `RETURN ?;` | Renvoie l'inconnu ; rien n'est affiché. |
| `RETURN;` | Équivaut à renvoyer `?` ; rien n'est affiché. |
| Absence de `RETURN` | Le script se termine avec `?` ; rien n'est affiché. |

`RETURN` termine immédiatement le script : les instructions placées après lui
ne sont pas exécutées.

```mispl
Message("avant");
RETURN "fini";
Message("jamais exécuté");
```

Sortie :

```text
avant
fini
```

### 8.3 Fonctions de texte et de conversion

Toutes les positions manipulées par ces fonctions sont **indexées à partir
de 1** et exprimées en octets (UTF-8) : pour du texte ASCII, cela correspond
aux caractères. Pour des accents ou des caractères multi-octets, `Len`, `Index`
et `SubStr` travaillent sur les octets.

| Fonction | Description | Exemple | Résultat |
|---|---|---|---|
| `Message(x)` | Affiche `x` sur une ligne et renvoie `TRUE`. | `Message("Salut")` | affiche `Salut` |
| `Len(s)` | Nombre d'octets de `s`. | `Len("Bonjour")` | `7` |
| `SubStr(s, debut)` | Sous-chaîne à partir de `debut` (1-based) jusqu'à la fin. | `SubStr("Bonjour", 4)` | `"jour"` |
| `SubStr(s, debut, longueur)` | Sous-chaîne de `longueur` octets à partir de `debut`. | `SubStr("Bonjour", 2, 4)` | `"onjo"` |
| `Index(s, motif)` | Position (1-based) de la première occurrence de `motif`, ou `0` si absent. Sensible à la casse. | `Index("Bonjour", "jour")` | `4` |
| `Replace(s, ancien, nouveau)` | Remplace toutes les occurrences de `ancien` par `nouveau`. | `Replace("2026/01/01", "/", "-")` | `"2026-01-01"` |
| `Trim(s)` | Supprime les espaces au début et à la fin. | `Trim("  texte  ")` | `"texte"` |
| `Upper(s)` | Met en majuscules les lettres ASCII. | `Upper("MiSpL")` | `"MISPL"` |
| `Lower(s)` | Met en minuscules les lettres ASCII. | `Lower("MiSpL")` | `"mispl"` |
| `Chr(n)` | Caractère correspondant au code `n` (octet). `Chr(10)` est un saut de ligne. | `Chr(65)` | `"A"` |
| `IfKnownString(x)` | Convertit `x` en texte si `x` est connu, sinon renvoie `""`. | `IfKnownString(?)` | `""` |
| `StringToInteger(s)` | Convertit un texte numérique entier en entier, sinon `?`. | `StringToInteger("42")` | `42` |
| `StringToFractional(s)` | Convertit un texte numérique décimal en fractionnel, sinon `?`. | `StringToFractional("3.5")` | `3.5` |
| `IntegerToString(x)` | Convertit `x` en texte. | `IntegerToString(7)` | `"7"` |
| `ToString(x)` | Convertit `x` en texte (mêmes règles que la conversion en texte). | `ToString(YES)` | `"TRUE"` |
| `FractionalToString(x)` | Convertit `x` en texte avec exactement 2 décimales. | `FractionalToString(3.14159)` | `"3.14"` |
| `EnumeratedToString(type, valeur)` | Renvoie le texte de `valeur` (le premier argument sert de repère de type). | `EnumeratedToString(MailPriority, "High")` | `"High"` |

Comportements particuliers utiles à connaître :

- `SubStr` avec une position hors limites renvoie `""` ; une longueur nulle ou
  négative renvoie `""` ;
- `Index` renvoie `0` si le motif est absent ou vide ;
- `Replace` avec un motif vide renvoie la chaîne inchangée ;
- `StringToInteger` refuse les textes non entiers (`"12.5"` donne `?`) ;
- `FractionalToString` arrondit à 2 décimales, ce qui est pratique pour un
  montant ou un résultat biologique.

Exemple :

```mispl
STRING phrase;
phrase := "  Laboratoire MISPL  ";

Message("Longueur brute = " + Len(phrase));
Message("Trim = [" + Trim(phrase) + "]");
Message("Majuscules = " + Upper("mispl"));
Message("SubStr = " + SubStr("Bonjour", 2, 4));
Message("Index = " + Index("Bonjour", "jour"));
Message("Remplacement = " + Replace("2026/01/01", "/", "-"));
Message("Caractère = " + Chr(65));
Message("Inconnu = [" + IfKnownString(?) + "]");
```

Sortie :

```text
Longueur brute = 21
Trim = [Laboratoire MISPL]
Majuscules = MISPL
SubStr = onjo
Index = 4
Remplacement = 2026-01-01
Caractère = A
Inconnu = []
```

### 8.4 Listes stockées dans une chaîne

MISPL n'a pas de type tableau ou liste. Une « liste » est une **chaîne unique**
dont les éléments sont séparés par un séparateur, par défaut la virgule `,`.
Quatre fonctions permettent de la manipuler. Les positions commencent à **1**.

| Fonction | Description | Exemple | Résultat |
|---|---|---|---|
| `Lookup(aiguille, liste [, separateur])` | Renvoie la position (1-based) de l'élément égal à `aiguille`, ou `0`. La comparaison est **insensible à la casse**. | `Lookup("beta", "Alpha,Beta,Gamma")` | `2` |
| `Entry(position, liste [, separateur])` | Renvoie l'élément à la position donnée, ou `?` si hors limites. | `Entry(2, "Alpha,Beta,Gamma")` | `"Beta"` |
| `NumEntries(liste [, separateur])` | Renvoie le nombre d'éléments. Une chaîne vide contient `0` élément. | `NumEntries("Alpha,Beta,Gamma")` | `3` |
| `RemoveEntry(liste, separateur, debut [, nombre])` | Renvoie une nouvelle liste sans les `nombre` éléments à partir de `debut` (`nombre` vaut `1` par défaut). | `RemoveEntry("a,b,c,d", ",", 2, 2)` | `"a,d"` |

Précisions :

- l'ordre des arguments diffère selon les fonctions : `Lookup` et `Entry`
  prennent d'abord l'élément ou sa position, puis la liste ; `NumEntries` et
  `RemoveEntry` prennent d'abord la liste ;
- pour `Lookup` et `Entry`, le séparateur est le **troisième** argument
  optionnel ; pour `NumEntries` et `RemoveEntry`, c'est le **deuxième**
  (obligatoire pour `RemoveEntry`) ;
- un séparateur omis, vide ou inconnu vaut `,` ;
- le séparateur peut être une chaîne de plusieurs caractères (par exemple `";"`,
  `"|"`, `"_"`) ;
- `NumEntries("")` vaut `0`, mais `NumEntries(",")` vaut `2` (deux éléments
  vides).

Exemple complet :

```mispl
STRING liste;

liste := "Resultat,Ordre,Prelevement,Dossier";

Message("Nombre d'entrées = " + NumEntries(liste));
Message("Entrée n°2 = " + Entry(2, liste));
Message("Position de 'Ordre' = " + Lookup("ordre", liste));
Message("Entrée n°2 avec | = " + Entry(2, "A|B|C", "|"));
Message("Suppression = " + RemoveEntry("a,b,c,d", ",", 2, 1));
Message("Suppression par défaut = " + RemoveEntry("a,b,c,d", ",", 2));
Message("Entrée inexistante = [" + IfKnownString(Entry(9, liste)) + "]");
```

Sortie :

```text
Nombre d'entrées = 4
Entrée n°2 = Ordre
Position de 'Ordre' = 2
Entrée n°2 avec | = B
Suppression = a,c,d
Suppression par défaut = a,c,d
Entrée inexistante = []
```

### 8.5 Dates, heure et contexte

| Fonction | Description |
|---|---|
| `Today()` | Renvoie l'horodatage Unix courant (secondes depuis le 1er janvier 1970) sous forme d'entier. |
| `Now()` | Identique à `Today()` dans le runtime MISPLLang. |
| `DateToString()` | Formate la date courante au format `AAAA-MM-JJ`. |
| `DateToString(timestamp)` | Formate la date correspondant à l'horodatage positif (heure locale). |
| `DateToString(timestamp, format)` | Formate avec un format `strftime` (par exemple `"%d/%m/%Y"`). |
| `DateTimeToString(...)` | Même comportement que `DateToString(...)`. |
| `DateTimeToDate(x)` | Dans le runtime MISPLLang, renvoie `x` inchangé (conversion de compatibilité). |
| `StringToDate(x)` | Dans le runtime MISPLLang, renvoie `x` inchangé (conversion de compatibilité). |
| `CurrentUser()` | Renvoie la valeur de contexte `CurrentUser` si elle existe, sinon la chaîne `"mispl-user"`. |
| `GetSiteAttribute(type, objet, nom)` | Cherche dans le contexte une entrée dont la clé est le texte de `nom` et renvoie sa valeur, sinon `?`. Dans le runtime autonome, `type` et `objet` ne sont pas utilisés. |

Exemples :

```mispl
Message(DateToString());                      /* date du jour, AAAA-MM-JJ */
Message(DateToString(Today(), "%d/%m/%Y"));   /* date du jour, JJ/MM/AAAA */
Message("Utilisateur : " + CurrentUser());
```

`DateToString()` et `DateToString(Today(), ...)` dépendent de la date et du
fuseau horaire de la machine : leur résultat n'est pas fixe.

### 8.6 Fonctions externes et contexte

Toute fonction inconnue du runtime peut être rapprochée d'une valeur de
contexte portant son nom :

```mispl
RETURN CurrentDepartment();
```

Avec le runtime seul et sans contexte, `CurrentDepartment()` renvoie `?`.
Si le contexte contient `CurrentDepartment=LABO`, l'appel renvoie `"LABO"` :

```bash
./misplc -r script.mispl --ctx CurrentDepartment=LABO
```

Un appel de fonction global inconnu cherche une entrée de contexte portant le
nom de la fonction, **sans tenir compte des arguments**.

Les méthodes précédées d'un point (`.Action.Order()`, `.CascadeRequest("...")`,
`.Result.Attribute("Value")`) suivent les règles de résolution du contexte
décrites à la section 9. Elles sont normalement fournies par le moteur MISPL
métier ; le runtime autonome les renvoie sous forme de `?` si elles ne sont pas
injectées.

---

## 9. Objets, contexte et indexation

### 9.1 Accéder à un membre avec `.`

Un identifiant précédé d'un point désigne un membre du **contexte courant** :

```mispl
Message("Id = " + .Id);
Message("Emetteur = " + .Order.Issuer);
Message("Service = " + .Issuer.Ward());
```

- `.Id` lit le membre `Id` à la racine du contexte ;
- `.Order.Issuer` lit le membre `Issuer` de l'objet `Order` ;
- `.Issuer.Ward()` appelle la méthode `Ward` sans argument sur `Issuer` ;
- les membres se chaînent librement, avec ou sans parenthèses selon qu'il
  s'agit d'un membre ou d'une méthode.

Un membre de contexte peut être stocké dans une variable locale, puis utilisé
comme base :

```mispl
RESULT cRes;
STRING valeur;

cRes := .Result;
valeur := cRes.Attribute("Value");
```

### 9.2 Alimenter le contexte avec `--ctx`

Le runtime autonome reçoit les valeurs de contexte par l'option `--ctx`, sous
la forme `cle=valeur`. Avec `./misplc -r`, les options `--ctx` sont transmises
au programme exécuté :

```bash
./misplc -r script.mispl \
  --ctx Id=42 \
  --ctx Order.Issuer=LABO_X \
  --ctx Issuer.Ward=CARDIO \
  --ctx 'Issuer.IsGroupMember(P1)=Membre'
```

Les guillemets autour de `Issuer.IsGroupMember(P1)=Membre` sont nécessaires
pour que le shell ne traite pas les parenthèses.

Si le binaire a déjà été compilé, il accepte aussi `--ctx` directement :

```bash
./script --ctx Id=42 --ctx Order.Issuer=LABO_X
```

Valeurs reconnues au moment de l'injection :

| Texte fourni après `=` | Valeur créée |
|---|---|
| `YES`, `TRUE`, `NO`, `FALSE` (insensible à la casse) | Booléen |
| Nombre entier | Entier |
| Nombre décimal | Fractionnel |
| `?` | Inconnu |
| Tout le reste | Chaîne |

Les clés de contexte sont comparées sans tenir compte de la casse. Un membre
absent vaut `?`. Si aucune clé exacte n'existe mais que des clés plus profondes
commencent par le chemin demandé (par exemple `Order.Issuer` alors que
`Order.Issuer.Name` existe), le runtime renvoie un objet de contexte
intermédiaire, ce qui permet de chaîner les accès.

### 9.3 Méthodes et arguments

Une méthode est un membre suivi d'une liste d'arguments entre parenthèses :

```mispl
.Action.Order().Result("1_URI_VOLUME_QT", ?, ?).Attribute("Value");
.Action.Order().PropertyList(?, ?, ?, ?, ?);
.Issuer.IsGroupMember("P1");
```

Pour une méthode appelée avec des arguments, le runtime cherche d'abord une
entrée de contexte dont la clé est le chemin suivi des arguments textuels
entre parenthèses, séparés par une virgule sans espace ajouté et sans
guillemets autour des valeurs : `Issuer.IsGroupMember(P1)`,
`Order.Result(1_URI_VOLUME_QT,?,?)`, etc. C'est pourquoi l'injection se fait
sous cette forme dans `--ctx`.

### 9.4 Écrire dans le contexte

Une affectation dont la cible commence par un point, ou contient des points,
met à jour le contexte :

```mispl
.Counter := 10;
.Counter := .Counter + 5;
Message("Counter = " + .Counter);
```

Sortie (sans contexte initial) :

```text
Counter = 15
```

Une telle cible n'est pas une variable locale : elle reste visible dans le
contexte après l'affectation. L'affectation `x := ...` sur un simple
identifiant modifie au contraire une variable locale au script.

### 9.5 Indexation `cible[clé]`

La syntaxe `cible[clé]` s'utilise notamment pour référencer une valeur
énumérée :

```mispl
Message(MailPriority["High"]);    /* affiche High */
```

Dans le runtime MISPLLang actuel, l'indexation renvoie le texte de la clé
(une clé chaîne est renvoyée telle quelle, une clé numérique est convertie en
texte) ; la cible sert de repère de type ou d'énumération. **Ce n'est pas un
accès à un tableau** : `[]` ne permet pas de stocker une collection indexée.
Pour des listes, utilisez les chaînes délimitées et les fonctions de la
section 8.4.

### 9.6 Exemple de contexte complet

```mispl
/* Lit quelques valeurs du contexte et les affiche */
Message("Id=" + .Id);
Message("Emetteur=" + .Order.Issuer);
Message("Service=" + .Issuer.Ward());
Message("Priorite=" + MailPriority["High"]);

/* Écrit dans le contexte */
.Counter := 10;
.Counter := .Counter + 5;
Message("Counter=" + .Counter);

/* Méthode avec argument fournie par --ctx */
Message("Groupe=" + .Issuer.IsGroupMember("P1"));

RETURN ?;
```

Commande :

```bash
./misplc -r contexte.mispl \
  --ctx Id=42 \
  --ctx Order.Issuer=LABO_X \
  --ctx Issuer.Ward=CARDIO \
  --ctx 'Issuer.IsGroupMember(P1)=Membre'
```

Sortie :

```text
Id=42
Emetteur=LABO_X
Service=CARDIO
Priorite=High
Counter=15
Groupe=Membre
```

---

## 10. Exemples complets

### 10.1 Calcul de remise avec condition

```mispl
INTEGER quantite;
FRACTIONAL prixUnitaire;
FRACTIONAL total;
STRING message;

quantite := 7;
prixUnitaire := 12.50;

IF quantite >= 10 THEN
    total := quantite * prixUnitaire * 0.90;
ELSE
    total := quantite * prixUnitaire;
ENDIF;

message := IF total >= 100 THEN "Remise applicable" ELSE "Sans remise";

Message("Total = " + FractionalToString(total) + " EUR (" + message + ")");
RETURN total;
```

Sortie :

```text
Total = 87.50 EUR (Sans remise)
87.5
```

### 10.2 Parcours d'une liste d'analyses

```mispl
STRING analyses;
INTEGER i;
INTEGER nb;

analyses := "NFS,CRP,Glycémie";
nb := NumEntries(analyses);
i := 1;

WHILE i <= nb DO
    Message(IntegerToString(i) + ". " + Entry(i, analyses));
    i := i + 1;
DONE;

Message("Recherche de CRP : position " + Lookup("crp", analyses));
RETURN nb;
```

Sortie :

```text
1. NFS
2. CRP
3. Glycémie
Recherche de CRP : position 2
3
```

### 10.3 Règle d'éligibilité avec contexte

```mispl
LOGICAL eligible;

eligible := (.Order.Department.Mnemonic = "D_VALENCIENNES")
            AND (.Order.Status = 5);

IF eligible THEN
    .Action.CascadeRequest("BG_CRP");
ENDIF;

Message("Eligible=" + eligible);
RETURN eligible;
```

Commande :

```bash
./misplc -r eligibilite.mispl \
  --ctx Order.Department.Mnemonic=D_VALENCIENNES \
  --ctx Order.Status=5 \
  --ctx 'Action.CascadeRequest(BG_CRP)=OK'
```

Sortie :

```text
Eligible=TRUE
TRUE
```

Si `Order.Status` vaut `3` dans le contexte, `eligible` vaut `FALSE`, la
méthode n'est pas appelée et la sortie devient :

```text
Eligible=FALSE
FALSE
```

### 10.4 Script autonome avec boucle et sans division entière

Le script suivant convertit une durée en minutes vers un texte heures/minutes.
Comme `/` n'est pas une division entière (avec `135`, `135 / 60` vaudrait
`2.25`), on compte les heures par soustractions successives :

```mispl
/* Conversion d'une durée en minutes vers un texte heures/minutes */
INTEGER reste;
INTEGER heures;
INTEGER minutes;

reste := 135;
heures := 0;

WHILE reste >= 60 DO
    heures := heures + 1;
    reste := reste - 60;
DONE;

minutes := reste;

Message(heures + " h " + minutes + " min");
RETURN reste;
```

Sortie :

```text
2 h 15 min
15
```

> Remarque : ce script illustre aussi l'absence d'opérateur modulo `%`. La
> boucle `WHILE` remplace ici le calcul du quotient et du reste.

### 10.5 Exemple complet et complexe : contrôle qualité d'une demande d'analyses

Ce dernier exemple rassemble dans un seul script cohérent la plupart des
constructions du langage : déclarations de types variés, littéraux, chaînes et
échappements, arithmétique et priorité, logique et court-circuit, `IF`
imbriqués, `IF` en expression, boucle `WHILE` avec compteur cyclique, fonctions
de texte, conversions, listes, dates, énumérations, contexte objet, méthodes et
écriture dans le contexte.

Le scénario est celui d'un contrôle qualité métier : on vérifie le contenu
d'une demande d'analyses, on détecte les examens prioritaires, on calcule un
montant, on lit les informations du dossier dans le contexte, puis on déclenche
une action et on produit un compte rendu final.

#### Le script `exemple_complet.mispl`

Ce script est également fourni dans le dépôt sous
[`samples/07_exemple_complet.mispl`](samples/07_exemple_complet.mispl).

```mispl
/* ============================================================================
 * exemple_complet.mispl — Contrôle qualité d'une demande d'analyses.
 *
 * Ce script illustre l'essentiel du langage MISPL : déclarations, types
 * indicatifs, littéraux, chaînes, opérateurs, conditions, boucle WHILE,
 * fonctions intégrées, listes, conversions, dates, contexte objet (.Membre),
 * méthodes, indexation d'énumération et affectation dans le contexte.
 *
 * Compilation et exécution depuis la racine du dépôt :
 *   ./misplc -r exemple_complet.mispl \
 *     --ctx Id=42 \
 *     --ctx Order.Issuer=LABO_X \
 *     --ctx Order.Department.Mnemonic=D_VALENCIENNES \
 *     --ctx Order.Status=5 \
 *     --ctx Order.Patient.Name=Lefevre \
 *     --ctx Issuer.Ward=CARDIO \
 *     --ctx 'Issuer.IsGroupMember(P1)=Membre' \
 *     --ctx CurrentDepartment=BIOCHIMIE \
 *     --ctx CurrentUser=tech01 \
 *     --ctx DosageUnite=mg/L \
 *     --ctx 'Result.Attribute(Value)=5.2' \
 *     --ctx 'Action.CascadeRequest(BG_CRP)=OK'
 * ==========================================================================*/

/* Commentaire imbriqué : /* cette partie est ignorée */ fin du commentaire. */

/* --- 1. Déclarations (les types sont indicatifs, le typage est dynamique) --- */

INTEGER i, nbAnalyses;
INTEGER codeRetour, cycle;
FRACTIONAL montantHT, remise, montantTTC;
STRING analyses, analyse, rapport, nomPatient, chemin, statut;
STRING motif, messageFinal;
LOGICAL valide, prioritaire, urgence;
DATE dateControle;
ENUMERATED priorite;
ORDER cOrder;
RESULT cResult;
DOSAGE dosage;                 /* nom de type métier libre, accepté par la grammaire */

/* --- 2. Littéraux, chaînes, concaténation et caractères spéciaux --- */

nomPatient := "Lefevre";
chemin := "C:\labo\dossiers\" + nomPatient + ".txt";
Message("Patient : " + nomPatient + " | Chemin : " + chemin);
Message("Citation : " + "Le technicien a dit ""Urgent"".");
Message("Ligne 1" + Chr(10) + "Ligne 2");

/* Booléens et valeur inconnue ? */
Message("Booleens : " + YES + " / " + NO + " / " + TRUE + " / " + FALSE);
codeRetour := ?;
Message("Code inconnu ? " + (codeRetour = ?) + " / different de 0 ? " + (codeRetour <> 0));

/* --- 3. Arithmétique, priorité et conditionnelle en ligne --- */

/* Priorité : (120 + 80) * 2 - 50 / 2 = 400 - 25 = 375 */
montantHT := (120 + 80) * 2 - 50 / 2;
remise := IF montantHT >= 300 THEN montantHT * 0.10 ELSE 0;
montantTTC := (montantHT - remise) * 1.2;
Message("Montant HT=" + FractionalToString(montantHT)
        + " remise=" + FractionalToString(remise)
        + " TTC=" + FractionalToString(montantTTC));

/* Opérateurs unaires, comparaisons et logique combinée */
Message("Calculs : " + (-5 + +2) + " | " + (7 / 2) + " | "
        + ("A" <> "a") + " | " + (5 = "5"));
Message("Logique : " + (1 < 2 AND NOT (3 > 4)) + " | " + (! (1 = 2)));

/* Test sûr grâce à l'évaluation court-circuitée de AND */
statut := ?;
IF statut <> ? AND Len(statut) > 0 THEN
    Message("Statut renseigne : " + statut);
ELSE
    Message("Statut absent ou vide");
ENDIF;

/* --- 4. Boucle WHILE, IF imbriqués et IF en ligne --- */

analyses := "NFS|CRP|Ionogramme|Glycemie";
nbAnalyses := NumEntries(analyses, "|");
rapport := "";
prioritaire := NO;
urgence := NO;
cycle := 0;
i := 1;

WHILE i <= nbAnalyses DO
    analyse := Entry(i, analyses, "|");

    /* Compteur cyclique 1, 2, 0, 1, 2, 0... sans opérateur modulo */
    cycle := cycle + 1;
    IF cycle = 3 THEN
        cycle := 0;
    ENDIF;

    /* IF imbriqués (il n'existe pas de ELSIF) */
    IF Upper(analyse) = "CRP" THEN
        prioritaire := YES;
        Message("  " + i + ". " + analyse + " -> prioritaire");
    ELSE
        IF Len(analyse) > 10 THEN
            Message("  " + i + ". " + analyse + " -> libelle long");
        ELSE
            Message("  " + i + ". " + analyse + " -> standard");
        ENDIF;
    ENDIF;

    /* IF en expression utilisé comme opérande */
    rapport := rapport + (IF i = 1 THEN "" ELSE ", ") + analyse;
    i := i + 1;
DONE;

urgence := prioritaire AND (Lower(statut) <> "annule");
Message("Rapport : " + rapport + " (nb=" + nbAnalyses + ", cycle=" + cycle + ")");
Message("Prioritaire=" + prioritaire + " urgence=" + urgence);

/* --- 5. Fonctions de texte, conversions et listes --- */

motif := "  NFS  ";
Message("Len=" + Len(motif) + " Trim=[" + Trim(motif) + "]");
Message("SubStr=" + SubStr("Bonjour", 2, 4) + " Index=" + Index("Bonjour", "jour"));
Message("Replace=" + Replace("2027/01/01", "/", "-"));
Message("Lower/Upper=" + Lower("MISPL") + "/" + Upper("mispl"));
Message("IfKnownString=[" + IfKnownString(?) + "]");
Message("Conversions=" + StringToInteger("42") + "/" + StringToFractional("3.5")
        + "/" + IntegerToString(7) + "/" + ToString(YES)
        + "/" + FractionalToString(3.14159));
Message("Conversion invalide -> ? : " + (StringToInteger("12.5") = ?));

Message("Liste : nb=" + NumEntries("Alpha,Beta,Gamma")
        + " entry(2)=" + Entry(2, "Alpha,Beta,Gamma")
        + " lookup(beta)=" + Lookup("beta", "Alpha,Beta,Gamma"));
Message("RemoveEntry=" + RemoveEntry("a,b,c,d", ",", 2, 2));

/* Énumérations et indexation (pas des tableaux) */
priorite := MailPriority["High"];
Message("Priorite=" + priorite + " texte=" + EnumeratedToString(MailPriority, priorite)
        + " index=" + TransactionType["Invoice summary"]);

/* --- 6. Contexte objet, méthodes et écriture dans le contexte --- */

cOrder := .Order;
Message("Dossier #" + .Id + " emetteur=" + cOrder.Issuer);
Message("Departement=" + cOrder.Department.Mnemonic + " statut=" + cOrder.Status);
Message("Patient=" + cOrder.Patient.Name);
Message("Service=" + .Issuer.Ward() + " groupe=" + .Issuer.IsGroupMember("P1"));
Message("Fonction externe=" + CurrentDepartment());
Message("Unite=" + GetSiteAttribute("Dosage", "Result", "DosageUnite"));

/* Écriture d'un membre du contexte */
.Counter := 10;
.Counter := .Counter + 5;
Message("Counter=" + .Counter);

/* Appels de méthodes sur le contexte (résolues par --ctx) */
cResult := .Result;
Message("Valeur resultat=[" + IfKnownString(cResult.Attribute("Value")) + "]");
Message("Cascade=" + .Action.CascadeRequest("BG_CRP"));

IF .Order.Status = 5 AND .Order.Department.Mnemonic = "D_VALENCIENNES" THEN
    Message("Regle d'eligibilite : demande validee");
    .Action.Order().Result("1_URI_VOLUME_QT", ?, ?).Attribute("Value");
ELSE
    Message("Regle d'eligibilite : demande ignoree");
ENDIF;

/* --- 7. Dates (déterminisme : on évite d'afficher l'horodatage courant) --- */

dateControle := DateToString();
Message("Date=" + StringToDate("2027-01-01") + " / " + DateTimeToDate("2027-01-01"));
Message("Horodatage disponible=" + (Today() > 0) + " Now=" + (Now() > 0));
Message("Formats de date valides=" + (Len(dateControle) = 10)
        + "/" + (Len(DateToString(Today(), "%d/%m/%Y")) = 10));
Message("Utilisateur=" + CurrentUser());

/* Instruction vide acceptée par la grammaire */
;

/* --- 8. Synthèse et valeur de retour --- */

valide := urgence AND (montantHT > 0) AND (.Order.Status = 5);
IF valide THEN
    codeRetour := 0;
    messageFinal := "Dossier conforme";
ELSE
    codeRetour := 1;
    messageFinal := "Dossier a controler";
ENDIF;

Message(messageFinal + " (code=" + codeRetour + ")");
RETURN messageFinal + " : " + nbAnalyses + " analyses, TTC=" + FractionalToString(montantTTC);
```

#### Compilation et exécution sur la ligne de commande

Depuis la racine du dépôt, compilez le script fourni dans `samples/` et
exécutez-le en une seule commande avec `-r`. Les valeurs de contexte sont
fournies par des options `--ctx cle=valeur` répétées ; les clés contenant des
parenthèses sont protégées par des guillemets simples :

```bash
./misplc -r samples/07_exemple_complet.mispl \
  --ctx Id=42 \
  --ctx Order.Issuer=LABO_X \
  --ctx Order.Department.Mnemonic=D_VALENCIENNES \
  --ctx Order.Status=5 \
  --ctx Order.Patient.Name=Lefevre \
  --ctx Issuer.Ward=CARDIO \
  --ctx 'Issuer.IsGroupMember(P1)=Membre' \
  --ctx CurrentDepartment=BIOCHIMIE \
  --ctx CurrentUser=tech01 \
  --ctx DosageUnite=mg/L \
  --ctx 'Result.Attribute(Value)=5.2' \
  --ctx 'Action.CascadeRequest(BG_CRP)=OK'
```

Sans `-r`, la commande compile seulement le script et produit l'exécutable
`./exemple_complet` accompagné de son IR `./exemple_complet.ll`. Pour choisir un
dossier de sortie et conserver les étapes, par exemple :

```bash
mkdir -p build
./misplc -d build -r samples/07_exemple_complet.mispl \
  --ctx Id=42 \
  --ctx Order.Issuer=LABO_X \
  --ctx Order.Department.Mnemonic=D_VALENCIENNES \
  --ctx Order.Status=5 \
  --ctx Order.Patient.Name=Lefevre \
  --ctx Issuer.Ward=CARDIO \
  --ctx 'Issuer.IsGroupMember(P1)=Membre' \
  --ctx CurrentDepartment=BIOCHIMIE \
  --ctx CurrentUser=tech01 \
  --ctx DosageUnite=mg/L \
  --ctx 'Result.Attribute(Value)=5.2' \
  --ctx 'Action.CascadeRequest(BG_CRP)=OK'
```

#### Sortie attendue

```text
Patient : Lefevre | Chemin : C:\labo\dossiers\Lefevre.txt
Citation : Le technicien a dit "Urgent".
Ligne 1
Ligne 2
Booleens : TRUE / FALSE / TRUE / FALSE
Code inconnu ? TRUE / different de 0 ? TRUE
Montant HT=375.00 remise=37.50 TTC=405.00
Calculs : -3 | 3.5 | TRUE | TRUE
Logique : TRUE | TRUE
Statut absent ou vide
  1. NFS -> standard
  2. CRP -> prioritaire
  3. Ionogramme -> standard
  4. Glycemie -> standard
Rapport : NFS, CRP, Ionogramme, Glycemie (nb=4, cycle=1)
Prioritaire=TRUE urgence=TRUE
Len=7 Trim=[NFS]
SubStr=onjo Index=4
Replace=2027-01-01
Lower/Upper=mispl/MISPL
IfKnownString=[]
Conversions=42/3.5/7/TRUE/3.14
Conversion invalide -> ? : TRUE
Liste : nb=3 entry(2)=Beta lookup(beta)=2
RemoveEntry=a,d
Priorite=High texte=High index=Invoice summary
Dossier #42 emetteur=LABO_X
Departement=D_VALENCIENNES statut=5
Patient=Lefevre
Service=CARDIO groupe=Membre
Fonction externe=BIOCHIMIE
Unite=mg/L
Counter=15
Valeur resultat=[5.2]
Cascade=OK
Regle d'eligibilite : demande validee
Date=2027-01-01 / 2027-01-01
Horodatage disponible=TRUE Now=TRUE
Formats de date valides=TRUE/TRUE
Utilisateur=tech01
Dossier conforme (code=0)
Dossier conforme : 4 analyses, TTC=405.00
```

#### Ce que chaque partie de l'exemple illustre

| Partie du script | Constructions MISPL démontrées |
|---|---|
| En-tête | Commentaire de bloc `/* ... */` et commentaire imbriqué. |
| 1. Déclarations | Déclaration multiple `INTEGER i, nbAnalyses;`, types conventionnels (`FRACTIONAL`, `STRING`, `LOGICAL`, `DATE`, `ENUMERATED`, `ORDER`, `RESULT`) et type métier libre `DOSAGE` ; les types restent indicatifs. |
| 2. Littéraux et chaînes | Chaîne avec antislash littéral (`C:\labo\...`), guillemets doublés (`""`), concaténation `+`, `Chr(10)`, booléens `YES`/`NO`/`TRUE`/`FALSE`, valeur inconnue `?` et comparaisons avec `?`. |
| 3. Opérateurs | Priorité de `*`, `/`, `+`, `-`, parenthèses, opérateurs unaires `-5` et `+2`, comparaisons `=`, `<>`, `<`, `>`, `>=`, logique `AND`, `NOT`, `!`, `IF ... THEN ... ELSE ...` en expression, et court-circuit de `AND`. |
| 4. Boucle et conditions | `WHILE ... DO ... DONE;`, `IF ... THEN ... ELSE ... ENDIF;` imbriqué, absence de `ELSIF` et de `%` (compteur cyclique manuel), compteur et concaténation dans une boucle. |
| 5. Bibliothèque | `Len`, `Trim`, `SubStr`, `Index`, `Replace`, `Lower`, `Upper`, `IfKnownString`, conversions (`StringToInteger`, `StringToFractional`, `IntegerToString`, `ToString`, `FractionalToString`), listes (`NumEntries`, `Entry`, `Lookup`, `RemoveEntry`), énumération et indexation `MailPriority["High"]`, `EnumeratedToString`. |
| 6. Contexte | Accès `.Id`, `.Order...`, membre stocké dans une variable (`cOrder := .Order`), méthodes `.Issuer.Ward()`, `.Issuer.IsGroupMember("P1")`, fonction externe `CurrentDepartment()`, `GetSiteAttribute`, écriture `.Counter := ...`, méthodes chaînées `.Action...`, `IF` d'éligibilité. |
| 7. Dates | `DateToString`, `DateToString(Today(), "%d/%m/%Y")`, `StringToDate`, `DateTimeToDate`, `Today`, `Now`, `CurrentUser`. Les longueurs affichées restent stables quelle que soit la date d'exécution. |
| 8. Fin de script | Instruction vide `;`, synthèse avec `IF`, `Message` et `RETURN` d'une expression construite par concaténation. |

> **À retenir de cet exemple.** Même dans un script complexe, les règles
> restent les mêmes : chaque instruction et chaque bloc se termine par `;`,
> l'affectation s'écrit `:=`, l'égalité `=`, la conditionnelle en ligne exige
> toujours un `ELSE`, et toute valeur de contexte non fournie par `--ctx`
> devient `?` (affichée comme chaîne vide dans une concaténation).

---

## 11. Limites, pièges et bonnes pratiques

### 11.1 Syntaxe

- Ne pas oublier le point-virgule après `ENDIF` et `DONE`, ainsi qu'après
  chaque déclaration, affectation, `RETURN` et appel de fonction :
  `IF ... ENDIF;` et `WHILE ... DONE;`.
- L'affectation est `:=`, pas `=` ; l'égalité est `=`, l'inégalité `<>`.
- Il n'y a pas de `ELSIF`, `ELSEIF`, `FOR`, `SWITCH`, `BREAK` ou `CONTINUE`.
- Il n'y a pas de commentaire de ligne `//` ou `--`, seulement `/* ... */`.
- Une déclaration n'accepte pas d'initialisation : `INTEGER x := 1;` est
  invalide ; écrivez `INTEGER x; x := 1;`.
- `IF` en début d'instruction ouvre un bloc terminé par `ENDIF;`. La
  conditionnelle en ligne `IF ... THEN ... ELSE ...` s'utilise dans une
  expression et doit être parenthésée lorsqu'elle est combinée à d'autres
  opérateurs.
- Une conditionnelle en ligne a toujours besoin d'un `ELSE`.
- Les nombres décimaux exigent des chiffres après le point : `.5` est valide,
  `1.` ne l'est pas. La notation scientifique n'existe pas.

### 11.2 Chaînes

- Utilisez des guillemets doubles, jamais des guillemets simples.
- Pour un guillemet double dans une chaîne, doublez-le : `""`.
- L'antislash est littéral : `"\n"` contient deux caractères (`\` et `n`) et
  non un saut de ligne. Utilisez `Chr(10)` pour un saut de ligne.
- Une chaîne ne peut pas être écrite sur plusieurs lignes littérales.
- `=` et `<>` comparent les chaînes en tenant compte de la casse ; `Lookup`
  est insensible à la casse.
- `Len`, `SubStr`, `Index` et `Chr` travaillent au niveau des octets : évitez
  de découper une chaîne UTF-8 au milieu d'un caractère accentué.

### 11.3 Typage et valeur inconnue

- Les types déclarés ne sont pas contrôlés : `STRING x; x := 42;` est accepté.
- Une variable non affectée, un membre absent, une fonction externe non fournie
  ou une opération impossible valent `?`.
- `?` est faux dans une condition et devient `""` lors d'une concaténation.
- Testez les valeurs potentiellement inconnues avec `<> ?`, `IfKnownString`
  ou une vérification de longueur avant d'appeler `Len`, `SubStr`, etc.
- `? = ?` est vrai, et `? <> valeur_connue` est vrai : c'est utile pour
  tester la présence d'une valeur, pas pour tester une égalité.
- Une division par zéro ne provoque pas d'erreur : elle renvoie `?`.

### 11.4 Exécution et fonctions

- Un appel de fonction inconnue n'est pas une erreur de syntaxe : il vaut `?`
  si le contexte ne fournit pas de valeur correspondante. Vérifiez l'orthographe
  et le contexte avant de conclure qu'un script « ne fait rien ».
- Les scripts du dossier `examples/` utilisent massivement des objets et
  méthodes du moteur MISPL métier. Exécutés avec le seul runtime MISPLLang,
  ils se compilent, mais ces accès valent `?` tant qu'ils ne sont pas fournis
  par `--ctx`.
- Il n'y a pas de fonctions utilisateur : un script est une suite d'instructions
  dont le résultat final est la valeur de `RETURN`.
- `RETURN` termine tout le script, y compris depuis l'intérieur d'une boucle.
- Le runtime natif imprime la valeur de `RETURN` à la fin. Si vous ne voulez
  aucune ligne supplémentaire, terminez par `RETURN ?;` ou `RETURN;`.
- `Message` affiche immédiatement ; `RETURN` n'affiche qu'à la fin de
  l'exécution.

### 11.5 Listes et indexation

- Les listes sont des chaînes séparées par un séparateur ; il n'y a pas de
  tableaux.
- Les positions de `Lookup`, `Entry` et `RemoveEntry` commencent à 1.
- `Lookup` renvoie `0` quand l'élément est absent ; `Entry` renvoie `?` quand
  la position est hors limites.
- `[]` sert à référencer une valeur énumérée (`MailPriority["High"]`), pas à
  accéder à un tableau.

### 11.6 Bonnes pratiques

1. Déclarez les variables avec un type conventionnel lisible (`STRING`, `INTEGER`,
   `FRACTIONAL`, `LOGICAL`, `ORDER`, etc.).
2. Initialisez les variables avant de les utiliser et testez `<> ?` lorsqu'une
   valeur provient du contexte.
3. Utilisez `FractionalToString` pour les affichages financiers ou les résultats
   à deux décimales.
4. Préférez `IfKnownString` pour afficher une valeur potentiellement inconnue
   sans obtenir de texte vide inattendu.
5. Parenthésez les conditions composées et les conditionnelles en ligne.
6. Commentez les règles métier avec `/* ... */` et gardez une indentation
   régulière, même si elle est ignorée par le langage.

---

## 12. Résumé syntaxique

Cette grammaire résumée reprend les constructions acceptées par `MISPL.g4`.
Les crochets `[ ... ]` indiquent un élément optionnel, `*` signifie « zéro ou
plusieurs fois », et `type` désigne n'importe quel identifiant utilisé comme
nom de type.

```text
script        : instruction* ;

instruction   : type IDENT ("," IDENT)* ";"
              | cible ":=" expression ";"
              | "IF" expression "THEN" instruction* ["ELSE" instruction*] "ENDIF" ";"
              | "WHILE" expression "DO" instruction* "DONE" ";"
              | "RETURN" [expression] ";"
              | logicExpr ";"
              | ";" ;

cible         : ["."] IDENT ("." IDENT)* ;

expression    : ifExpression | logicExpr ;
ifExpression  : "IF" expression "THEN" expression "ELSE" expression ;

logicExpr     : logicExpr "." IDENT ["(" [arguments] ")"]
              | logicExpr "[" expression "]"
              | ("+" | "-") logicExpr
              | logicExpr ("*" | "/") logicExpr
              | logicExpr ("+" | "-") logicExpr
              | logicExpr ("=" | "<>" | "<" | "<=" | ">" | ">=") logicExpr
              | ("NOT" | "!") logicExpr
              | logicExpr "AND" logicExpr
              | logicExpr "OR" logicExpr
              | primaire ;

primaire      : litteral
              | IDENT "(" [arguments] ")"
              | IDENT
              | "." IDENT ["(" [arguments] ")"]
              | "(" expression ")" ;

arguments     : expression ("," expression)* ;

litteral      : STRING | NOMBRE | "YES" | "NO" | "TRUE" | "FALSE" | "?" ;
```

Rappel des priorités, de la plus forte à la plus faible :

```text
membre / méthode / indexation
+ - unaires
* /
+ -
= <> < <= > >=
NOT !
AND
OR
```

Rappel des éléments lexicaux :

- mots-clés : `IF`, `THEN`, `ELSE`, `ENDIF`, `WHILE`, `DO`, `DONE`, `RETURN`,
  `AND`, `OR`, `NOT`, `YES`, `NO`, `TRUE`, `FALSE` (insensibles à la casse) ;
- opérateurs : `:=`, `<>`, `<=`, `>=`, `=`, `<`, `>`, `+`, `-`, `*`, `/`, `!`,
  `?`, `.`, `,`, `;`, `(`, `)`, `[`, `]` ;
- chaîne : `"..."`, avec `""` pour un guillemet et `\` littéral ;
- nombre : chiffres, éventuellement suivis de `.` et de chiffres, ou `.` suivi
  de chiffres ;
- identifiant : `[A-Za-z_][A-Za-z0-9_]*` (insensible à la casse) ;
- commentaire : `/* ... */`, imbrication autorisée ;
- espaces et retours à la ligne ignorés.

---

## Pour aller plus loin

- [`README.md`](README.md) : compilation, options de ligne de commande,
  architecture du compilateur et dépannage.
- [`samples/README.md`](samples/README.md) : exemples commentés et sorties
  attendues.
- [`MISPL.g4`](MISPL.g4) : grammaire ANTLR 4 de référence.
- [`REFERENCE_GRAMMAIRE_ANTLR4.md`](REFERENCE_GRAMMAIRE_ANTLR4.md) : référence
  technique sur ANTLR 4 et la grammaire.
- `examples/` : corpus de scripts MISPL réels.

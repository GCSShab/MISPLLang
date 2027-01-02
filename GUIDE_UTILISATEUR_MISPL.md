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
suite d'**instructions** exécutées de haut en bas. Le script lui-même est le
programme et sa valeur finale est produite par l'instruction `RETURN`. Il est
également possible de déclarer des fonctions utilisateur avec `FUNCTION ...
ENDFUNCTION` (voir section 8.10).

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

- `samples/` contient seize exemples pédagogiques compilables et exécutables :
  les exemples 01 à 09 illustrent le langage et les extensions, et les exemples
  10 à 16 sont des cas unitaires sur les fonctions utilisateur, les fichiers et
  répertoires, les collections natives, les fonctions natives et les erreurs
  structurées (sorties attendues dans [`samples/README.md`](samples/README.md)) ;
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
| `DATE`, `DATETIME` | Date ou horodatage natif (ISO-8601 en texte) | `Date("2027-01-01")` |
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
| Null | `NULL` (insensible à la casse) | `NULL` |

Points à retenir :

- il n'y a **pas de guillemets simples** pour les chaînes ;
- `1.` n'est pas un nombre valide (il faut un chiffre après le point) ;
- la notation exponentielle (`1e3`) n'existe pas ;
- `YES` et `TRUE` sont équivalents, ainsi que `NO` et `FALSE` ;
- `NULL` est une valeur explicite distincte de l'inconnu `?` ; utilisez
  `IsNull(v)` pour la reconnaître ;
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
| `NULL` | `NULL` |
| `DECIMAL` | Écriture décimale exacte, avec l'échelle conservée (`13.000`) |
| `DATE` / `DATETIME` | ISO-8601 (`2027-01-02`, `2027-01-02T10:20:30Z`) |
| `BINARY` | Texte brut si les octets sont imprimables ; `BytesText` pour un contrôle explicite |
| `FUNCTION` | `<FUNCTION>` |
| Objet de contexte | Chemin ou texte de l'objet |

Pour un affichage contrôlé, utilisez `ToString`, `IntegerToString` ou
`FractionalToString` (section 8).

### 3.6 Valeurs considérées comme vraies ou fausses

Les conditions (`IF`, `WHILE`, `AND`, `OR`, `NOT`) n'exigent pas un booléen
strict : toute valeur est interprétée selon sa « vérité ».

| Valeur | Interprétation |
|---|---|
| `?` | Faux |
| `NULL` | Faux |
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

- `BREAK;` sort de la boucle la plus proche ; `CONTINUE;` passe directement au
  tour suivant ;
- `RETURN` à l'intérieur d'une boucle termine la fonction ou le script, après
  exécution des blocs `FINALLY` actifs ;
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

### 7.3 Boucle `FOREACH`

`FOREACH` parcourt directement les collections et les séquences :

```text
FOREACH variable IN expression DO
    instructions
DONE;

FOREACH cle, valeur IN expression DO
    instructions
DONE;
```

Avec une seule variable, elle reçoit la valeur de chaque élément. Avec deux
variables, elle reçoit la clé (ou l'index) puis la valeur. Les cibles prises en
charge sont les tableaux, les dictionnaires, les chaînes (caractères) et les
binaires (octets). L'ordre des dictionnaires est l'ordre d'insertion.

```mispl
Total := 0;
FOREACH X IN [1, 2, 3, 4] DO
    Total := Total + X;
DONE;
Message("Total = " + Total);          /* 10 */

FOREACH Nom, Note IN {"Ada": 18, "Lin": 15} DO
    Message(Nom + " : " + Note);
DONE;

FOREACH I, Lettre IN "MISPL" DO
    Message(I + " -> " + Lettre);
DONE;
```

`FOREACH` accepte les mêmes `BREAK;` et `CONTINUE;` que `WHILE`. L'index est
toujours un entier à partir de `0` pour les tableaux, chaînes et binaires ;
pour un dictionnaire, la première variable est la clé texte.

### 7.4 `BREAK` et `CONTINUE`

```mispl
I := 0;
WHILE I < 10 DO
    I := I + 1;
    IF I = 2 THEN
        CONTINUE;                    /* ignore le reste du tour */
    ENDIF;
    IF I = 5 THEN
        BREAK;                       /* quitte la boucle */
    ENDIF;
    Message("I=" + I);
DONE;
```

Dans une boucle `FOREACH`, `CONTINUE` passe à l'élément suivant et `BREAK`
termine le parcours. Si un `TRY ... FINALLY` est actif dans le corps, son bloc
`FINALLY` est exécuté avant le saut.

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

Les appels possibles sont :

1. les **fonctions utilisateur** déclarées dans le script avec `FUNCTION`
   (voir section 8.10) ;
2. les **fonctions intégrées** du runtime, décrites ci-dessous ;
3. les **fonctions externes** fournies par le moteur hôte ou le contexte
   (voir section 8.9) ;
4. les **méthodes d'objets de contexte** appelées avec la syntaxe `.Methode(...)`
   (voir section 9).

### 8.2 `Message` et `RETURN`

Deux mécanismes produisent une sortie dans le runtime MISPLLang :

- `Message(expression);` affiche immédiatement une ligne sur la sortie standard
  et renvoie `TRUE`. La forme étendue `Message(texte, largeur, alignement,
  remplissage, style)` permet la mise en page (voir section 8.8) ;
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
fuseau horaire de la machine : leur résultat n'est pas fixe. Les nouvelles
valeurs natives `DATE`/`DATETIME` et les fonctions `Date(...)`, `DateTime(...)`,
`DateAdd(...)`, `DateDiff(...)` et `DatePart(...)` sont décrites en section
8.13.

### 8.6 Fonctions mathématiques

Le runtime fournit une bibliothèque de calculs courante. Les fonctions
retournent un **fractionnel** (`FRACTIONAL`) pour les résultats transcendants
ou irrationnels, et un **entier** (`INTEGER`) lorsque le résultat est
naturellement entier (`Abs` sur un entier, `Floor`, `Ceil`, `Round(x)`,
`Factorial`, `Gcd`, ...). Un domaine invalide, une division par zéro ou un
résultat non fini renvoie `?`.

Les angles des fonctions trigonométriques sont exprimés en **radians** ;
utilisez `Degrees` et `Radians` pour convertir.

| Fonction | Description | Exemple | Résultat |
|---|---|---|---|
| `Abs(x)` | Valeur absolue (conserve le type entier si `x` est entier). | `Abs(-5)` | `5` |
| `Sign(x)` | Signe : `-1`, `0` ou `1`. | `Sign(-3)` | `-1` |
| `Min(a, b, ...)` | Plus petite valeur d'une liste d'arguments numériques. | `Min(3, 1, 7)` | `1` |
| `Max(a, b, ...)` | Plus grande valeur d'une liste d'arguments numériques. | `Max(3, 1, 7)` | `7` |
| `Clamp(x, min, max)` | Borne `x` dans l'intervalle `[min, max]`. | `Clamp(12, 0, 10)` | `10` |
| `Sqrt(x)` | Racine carrée (`x >= 0`). | `Sqrt(9)` | `3` |
| `Cbrt(x)` | Racine cubique. | `Cbrt(27)` | `3` |
| `Pow(x, y)` | Puissance `x` élevée à `y`. | `Pow(2, 10)` | `1024` |
| `Exp(x)` | Exponentielle `e^x`. | `Exp(1)` | `2.7182818...` |
| `Log(x)` | Logarithme népérien (`x > 0`). | `Log(E())` | `1` |
| `Log(x, base)` | Logarithme de `x` en base `base`. | `Log(81, 3)` | `4` |
| `Log10(x)` | Logarithme décimal. | `Log10(1000)` | `3` |
| `Log2(x)` | Logarithme binaire. | `Log2(8)` | `3` |
| `Sin(x)`, `Cos(x)`, `Tan(x)` | Trigonométrie (radians). | `Sin(Radians(30))` | `0.5` |
| `Asin(x)`, `Acos(x)`, `Atan(x)` | Trigonométrie inverse (`[-1, 1]` pour `Asin`/`Acos`). | `Degrees(Asin(0.5))` | `30` |
| `Atan2(y, x)` | Angle du point `(x, y)` dans `]-pi, pi]`. | `Degrees(Atan2(1, 1))` | `45` |
| `Sinh`, `Cosh`, `Tanh` | Fonctions hyperboliques. | `Tanh(0)` | `0` |
| `Asinh`, `Acosh`, `Atanh` | Fonctions hyperboliques inverses (`Acosh(x >= 1)`, `Atanh(|x| < 1)`). | `Asinh(0)` | `0` |
| `Degrees(x)` | Convertit des radians en degrés. | `Degrees(Pi())` | `180` |
| `Radians(x)` | Convertit des degrés en radians. | `Radians(180)` | `3.14159...` |
| `Floor(x)` | Plus grand entier inférieur ou égal à `x`. | `Floor(2.9)` | `2` |
| `Ceil(x)` | Plus petit entier supérieur ou égal à `x`. | `Ceil(2.1)` | `3` |
| `Trunc(x)` | Partie entière (troncature vers zéro). | `Trunc(-2.9)` | `-2` |
| `Round(x)` | Arrondi à l'entier le plus proche (renvoie un entier). | `Round(2.6)` | `3` |
| `Round(x, n)` | Arrondi à `n` décimales (renvoie un fractionnel). | `Round(3.14159, 2)` | `3.14` |
| `Frac(x)` | Partie fractionnaire de `x`. | `Frac(3.25)` | `0.25` |
| `Mod(a, b)` | Modulo (résultat du signe du diviseur ; `?` si `b = 0`). | `Mod(-1, 5)` | `4` |
| `Hypot(x, y)` | Longueur de l'hypoténuse `sqrt(x² + y²)`. | `Hypot(3, 4)` | `5` |
| `Factorial(n)` | Factorielle de l'entier `n` (`0 <= n <= 20`). | `Factorial(6)` | `720` |
| `Gcd(a, b)` | Plus grand commun diviseur (entiers positifs ou négatifs). | `Gcd(12, 18)` | `6` |
| `Lcm(a, b)` | Plus petit commun multiple (entiers positifs ou négatifs). | `Lcm(4, 6)` | `12` |
| `Pi()` | Constante pi. | `Pi()` | `3.14159...` |
| `E()` | Constante `e`. | `E()` | `2.71828...` |
| `IsFinite(x)` | Renvoie `TRUE` si `x` est numérique et fini (ni `?`, ni infini). | `IsFinite(1)` | `TRUE` |

Pour l'affichage avec un nombre fixe de décimales, combinez ces fonctions avec
`FormatNumber(x, decimals)` (voir section 8.8) ou `FractionalToString`.

Exemple :

```mispl
Message("sqrt(2)        = " + FormatNumber(Sqrt(2), 6));
Message("sin(30 deg)    = " + FormatNumber(Sin(Radians(30)), 6));
Message("ln(e)          = " + FormatNumber(Log(E()), 6));
Message("2^10           = " + Pow(2, 10));
Message("17 mod 5       = " + Mod(17, 5));
Message("arrondi        = " + Round(3.14159, 2));
Message("sqrt(-1) = ?   " + (Sqrt(-1) = ?));
```

### 8.7 Fichiers et répertoires

Le runtime fournit une API de fichiers textuels par **descripteur entier** :
`FileOpen` renvoie un entier positif (ou `?` en cas d'erreur), à transmettre
aux fonctions de lecture/écriture puis à `FileClose`. Un descripteur est
toujours valable jusqu'à sa fermeture ; les descripteurs restés ouverts sont
refermés automatiquement à la fin du programme. Les fonctions de haut niveau
(`FileWriteAll`, `FileAppendAll`, `FileReadAll`, `FileList`, ...) ouvrent et
ferment le fichier elles-mêmes.

En cas d'échec, les fonctions renvoient `?` ou `FALSE` et renseignent le
dernier message d'erreur système, lisible avec `FileLastError()` (alias
`LastError()`).

#### Ouverture, lecture, écriture, fermeture

| Fonction | Description |
|---|---|
| `FileOpen(chemin [, mode])` | Ouvre `chemin` et renvoie un descripteur entier, ou `?`. Mode par défaut `"r"`. Modes acceptés : `r`, `w`, `a`, `r+`, `w+`, `a+`, avec suffixe `b` optionnel (`rb`, `wb`, `ab`, ...). Le fichier est créé ou tronqué selon le mode, comme en C. |
| `FileClose(descripteur)` | Ferme le descripteur. Renvoie `TRUE` ou `FALSE`. |
| `FileCloseAll()` | Ferme tous les descripteurs ouverts. Renvoie `TRUE`. |
| `FileRead(descripteur)` | Lit tout le reste du flux à partir de la position courante et renvoie le texte (chaîne vide en fin de fichier), ou `?` si le descripteur est invalide. |
| `FileReadLine(descripteur)` | Lit une ligne et renvoie son texte **sans** le saut de ligne final (`\n` ou `\r\n`), ou `?` en fin de fichier / descripteur invalide. Une ligne vide renvoie `""`. |
| `FileEOF(descripteur)` | Renvoie `TRUE` si la fin du fichier est atteinte, sinon `FALSE`. |
| `FileWrite(descripteur, texte)` | Écrit `texte` sans saut de ligne et vide le tampon. Renvoie `TRUE` ou `FALSE`. |
| `FileWriteLine(descripteur, texte)` | Écrit `texte` suivi d'un saut de ligne. Renvoie `TRUE` ou `FALSE`. |
| `FileReadAll(chemin)` | Lit et renvoie tout le contenu du fichier, ou `?` en cas d'erreur. |
| `FileWriteAll(chemin, texte)` | Crée/écrase le fichier avec `texte`. Renvoie `TRUE` ou `FALSE`. |
| `FileAppendAll(chemin, texte)` | Ajoute `texte` à la fin du fichier (le crée si nécessaire). Renvoie `TRUE` ou `FALSE`. |
| `FileSeek(descripteur, position)` | Positionne le curseur au décalage donné depuis le début (octets). Renvoie `TRUE` ou `FALSE`. |
| `FileTell(descripteur)` | Renvoie la position courante (octets), ou `?`. |
| `FileRewind(descripteur)` | Replace le curseur au début. Renvoie `TRUE`. |
| `FileFlush(descripteur)` | Vide le tampon d'écriture. Renvoie `TRUE` ou `FALSE`. |

#### Gestion des fichiers, répertoires et chemins

| Fonction | Description |
|---|---|
| `FileExists(chemin)` | `TRUE` si le fichier ou répertoire existe. |
| `FileIsFile(chemin)` | `TRUE` s'il s'agit d'un fichier ordinaire. |
| `FileIsDirectory(chemin)` | `TRUE` s'il s'agit d'un répertoire. |
| `FileSize(chemin)` | Taille du fichier en octets (entier), ou `?`. |
| `FileDelete(chemin)` | Supprime un fichier (ou un répertoire vide). Renvoie `TRUE` ou `FALSE`. |
| `FileRename(ancien, nouveau)` | Renomme/déplace dans le même système de fichiers. Renvoie `TRUE` ou `FALSE`. |
| `FileMove(source, destination)` | Déplace un fichier ; en cas de changement de volume, effectue une copie puis supprime la source. Renvoie `TRUE` ou `FALSE`. |
| `FileCopy(source, destination)` | Copie un fichier (octet par octet). Renvoie `TRUE` ou `FALSE`. |
| `FileMkdir(chemin)` | Crée un répertoire (un seul niveau). Échoue si le répertoire existe déjà. |
| `FileMkdirs(chemin)` | Crée un répertoire et tous ses parents manquants. Renvoie `TRUE` si le répertoire final existe. |
| `FileRmdir(chemin)` | Supprime un répertoire **vide**. Renvoie `TRUE` ou `FALSE`. |
| `FileList([chemin [, separateur]])` | Renvoie la liste triée des entrées du répertoire (`.` par défaut), séparées par `,` ou par le séparateur fourni. Exclut `.` et `..`. Renvoie `?` en cas d'erreur. |
| `FileLastError()` / `LastError()` | Renvoie le dernier message d'erreur des opérations de fichiers et de chemins (chaîne vide si aucune erreur). |
| `FilePathJoin(dossier, nom)` | Concatène un dossier et un nom avec le séparateur de la plateforme. |
| `FilePathName(chemin)` | Nom de fichier final (sans le dossier). |
| `FilePathDir(chemin)` | Partie répertoire du chemin (ou `"."`). |
| `FilePathExt(chemin)` | Extension incluant le point (`.txt`), ou `""`. |

Exemple :

```mispl
STRING chemin;
INTEGER h;

chemin := "exemple_io.txt";
Message("ecriture = " + FileWriteAll(chemin, "alpha" + Chr(10) + "beta" + Chr(10)));
Message("ajout    = " + FileAppendAll(chemin, "gamma" + Chr(10)));

h := FileOpen(chemin, "r");
IF h <> ? THEN
    Message("ligne 1 = " + FileReadLine(h));
    Message("ligne 2 = " + FileReadLine(h));
    Message("reste   = " + Replace(Trim(FileRead(h)), Chr(10), " | "));
    Message("ferme   = " + FileClose(h));
ELSE
    Message("erreur  : " + FileLastError());
ENDIF;

Message("copie = " + FileCopy(chemin, "copie.txt"));
Message("move  = " + FileMove("copie.txt", "deplace.txt"));
Message("suppr = " + FileDelete(chemin) + "/" + FileDelete("deplace.txt"));
```

> Les chaînes MISPL sont terminées par un octet nul : les fonctions de fichiers
> sont destinées aux fichiers **texte** (ou aux données sans octet nul). Pour
> les fichiers volumineux, préférez la lecture par `FileReadLine` dans une
> boucle `WHILE` à `FileReadAll`.

### 8.8 Affichage, mise en page et extension de `Message`

`Message` reste compatible avec l'appel historique `Message(valeur)`. Sa forme
étendue accepte des arguments optionnels de mise en page :

```text
Message(valeur)
Message(valeur, largeur)
Message(valeur, largeur, alignement)
Message(valeur, largeur, alignement, remplissage)
Message(valeur, largeur, alignement, remplissage, style)
```

- `largeur` : largeur totale souhaitée en colonnes (octets). Si le texte est
  plus court, il est complété par `remplissage` ; il n'est **jamais tronqué**.
- `alignement` : `LEFT` (`GAUCHE`), `RIGHT` (`DROITE`), `CENTER` (`CENTRE`), ou
  les raccourcis `<`, `>`, `^`. Défaut : `LEFT`.
- `remplissage` : chaîne répétée/ajustée pour compléter (défaut : un espace).
- `style` : style ANSI optionnel appliqué au texte affiché : `BOLD` (`GRAS`),
  `DIM`, `UNDERLINE` (`SOULIGNE`), `REVERSE` (`INVERSE`), couleurs `BLACK`,
  `RED`, `GREEN`, `YELLOW`, `BLUE`, `MAGENTA`, `CYAN`, `WHITE`, `GRAY`
  (noms français acceptés : `ROUGE`, `VERT`, `JAUNE`, `BLEU`, `BLANC`). Le
  style est désactivé automatiquement par le terminal si celui-ci ne gère pas
  les séquences ANSI ; pour des sorties purement textuelles, n'utilisez pas
  ce cinquième argument.

Fonctions et paramètres complémentaires :

| Fonction | Description |
|---|---|
| `Print(valeur [, largeur, alignement, remplissage, style])` | Identique à `Message` étendu, mais **sans saut de ligne** final. |
| `NewLine()` | Affiche un saut de ligne seul. |
| `ClearScreen()` | Efface l'écran et place le curseur en haut à gauche (séquence ANSI `ESC[2J ESC[H`). |
| `PadLeft(texte, largeur [, remplissage])` | Aligne à droite en complétant à gauche (ex. `PadLeft("7", 3, "0")` → `"007"`). |
| `PadRight(texte, largeur [, remplissage])` | Aligne à gauche en complétant à droite. |
| `Center(texte, largeur [, remplissage])` | Centre le texte dans la largeur (alias : `CenterText`). |
| `WrapText(texte, largeur)` | Découpe les lignes/paragraphes en respectant les mots ; les mots trop longs sont coupés et les sauts de ligne existants (`Chr(10)`) sont conservés. |
| `Repeat(texte, fois)` | Répète `texte` `fois` (alias : `RepeatText`). |
| `Rule(largeur [, caractere])` | Renvoie une ligne de séparation (tirets `-` par défaut). |
| `Box(texte [, largeur])` | Renvoie un cadre multi-lignes autour de `texte` (retour à la ligne automatique dans la largeur intérieure ; largeur automatique si omise). |
| `FormatNumber(x, decimales)` | Formate un nombre avec un nombre fixe de décimales (`0` à `15`, arrondi standard). |
| `ReadLine([invite])` | Affiche éventuellement `invite`, lit une ligne sur l'entrée standard et la renvoie sans le saut de ligne ; renvoie `?` en fin d'entrée. |

Exemples :

```mispl
Message("OK", 10, "CENTER", ".");
Message("42", 4, "RIGHT", "0");
Message("Titre", 40, "CENTER", "=");
Message("Alerte", 30, "LEFT", " ", "RED");

Message("pad    = [" + PadLeft("7", 3, "0") + "]");
Message("centre = [" + Center("MISPL", 11, "-") + "]");
Message("regle  = " + Rule(20, "="));
Message("nombre = " + FormatNumber(3.14159, 2));
Message("coupe  = [" + WrapText("un deux trois quatre cinq", 10) + "]");
Message(Box("Bonjour", 20));
Message(Box("Texte long qui sera automatiquement renvoye a la ligne", 24));
```

Sorties (extraits) :

```text
....OK....
0042
=================Titre==================
Alerte                        (texte rouge ANSI, non visible ici)
pad    = [007]
centre = [---MISPL---]
regle  = ====================
nombre = 3.14
coupe  = [un deux
trois
quatre
cinq]
+------------------+
| Bonjour          |
+------------------+
+----------------------+
| Texte long qui sera  |
| automatiquement      |
| renvoye a la ligne   |
+----------------------+
```

> Les largeurs et les chaînes sont manipulées en **octets**, comme `Len` et
> `SubStr`. Pour un alignement parfait avec des accents, gardez des largeurs
> suffisantes ou utilisez des caractères ASCII dans les bordures.

### 8.9 Fonctions externes et contexte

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

### 8.10 Fonctions utilisateur

Un script peut déclarer une ou plusieurs fonctions au niveau supérieur avec
`FUNCTION nom(paramètres) ... ENDFUNCTION;`. Le nom et les paramètres sont
insensibles à la casse. Les fonctions peuvent s'appeler entre elles, y compris
de façon récursive, quel que soit l'ordre de déclaration.

```mispl
FUNCTION Factorielle(N)
    IF N <= 1 THEN
        RETURN 1;
    ENDIF;
    RETURN N * Factorielle(N - 1);
ENDFUNCTION;

FUNCTION Addition(A, B)
    RESULTAT := A + B;
    RETURN RESULTAT;
ENDFUNCTION;

Message("6! = " + Factorielle(6));      /* 720 */
Message("4 + 5 = " + Addition(4, 5));  /* 9 */
```

Règles de portée et de retour :

- chaque fonction possède ses **propres variables locales** ; une variable du
  script principal ou d'une autre fonction n'est pas visible directement ;
- les paramètres sont des variables locales initialisées avec les arguments
  passés ; un argument manquant vaut `?` ;
- les tableaux et dictionnaires sont manipulés par référence : une fonction
  qui modifie un tableau reçu en paramètre modifie le tableau de l'appelant ;
- `RETURN expression;` renvoie la valeur et termine la fonction ; `RETURN;` ou
  l'absence de `RETURN` renvoie `?` ;
- les fonctions nommées doivent être déclarées au niveau supérieur du script
  (pas à l'intérieur d'un `IF` ou d'un `WHILE`) ; les fonctions anonymes
  (`FUNCTION(...) ... ENDFUNCTION`) sont des expressions décrites en section
  8.14.

### 8.11 Tableaux et dictionnaires natifs

MISPL dispose de deux collections natives, en plus des listes stockées dans des
chaînes (section 8.4) :

- **tableaux** : listes ordonnées indexées à partir de `0`, littéral
  `[v1, v2, v3]` ou constructeur `Array()`, alias `ArrayNew`/`MakeArray` ;
- **dictionnaires** : associations clé texte / valeur, littéral
  `{"cle": valeur, ...}` ou constructeur `Dict()` (alias `NewDict`, `Map`).

Les deux collections sont des valeurs dynamiques (`TypeOf` renvoie `ARRAY` ou
`DICT`) et peuvent contenir n'importe quelle valeur MISPL, y compris d'autres
collections.

```mispl
NOMBRES := [5, 2, 9];
ArrayPush(NOMBRES, 4);
ArraySort(NOMBRES);
Message(ArrayJoin(NOMBRES, ", "));      /* 2, 4, 5, 9 */
Message("Taille = " + Len(NOMBRES));   /* 4 */
Message("Premier = " + NOMBRES[0]);    /* 2 */

PATIENT := {"Nom": "Martin", "Age": 42};
PATIENT.Ville := "Lille";
Message(PATIENT.Nom + " a " + PATIENT["Age"] + " ans");
DictSet(PATIENT, "Age", 43);
Message("Age = " + PATIENT.Age);       /* 43 */

/* Un tableau s'agrandit automatiquement lors d'une affectation hors limites */
NOMBRES[5] := 7;
Message("Dernier = " + NOMBRES[5]);    /* 7 */
```

Accès et affectation :

- `tableau[i]` : index entier à partir de `0` ; un index négatif part de la fin
  (`-1` = dernier élément) ; un index hors limites renvoie `?` ;
- `tableau[i] := valeur;` : modifie l'élément ; si `i` dépasse la taille, le
  tableau est complété par des `?` jusqu'à l'indice demandé ;
- `dict[cle]` et `dict.cle` : renvoient la valeur associée ou `?` si la clé est
  absente ; l'affectation `dict[cle] := valeur;` ou `dict.cle := valeur;`
  ajoute ou remplace l'entrée ;
- `tableau.Length` (ou `.Len`) renvoie la taille d'un tableau.

Fonctions natives des tableaux :

| Fonction | Description |
|---|---|
| `Array(v1, ...)` / `ArrayNew` / `MakeArray` | Crée un tableau à partir des arguments. |
| `ArrayPush(t, v1, ...)` / `Push` | Ajoute une ou plusieurs valeurs en fin de tableau ; renvoie la nouvelle taille. |
| `ArrayPop(t)` / `Pop` | Retire et renvoie le dernier élément (`?` si vide). |
| `ArrayGet(t, i)` / `ArraySet(t, i, v)` | Lit / écrit un élément par index. |
| `ArrayInsert(t, i, v)` | Insère `v` avant l'indice `i` (ou en fin si `i` est omis). |
| `ArrayRemoveAt(t, i)` | Retire et renvoie l'élément à l'indice `i`. |
| `ArrayRemove(t, v)` | Retire la première occurrence de `v` ; renvoie `TRUE`/`FALSE`. |
| `ArrayClear(t)` | Vide le tableau. |
| `ArrayContains(t, v)` / `ArrayIndexOf(t, v)` | Recherche une valeur ; `IndexOf` renvoie `-1` si absente. |
| `ArraySlice(t, debut [, fin])` | Renvoie un nouveau tableau (indices `debut` inclus, `fin` exclu). |
| `ArrayReverse(t)` / `ArraySort(t [, "DESC"])` | Inverse / trie le tableau sur place et le renvoie. |
| `ArrayCopy(t)` | Renvoie une copie superficielle du tableau. |
| `ArrayJoin(t [, separateur])` | Concatène les éléments en texte (séparateur `,` par défaut). |
| `ArrayFromText(texte [, separateur])` / `Split` | Découpe un texte en tableau de chaînes. |
| `Len(t)` / `ArrayLen` / `ArraySize` | Taille du tableau. |
| `IsArray(v)` | Vrai si `v` est un tableau. |

Fonctions natives des dictionnaires :

| Fonction | Description |
|---|---|
| `Dict(k1, v1, ...)` / `DictNew` / `NewDict` / `Map` | Crée un dictionnaire à partir de paires clé/valeur. |
| `DictGet(d, cle [, defaut])` | Lit une clé avec valeur par défaut optionnelle. |
| `DictSet(d, cle, v)` | Ajoute ou remplace une entrée. |
| `DictHas(d, cle)` / `DictContains` | Vrai si la clé existe (`FALSE` sinon). |
| `DictRemove(d, cle)` | Supprime la clé ; renvoie `TRUE`/`FALSE`. |
| `DictClear(d)` | Vide le dictionnaire. |
| `DictKeys(d)` / `DictValues(d)` | Renvoie un tableau contenant les clés / les valeurs. |
| `Len(d)` / `DictLen` / `DictSize` | Nombre d'entrées. |
| `IsDict(v)` / `IsMap(v)` | Vrai si `v` est un dictionnaire. |

`Len` et `TypeOf` fonctionnent aussi sur les chaînes et les autres valeurs :
`Len("abc")` vaut `3` et `TypeOf(42)` vaut `"INTEGER"`.

### 8.12 Gestion structurée des erreurs (`TRY` / `CATCH` / `THROW`)

Une erreur structurée se compose de quatre champs : `Message` (texte), `Code`
(texte court, `THROW` par défaut), `Type` (catégorie, `Error` par défaut) et
`Value` (valeur libre éventuelle). L'instruction `TRY ... CATCH ... ENDTRY;`
intercepte les erreurs levées dans son corps.

```mispl
FUNCTION VerifierAge(Age)
    IF Age < 0 THEN
        Error("age negatif", "E_AGE");
    ENDIF;
    RETURN Age;
ENDFUNCTION;

TRY
    VerifierAge(-5);
CATCH(E)
    Message("Erreur [" + E.Code + "] : " + E.Message);
ENDTRY;
```

Affichage : `Erreur [E_AGE] : age negatif`.

Syntaxe complète :

```text
TRY
    instructions
[CATCH [(variable)] [WHEN condition] instructions]*
[FINALLY instructions]
ENDTRY;
```

Les clauses `CATCH` sont testées dans l'ordre. Un `CATCH` sans `WHEN` est
généralement placé en dernier. La variable de réception est un dictionnaire
contenant :

| Champ | Contenu |
|---|---|
| `Message` | Texte de l'erreur. |
| `Code` | Code court (`THROW`, `ERROR`, `E_METIER`, ...). |
| `Type` | Catégorie (`Error`, `AssertionError`, ...). |
| `Value` | Valeur payload libre. |
| `Line` | Numéro de ligne MISPL au moment du lancer. |
| `Function` | Nom de la dernière fonction MISPL ou `<lambda>`. |
| `Stack` | Tableau de chaînes `Fonction:ligne`, de l'appel main jusqu'au lieu de l'erreur. |

Fonctionnement :

- `THROW expression;` (ou appel `Throw(expression)`) lève une erreur à partir
  d'une expression :
  - une chaîne devient le `Message` ;
  - un dictionnaire peut fournir `Message`, `Code`, `Type`, `Value`, `Line`,
    `Function` et `Stack` ;
  - toute autre valeur est convertie en texte pour `Message` ;
- `THROW;` lève une erreur générique ;
- `Error(message [, code])` lève une erreur avec le code donné (`ERROR` par
  défaut) ;
- `Assert(condition [, message])` lève une erreur de code `ASSERT` et de type
  `AssertionError` si la condition est fausse ;
- `CATCH (E) WHEN E.Code = "E_METIER"` ne traite que les erreurs vérifiant la
  condition ; les clauses suivantes sont essayées si la condition est fausse ;
- `FINALLY` est exécuté sur tous les chemins : fin normale du `TRY`, `CATCH`
  réussi, `RETURN`, `BREAK`, `CONTINUE` ou erreur non capturée ;
- un `THROW` ou un appel à une fonction qui lève une erreur interrompt
  immédiatement l'exécution jusqu'au `CATCH` compatible le plus proche ; les
  blocs `TRY` peuvent être imbriqués et un `CATCH` peut relancer l'erreur
  (`THROW E;` ou `THROW "nouveau message";`) ;
- une erreur levée dans une fonction utilisateur se propage à l'appelant ;
- si aucune erreur ne survit au `CATCH`, le drapeau d'erreur est remis à zéro ;
- `ErrorInfo([err])`, `ErrorMessage([err])`, `ErrorCode([err])`,
  `ErrorType([err])`, `ErrorValue([err])`, `HasError()`, `ClearError()`
  permettent d'inspecter ou de réinitialiser l'état d'erreur courant ;
- une erreur **non capturée** en haut du script arrête le programme avec un
  message sur la sortie d'erreur, la pile MISPL et un code de sortie non nul
  (`1`).

Exemple avec filtre, pile et `FINALLY` :

```mispl
FUNCTION Verifier(Montant)
    IF Montant < 0 THEN
        Error("montant negatif", "E_MONTANT");
    ENDIF;
    RETURN Montant;
ENDFUNCTION;

TRY
    Verifier(-1);
CATCH(E) WHEN E.Code = "E_AUTRE"
    Message("Autre erreur");
CATCH(E) WHEN E.Code = "E_MONTANT"
    Message("Code=" + E.Code + " ligne=" + E.Line);
    Message("Pile=" + ArrayJoin(E.Stack, " <- "));
FINALLY
    Message("Trace toujours ecrite");
ENDTRY;
```

Les opérations qui ne lèvent pas d'erreur structurée conservent leur
comportement historique : division par zéro, domaine mathématique invalide ou
accès hors limites renvoient toujours `?`.

### 8.13 Types backend étendus

En plus des entiers, flottants, booléens, chaînes, tableaux et dictionnaires,
le runtime possède des valeurs explicites `NULL`, des décimaux exacts, des
dates, des binaires et des fonctions. `TypeOf` renvoie respectivement
`NULL`, `DECIMAL`, `DATE`, `DATETIME`, `BINARY` ou `FUNCTION`.

#### `NULL`

`NULL` est une valeur nulle explicite, différente de `?` (valeur inconnue).

```mispl
Message(IsNull(NULL));       /* TRUE */
Message(IsNull(?));          /* FALSE */
Message(NULL);               /* NULL */
```

#### Décimaux exacts

Les décimaux conservent une échelle (nombre de chiffres après la virgule) et
évitent les erreurs d'arrondi binaires sur les montants.

| Fonction | Description |
|---|---|
| `Decimal(v [, echelle])` | Convertit un texte, entier, flottant ou décimal en décimal exact. |
| `DecimalRound(v, echelle)` | Arrondit à l'échelle demandée. |
| `DecimalAbs(v)` | Valeur absolue décimale. |
| `DecimalScale(v)` | Échelle actuelle. |
| `DecimalString(v)` / `DecimalToString(v)` | Écriture texte avec zéros de l'échelle. |

Les opérateurs `+`, `-`, `*`, `/` utilisent l'arithmétique décimale dès qu'un
opérande est décimal ou entier compatible.

```mispl
Prix := Decimal("12.345");
Taxe := Decimal("0.655");
Total := Prix + Taxe;
Message(DecimalToString(Total));                  /* 13.000 */
Message(DecimalToString(DecimalRound("2.5", 0))); /* 3 */
```

#### Dates et heures

Les dates sont stockées en interne en secondes epoch UTC et imprimées en
ISO-8601.

| Fonction | Description |
|---|---|
| `Date(texte)` / `Date(annee, mois, jour)` | Construit une date seule. |
| `DateTime(texte)` / `DateTime(a, m, j, h, mi, s)` | Construit une date-heure. |
| `DateAdd(d, quantite, unite)` | Ajoute `years`, `months`, `days`, `hours`, `minutes` ou `seconds`. |
| `DateDiff(a, b [, unite])` | Différence `a - b` dans l'unité demandée (`days` par défaut). |
| `DatePart(d, partie)` | Extrait `year`, `month`, `day`, `hour`, `minute`, `second`, `weekday`. |
| `DateToString` / `DateTimeToString` | Formatage historique via `strftime`. |

```mispl
Jour := Date("2024-02-29");
Message(Jour);                                  /* 2024-02-29 */
Message(DateAdd(Jour, 1, "years"));             /* 2025-02-28 */
Message(DateDiff(Date("2024-03-01"), Jour));    /* 1 */
```

#### Binaires et encodages

Le type `BINARY` représente une suite d'octets.

| Fonction | Description |
|---|---|
| `Bytes(v)` / `Binary(v)` / `BytesOf(v)` | Depuis un texte, un tableau d'octets ou un binaire. |
| `BytesText(b)` / `BytesToString(b)` | Convertit les octets en texte. |
| `ByteLen(b)` / `BytesLen(b)` / `ByteLength(b)` | Nombre d'octets. |
| `BytesGet(b, i)` | Octet à l'index `i` (0..255). |
| `BytesSlice(b, debut [, fin])` | Tranche binaire. |
| `BytesConcat(...)` | Concatène binaires, textes et tableaux d'octets. |
| `BytesBase64(b)` / `Base64Encode(b)` | Encode en Base64. |
| `BytesHex(b)` / `HexEncode(b)` | Encode en hexadécimal. |
| `BytesFromBase64(t)` / `Base64Decode(t)` | Décode du Base64. |
| `BytesFromHex(t)` / `HexDecode(t)` | Décode de l'hexadécimal. |

#### JSON

`JSONParse(texte)` produit des dictionnaires/tableaux/valeurs MISPL ;
`JSONStringify(v [, pretty])` effectue la sérialisation inverse. Les décimaux
sont écrits comme des nombres JSON, les `NULL` en `null`.

```mispl
J := JSONParse("{""nom"": ""Ada"", ""notes"": [18, 15]}");
Message(J.nom + " " + J.notes[0]);
Message(JSONStringify({"ok": TRUE, "vide": NULL}));
```

### 8.14 Lambdas, closures et fonctions de tableau

Une fonction anonyme est une expression :

```text
FUNCTION [(parametres)] instructions ENDFUNCTION
```

Elle peut être stockée dans une variable, passée en argument, renvoyée par
une fonction ou appelée immédiatement. Les variables locales capturées sont
partagées sous forme de boîtes mutables : une closure voit les modifications
effectuées après sa création et ses propres modifications sont visibles des
autres closures capturant la même variable.

```mispl
Adder := FUNCTION(N)
    RETURN FUNCTION(X)
        RETURN X + N;
    ENDFUNCTION;
ENDFUNCTION;

Add10 := Adder(10);
Message(Add10(32));                 /* 42 */

Compteur := FUNCTION()
    N := 0;
    RETURN FUNCTION()
        N := N + 1;
        RETURN N;
    ENDFUNCTION;
ENDFUNCTION;
C := Compteur();
Message(C() + "," + C());           /* 1,2 */
```

L'appel d'une valeur fonction se fait avec `f(args)` lorsque `f` est une
variable, ou avec `(expression)(args)` pour une expression parenthésée.
`Apply(f, args...)` (alias `Call`) appelle une valeur fonction avec les
arguments fournis.

Les fonctions de collection acceptent des callbacks :

| Fonction | Description |
|---|---|
| `ArrayMap(t, f)` | Renvoie un nouveau tableau avec `f(valeur, index)`. |
| `ArrayFilter(t, f)` | Conserve les éléments pour lesquels `f(valeur, index)` est vrai. |
| `ArrayReduce(t, f [, initial])` | Réduit le tableau avec `f(accumulateur, valeur, index)`. |
| `Apply(f, ...)` / `Call(f, ...)` | Appelle une valeur fonction. |

```mispl
Carres := ArrayMap([1, 2, 3], FUNCTION(X) RETURN X * X; ENDFUNCTION);
Message(ArrayJoin(Carres, ","));    /* 1,4,9 */

Total := ArrayReduce([1, 2, 3, 4],
    FUNCTION(A, B) RETURN A + B; ENDFUNCTION, 0);
Message(Total);                     /* 10 */
```

### 8.15 Import de modules

Un fichier peut en importer un autre avec :

```mispl
IMPORT "outils.mispl";
IMPORT "sous/domaine.mispl";
```

Le chemin est relatif au fichier source qui contient l'`IMPORT`. Les fonctions
du fichier importé sont ajoutées au module courant et peuvent être appelées
normalement. Les instructions de niveau supérieur du fichier importé sont
exécutées à l'endroit de la première importation. Un même fichier n'est importé
qu'une seule fois par compilation ; les cycles d'import sont détectés et
provoquent une erreur de compilation.

```mispl
/* outils.mispl */
FUNCTION Double(X)
    RETURN X * 2;
ENDFUNCTION;

/* programme.mispl */
IMPORT "outils.mispl";
Message(Double(21));                /* 42 */
```

Les chemins absolus et les chemins relatifs avec `..` sont acceptés. Les
instructions et variables de niveau supérieur d'un module sont fusionnées dans
le corps principal à l'emplacement du premier import ; elles restent donc
visibles dans la suite du script principal. En revanche, chaque fonction nommée
possède ses propres variables locales et ne lit pas les variables du corps
principal : pour partager un état mutable entre fonctions, utilisez une closure
lambda ou passez une collection en argument.

### 8.16 Mémoire, GC et dispatch natif

Le runtime C utilise un tas tracé avec un garbage collector mark-sweep et
balayage conservateur de la pile/des registres. L'état du runtime (tas,
fichiers ouverts, contexte, erreur, pile d'appels) est `_Thread_local` ;
l'architecture est donc réentrante et isolée par thread côté C. Le `main`
natif initialise la limite de pile du thread principal via
`mispl_runtime_thread_init` ; un thread C qui appellerait directement l'API
runtime devrait faire de même.

Le GC se déclenche automatiquement lorsque le tas dépasse un seuil dynamique ;
les boucles émettent également des points de sécurité. Deux fonctions
d'observation sont disponibles :

| Fonction | Description |
|---|---|
| `GC()` | Force une collecte et renvoie le nombre d'octets libérés. |
| `MemoryStats()` | Dictionnaire `Allocated`, `Threshold`, `Collections`, `Blocks`. |

```mispl
GC();
Stats := MemoryStats();
Message("Collections=" + Stats.Collections + " blocs=" + Stats.Blocks);
```

Les dictionnaires MISPL utilisent une table de hachage FNV-1a avec résolution
linéaire et conservent l'ordre d'insertion. Le dispatch des fonctions natives
passe par une table de hachage ouverte (1024 alvéoles), évitant une longue
série de comparaisons à chaque appel. Les extensions natives utilisent en
complément un registre dynamique (section 8.17). Ces optimisations sont
transparentes pour le programmeur.

### 8.17 API native et module sockets

#### SDK C public

Le runtime expose une ABI C stable dans
[`mispl_sdk.h`](src/main/resources/runtime/mispl_sdk.h). Les modules natifs
reçoivent et renvoient des `MisplValue*` opaques et utilisent les fonctions
publiques :

- constructeurs : `mispl_int`, `mispl_float`, `mispl_bool`, `mispl_str`,
  `mispl_string_new_len`, `mispl_bytes_new`, `mispl_null`, `mispl_make_array`,
  `mispl_make_dict` ;
- lecture : `mispl_value_type`, `mispl_value_to_int`,
  `mispl_value_to_double`, `mispl_value_get_string`, `mispl_bytes_data`,
  `mispl_bytes_length` ;
- collections : `mispl_array_length/get/push`,
  `mispl_dict_length/key/value/get/set` ;
- erreurs et mémoire : `mispl_throw`, `mispl_error_active`,
  `mispl_gc_collect` ;
- registre : `mispl_register_native(nom, fonction)` et
  `mispl_native_lookup(nom)`.

Une fonction native a la même signature que les builtins du runtime :

```c
#include "mispl_sdk.h"

static MisplValue* ma_fonction(int32_t argc, MisplValue** argv) {
    int64_t x = 0;
    if (argc < 1 || !mispl_value_to_int(argv[0], &x)) return mispl_unknown();
    return mispl_int(x * 2);
}

__attribute__((constructor))
static void mon_module_init(void) {
    mispl_register_native("MADUBLE", ma_fonction);
}
```

Les modules placés dans `src/main/resources/runtime/modules/` sont extraits et
compilés automatiquement avec le runtime. Un module peut aussi être compilé
séparément et chargé dynamiquement ; le registre accepte déjà les nouvelles
fonctions sans modifier la grammaire ni le visiteur MISPL.

#### Fonctions sockets

Le module `mispl_socket.c` est compilé et lié par défaut. Il fournit des
sockets TCP/UDP bloquantes avec timeouts, DNS et un serveur séquentiel. Les
handles sont des entiers MISPL ; il faut les fermer avec `SocketClose`.

| Fonction | Description |
|---|---|
| `SocketResolve(host)` | Résout un nom ou une IP et renvoie un tableau d'adresses. |
| `SocketConnect(host, port [, timeout])` | Connexion TCP ; timeout de connexion et d'E/S en secondes. |
| `SocketListen(host, port [, backlog])` | Crée un socket d'écoute TCP. |
| `SocketAccept(listen [, timeout])` | Accepte une connexion ; renvoie un handle client ou `?` en cas de timeout/erreur. |
| `SocketUdp()` | Crée un socket UDP IPv4. |
| `SocketSend(s, texteOuBytes)` | Envoie toutes les données TCP ; renvoie le nombre d'octets. |
| `SocketSendTo(u, host, port, data)` | Envoie un datagramme UDP. |
| `SocketRecv(s [, max [, timeout]])` | Reçoit des octets en `BINARY`. |
| `SocketRecvText(s [, max [, timeout]])` | Reçoit des octets convertis en chaîne. |
| `SocketRecvFrom(u [, max [, timeout]])` | Reçoit un datagramme et renvoie `{Data, Host, Port}`. |
| `SocketSetTimeout(s, secondes)` | Positionne les timeouts d'envoi/réception. |
| `SocketClose(s)` | Ferme le socket. |
| `SocketLastError()` | Dernier message d'erreur native du thread courant. |

Client TCP :

```mispl
S := SocketConnect("127.0.0.1", 8080, 5);
IF S > 0 THEN
    SocketSend(S, "PING" + Chr(10));
    Reponse := SocketRecvText(S, 4096, 5);
    Message(Trim(Reponse));
    SocketClose(S);
ENDIF;
```

Serveur séquentiel (une connexion à la fois) :

```mispl
Ecoute := SocketListen("127.0.0.1", 8080, 16);
Client := SocketAccept(Ecoute, 30);
IF Client > 0 THEN
    Requete := SocketRecvText(Client, 8192, 10);
    Message("Reçu : " + Requete);
    SocketSend(Client, "HTTP/1.1 200 OK" + Chr(13) + Chr(10)
        + "Content-Length: 2" + Chr(13) + Chr(10) + Chr(13) + Chr(10)
        + "OK");
    SocketClose(Client);
ENDIF;
SocketClose(Ecoute);
```

UDP :

```mispl
U := SocketUdp();
SocketSendTo(U, "127.0.0.1", 9090, "ping");
Reponse := SocketRecvFrom(U, 4096, 2);
Message(Reponse.Host + ":" + Reponse.Port + " -> " + BytesText(Reponse.Data));
SocketClose(U);
```

Ces sockets sont bloquants. Ils conviennent aux scripts, clients CLI, petits
services internes et tests. Un serveur à forte concurrence nécessitera plus
tard un event loop, des threads ou un module HTTP serveur dédié. HTTPS,
PostgreSQL et les protocoles à authentification complexe se placent
naturellement dans des modules C adaptateurs (`libcurl`, `libpq`, ...)
utilisant la même ABI.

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

La syntaxe `cible[clé]` sert à trois usages :

1. référencer une valeur énumérée :
   `Message(MailPriority["High"]); /* affiche High */` — si la cible n'est pas
   une collection, l'indexation renvoie le texte de la clé comme auparavant ;
2. lire un élément d'un tableau natif (`NOMBRES[0]`) ou une entrée de
   dictionnaire (`PATIENT["Age"]`), voir section 8.11 ;
3. affecter un élément : `NOMBRES[1] := 8;` ou `PATIENT["Age"] := 43;`.

Pour les listes stockées dans une chaîne, continuez d'utiliser les fonctions de
la section 8.4.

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

- Ne pas oublier le point-virgule après `ENDIF`, `DONE`, `ENDTRY` et
  `ENDFUNCTION` (le `;` après `ENDFUNCTION` est optionnel), ainsi qu'après
  chaque déclaration, affectation, `RETURN`, `THROW` et appel de fonction :
  `IF ... ENDIF;`, `WHILE ... DONE;`, `TRY ... ENDTRY;`.
- L'affectation est `:=`, pas `=` ; l'égalité est `=`, l'inégalité `<>`.
- Il n'y a pas de `ELSIF`, `ELSEIF`, `FOR` classique ou `SWITCH` ; utilisez
  `FOREACH`, `IF/ELSE` et les `CATCH` ordonnés. `BREAK` et `CONTINUE` sont
  disponibles dans les boucles `WHILE` et `FOREACH`.
- Il n'y a pas de commentaire de ligne `//` ou `--`, seulement `/* ... */`.
- Une déclaration n'accepte pas d'initialisation : `INTEGER x := 1;` est
  invalide ; écrivez `INTEGER x; x := 1;`.
- Les mots-clés (`FUNCTION`, `ENDFUNCTION`, `TRY`, `CATCH`, `WHEN`, `FINALLY`,
  `ENDTRY`, `THROW`, `FOREACH`, `IN`, `BREAK`, `CONTINUE`, `IMPORT`, `NULL`,
  etc.) sont réservés et ne peuvent pas servir de nom de variable. Ils restent
  acceptés comme nom de membre après un point (par exemple `.Function.Description`
  dans un script existant).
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
- Les fonctions utilisateur nommées sont déclarées au niveau supérieur avec
  `FUNCTION ... ENDFUNCTION` ; leurs variables sont locales à la fonction. Les
  lambdas sont des valeurs anonymes et peuvent capturer des variables locales
  sous forme de closures (section 8.14). Le script principal reste une suite
  d'instructions dont le résultat final est la valeur de `RETURN`.
- `RETURN` termine la fonction ou le script courant, y compris depuis
  l'intérieur d'une boucle ; les blocs `FINALLY` actifs sont d'abord exécutés.
- Un `THROW` ou une fonction d'erreur (`Error`, `Assert`) non capturé par un
  `TRY/CATCH` arrête le programme avec un code de sortie non nul. Les erreurs
  non structurées historiques (division par zéro, domaine invalide) continuent
  de renvoyer `?`.
- Le runtime natif imprime la valeur de `RETURN` à la fin. Si vous ne voulez
  aucune ligne supplémentaire, terminez par `RETURN ?;` ou `RETURN;`.
- `Message` affiche immédiatement ; `RETURN` n'affiche qu'à la fin de
  l'exécution.
- Les fonctions mathématiques renvoient `?` en cas de domaine invalide
  (`Sqrt(-1)`, `Log(0)`, `Asin(2)`, division par zéro dans `Mod`, ...) : testez
  le résultat avec `<> ?` si nécessaire. Les angles trigonométriques sont en
  radians.
- `FileOpen` renvoie un entier ou `?` ; fermez toujours le descripteur avec
  `FileClose` (ou utilisez les fonctions `FileReadAll`/`FileWriteAll` qui
  gèrent l'ouverture et la fermeture). En cas d'échec, `FileLastError()` donne
  le détail système.
- `Message` étendu ne tronque jamais : `largeur` sert uniquement à compléter
  le texte. Les largeurs sont comptées en octets comme `Len`/`SubStr`.

### 11.5 Listes, tableaux et dictionnaires

- Les « listes » historiques sont des chaînes séparées par un séparateur ; les
  positions de `Lookup`, `Entry` et `RemoveEntry` commencent à **1**.
- `Lookup` renvoie `0` quand l'élément est absent ; `Entry` renvoie `?` quand
  la position est hors limites.
- Les tableaux natifs (`[...]`) et dictionnaires (`{...}`) sont des valeurs
  distinctes : leurs index de tableau commencent à **0**, et un index négatif
  part de la fin. Ne mélangez pas les deux conventions dans une même variable.
- `[]` sur une cible qui n'est ni tableau ni dictionnaire conserve l'ancien
  comportement d'énumération (`MailPriority["High"]` renvoie `"High"`).

### 11.6 Bonnes pratiques

1. Déclarez les variables avec un type conventionnel lisible (`STRING`, `INTEGER`,
   `FRACTIONAL`, `LOGICAL`, `ORDER`, etc.).
2. Initialisez les variables avant de les utiliser et testez `<> ?` lorsqu'une
   valeur provient du contexte.
3. Utilisez `Decimal`/`DecimalToString` pour les montants et calculs financiers
   exacts ; réservez `FractionalToString` aux anciens affichages de flottants.
4. Préférez `IfKnownString` pour afficher une valeur potentiellement inconnue
   sans obtenir de texte vide inattendu.
5. Parenthésez les conditions composées et les conditionnelles en ligne.
6. Commentez les règles métier avec `/* ... */` et gardez une indentation
   régulière, même si elle est ignorée par le langage.
7. Pour les sorties console structurées, centralisez la mise en page dans des
   variables (`Rule`, `Box`, `PadLeft`, `Center`) et réutilisez-les dans
   `Message` plutôt que de multiplier les espaces manuels.
8. Utilisez `FormatNumber(x, n)` pour les résultats mathématiques et
   `FractionalToString` pour les affichages à deux décimales existants ; pensez
   à vérifier `FileLastError()` après un échec d'ouverture ou d'écriture.
9. Pour les erreurs métier prévisibles, préférez `Error(message, code)` dans
   une fonction et interceptez-les avec `TRY/CATCH` au niveau approprié ;
   réservez `THROW` aux erreurs réellement exceptionnelles.
10. Utilisez les tableaux et dictionnaires natifs pour les données structurées
    (listes d'éléments, fiches clé/valeur) et gardez les chaînes délimitées
    pour les formats textuels historiques (`Lookup`, `Entry`, `RemoveEntry`).

---

## 12. Résumé syntaxique

Cette grammaire résumée reprend les constructions acceptées par `MISPL.g4`.
Les crochets `[ ... ]` indiquent un élément optionnel, `*` signifie « zéro ou
plusieurs fois », et `type` désigne n'importe quel identifiant utilisé comme
nom de type.

```text
script        : (fonction | import | instruction)* ;

import        : "IMPORT" STRING ";" ;
fonction      : "FUNCTION" IDENT "(" [parametres] ")" instruction* "ENDFUNCTION" [";"] ;
lambda        : "FUNCTION" "(" [parametres] ")" instruction* "ENDFUNCTION" ;
parametres    : IDENT ("," IDENT)* ;

instruction   : type IDENT ("," IDENT)* ";"
              | cible ":=" expression ";"
              | "IF" expression "THEN" instruction* ["ELSE" instruction*] "ENDIF" ";"
              | "WHILE" expression "DO" instruction* "DONE" ";"
              | "FOREACH" IDENT ["," IDENT] "IN" expression "DO" instruction* "DONE" ";"
              | "BREAK" ";"
              | "CONTINUE" ";"
              | "TRY" instruction* catch* ["FINALLY" instruction*] "ENDTRY" ";"
              | "THROW" [expression] ";"
              | "RETURN" [expression] ";"
              | logicExpr ";"
              | ";" ;

catch         : "CATCH" ["(" [IDENT] ")"] ["WHEN" expression] instruction* ;

cible         : baseSuffixe suffixe* ;
baseSuffixe   : IDENT | "." membre | "(" expression ")" ;
suffixe       : "." membre | "[" expression "]" ;
membre        : IDENT | "FUNCTION" | "TRY" | "CATCH" | "ENDTRY" | "THROW" ;

expression    : ifExpression | logicExpr ;
ifExpression  : "IF" expression "THEN" expression "ELSE" expression ;

logicExpr     : logicExpr "." membre ["(" [arguments] ")"]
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
              | (IDENT | "THROW") "(" [arguments] ")"
              | IDENT
              | "." membre ["(" [arguments] ")"]
              | "(" expression ")"
              | "(" expression ")" "(" [arguments] ")"
              | "[" [arguments] "]"
              | "{" [entreesDictionnaire] "}"
              | lambda ;

entreesDictionnaire : entree ("," entree)* ;
entree        : expression ":" expression ;

arguments     : expression ("," expression)* ;

litteral      : STRING | NOMBRE | "YES" | "NO" | "TRUE" | "FALSE" | "?" | "NULL" ;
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

- mots-clés : `IMPORT`, `IF`, `THEN`, `ELSE`, `ENDIF`, `WHILE`, `FOREACH`,
  `IN`, `DO`, `DONE`, `BREAK`, `CONTINUE`, `RETURN`, `FUNCTION`,
  `ENDFUNCTION`, `TRY`, `CATCH`, `WHEN`, `FINALLY`, `ENDTRY`, `THROW`,
  `NULL`, `AND`, `OR`, `NOT`, `YES`, `NO`, `TRUE`, `FALSE` (insensibles à la
  casse) ;
- opérateurs et ponctuation : `:=`, `<>`, `<=`, `>=`, `=`, `<`, `>`, `+`, `-`,
  `*`, `/`, `!`, `?`, `.`, `,`, `;`, `:`, `(`, `)`, `[`, `]`, `{`, `}` ;
- chaîne : `"..."`, avec `""` pour un guillemet et `\` littéral ;
- nombre : chiffres, éventuellement suivis de `.` et de chiffres, ou `.` suivi
  de chiffres ;
- identifiant : `[A-Za-z_][A-Za-z0-9_]*` (insensible à la casse) ;
- commentaire : `/* ... */`, imbrication autorisée ;
- espaces et retours à la ligne ignorés.

---

## Socle backend : OS, cryptographie, regex et modules natifs dynamiques

### Variables d'environnement, arguments CLI et horloge

| Fonction | Rôle |
|---|---|
| `GetEnv(nom [, defaut])` | Lit une variable d'environnement. Retourne `defaut` ou `?` si elle est absente. |
| `SetEnv(nom, valeur)` | Définit ou remplace une variable d'environnement (`TRUE`/`FALSE`). |
| `Args()` | Retourne un tableau contenant les arguments CLI passés au programme (hors options `--ctx cle=valeur` ; utilisez `--` pour transmettre `--ctx` littéralement). |
| `Exit([code])` | Libère le runtime et termine immédiatement le processus avec le code `code` (`0` par défaut). |
| `Sleep(ms)` | Suspend l'exécution pendant `ms` millisecondes (entier ou flottant `>= 0`). |
| `MonotonicMs()` | Retourne l'horloge monotone en millisecondes (adaptée aux mesures de durée et timeouts). |

### Cryptographie autonome et identifiants

Implémenté en C11 autonome sans dépendance externe (`STRING` ou `BINARY` en entrée) :

| Fonction | Rôle |
|---|---|
| `Sha256(donnees)` | Empreinte SHA-256 (FIPS 180-4) en hexadécimal minuscule (64 caractères). |
| `Sha256Bytes(donnees)` | Empreinte SHA-256 brute (`BINARY`, 32 octets). |
| `HmacSha256(cle, donnees)` | Signature HMAC-SHA-256 (RFC 2104) en hexadécimal minuscule. |
| `HmacSha256Bytes(cle, donnees)` | Signature HMAC-SHA-256 brute (`BINARY`, 32 octets). |
| `RandomBytes(n)` | Génère `n` octets aléatoires cryptographiques (`BINARY`, `0 <= n <= 1048576`). Utilise `/dev/urandom` sous Unix et `BCryptGenRandom` sous Windows. |
| `Uuid()` / `UuidV4()` | Génère un UUID v4 canonique (`xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx`). |

### Expressions régulières

Sous Linux/macOS, le runtime s'appuie sur POSIX `<regex.h>` (`REG_EXTENDED`). Sous Windows (cible MSVCRT sans `<regex.h>`), les appels échouent proprement et renseignent `RegexLastError()`.

| Fonction | Rôle |
|---|---|
| `RegexMatch(texte, motif [, flags])` | Retourne `TRUE` si `motif` correspond dans `texte`. Flag `"i"` = insensible à la casse, `"m"`/`"n"` = mode multiligne. |
| `RegexFind(texte, motif [, flags])` | Retourne `{"Match": ..., "Start": ..., "End": ..., "Groups": [...]}` (offsets en octets, 0-based) ou `?` si absent/invalide. |
| `RegexFindAll(texte, motif [, flags])` | Retourne un tableau contenant toutes les correspondances. |
| `RegexReplace(texte, motif, remplacement [, flags])` | Remplace toutes les occurrences (ou la première si flags contient `"1"` / `"f"`). Supporte `$0`, `$1`..`$9` et `$$`. |
| `RegexLastError()` | Message d'erreur de la dernière opération regex (vide si succès). |

Voir l'exemple exécutable [`samples/20_os_crypto_regex.mispl`](samples/20_os_crypto_regex.mispl).

### Modules natifs dynamiques (`dlopen` / `LoadLibrary`)

Les bibliothèques partagées compilées contre [`mispl_sdk.h`](src/main/resources/runtime/mispl_sdk.h) et exportant `MISPL_MODULE_ENTRY(fonction_enregistrement)` peuvent être chargées à l'exécution :

| Fonction | Rôle |
|---|---|
| `LoadModule(chemin)` | Charge la bibliothèque `.so`/`.dylib`/`.dll`, vérifie `MISPL_SDK_ABI_VERSION`, appelle `mispl_module_init`, déduplique par chemin et retourne `{"Path": ..., "AbiVersion": ..., "Loaded": TRUE}` (ou `?` en cas d'erreur). |
| `LoadedModules()` | Tableau des chemins des modules actuellement chargés. |
| `ModuleLastError()` | Diagnostic détaillé du dernier échec de chargement. |

Exemple Linux :

```bash
clang -shared -fPIC -std=c11 -Isrc/main/resources/runtime \
      samples/modules/demo_module.c -o /tmp/libdemo_module.so
./misplc -r samples/21_modules_dynamiques.mispl --run-arg /tmp/libdemo_module.so
```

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

---

## Licence

TONDEUR, Hervé, copyleft (c) 2027

Ce projet est distribué sous licence **Apache License, Version 2.0**.
Voir le fichier [LICENSE](LICENSE) pour le texte complet de la licence.

Vous ne pouvez utiliser ce fichier que conformément aux termes de la licence :
<http://www.apache.org/licenses/LICENSE-2.0>

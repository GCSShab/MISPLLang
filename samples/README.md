# Exemples MISPL compilables

Ces programmes illustrent les constructions supportées par le compilateur
MISPLLang. Ils sont utilisés par les tests bout-en-bout et par
[`../verifier-installation.sh`](../verifier-installation.sh).

## Compilation et exécution

Depuis la racine du projet :

```bash
# Compiler un exemple (produit l'ELF et le .ll dans le répertoire courant)
./misplc samples/01_hello.mispl
./01_hello

# Ou compiler + exécuter directement
./misplc -r samples/02_factorielle.mispl

# Tous les exemples dans un dossier de sortie dédié
mkdir -p build/samples
for f in samples/*.mispl; do ./misplc -q -d build/samples "$f"; done
```

## Catalogue

| Fichier | Notions illustrées |
|---|---|
| [`01_hello.mispl`](01_hello.mispl) | `Message`, concaténation, `RETURN` d'une expression arithmétique |
| [`02_factorielle.mispl`](02_factorielle.mispl) | Variables entières, boucle `WHILE`, multiplication, valeur de retour |
| [`03_chaines.mispl`](03_chaines.mispl) | Fonctions chaînes/listes (`Len`, `SubStr`, `Index`, `Replace`, `Entry`, `Lookup`, `RemoveEntry`, ...) |
| [`04_controle_logique.mispl`](04_controle_logique.mispl) | `IF/ELSE/ENDIF` imbriqués, `AND/OR/NOT`, `IF` inline, compteur cyclique |
| [`05_contexte.mispl`](05_contexte.mispl) | Membres `.Objet`, méthodes, index d'énumération, affectation de membre, `--ctx` |
| [`06_retour_expression.mispl`](06_retour_expression.mispl) | Forme minimale `RETURN <expression>;` (comme beaucoup de scripts réels) |
| [`07_exemple_complet.mispl`](07_exemple_complet.mispl) | Exemple complet et complexe : tout le langage en situation (voir [`GUIDE_UTILISATEUR_MISPL.md`](../GUIDE_UTILISATEUR_MISPL.md#105-exemple-complet-et-complexe--contrôle-qualité-dune-demande-danalyses)) |
| [`08_math_fichiers_formatage.mispl`](08_math_fichiers_formatage.mispl) | Bibliothèque mathématique (`Sqrt`, `Sin`, `Log`, `FormatNumber`, ...), fichiers (`FileWriteAll`, `FileOpen`, `FileReadLine`, ...) et mise en page (`Message` étendu, `Rule`, `Box`, `Center`, `WrapText`) |
| [`09_fonctions_collections_erreurs.mispl`](09_fonctions_collections_erreurs.mispl) | Fonctions utilisateur et récursion, tableaux (`[ ... ]`, `ArrayPush`, `ArraySort`, `ArrayJoin`), dictionnaires (`{ ... }`, accès `.cle` / `["cle"]`) et erreurs structurées (`TRY/CATCH`, `Error`, codes d'erreur) |
| [`10_fonctions_utilisateur.mispl`](10_fonctions_utilisateur.mispl) | Cas unitaires des fonctions : paramètres, retour, récursion simple et croisée, portée locale, arguments manquants/supplémentaires, collections par référence |
| [`11_fichiers_lecture_ecriture.mispl`](11_fichiers_lecture_ecriture.mispl) | Cas unitaires fichiers : création, écriture complète/incrémentale, lecture texte/binaire, descripteurs, lignes, position, fin de fichier, erreurs et nettoyage |
| [`12_fichiers_repertoires.mispl`](12_fichiers_repertoires.mispl) | Cas unitaires fichiers/répertoires : copie, renommage, déplacement, suppression, `mkdir`/`mkdirs`/`rmdir`, listage trié et manipulation des chemins |
| [`13_tableaux.mispl`](13_tableaux.mispl) | Cas unitaires des tableaux natifs : littéraux, index positif/négatif/hors limites, extension, `ArrayPush/Pop/Insert/RemoveAt/Remove/Slice/Sort/Reverse/Join/FromText`, tableaux imbriqués |
| [`14_dictionnaires.mispl`](14_dictionnaires.mispl) | Cas unitaires des dictionnaires natifs : littéraux, accès clé/membre, ajout/mise à jour/suppression, `DictGet/Set/Has/Keys/Values/Clear`, collections imbriquées |
| [`15_fonctions_natives.mispl`](15_fonctions_natives.mispl) | Cas unitaires des fonctions natives : texte, conversions et types, listes dans une chaîne, mathématiques, mise en page et domaines invalides |
| [`16_erreurs_explicites.mispl`](16_erreurs_explicites.mispl) | Cas unitaires des erreurs structurées : `THROW`, `Error`, `Assert`, dictionnaires d'erreur, propagation, `TRY/CATCH` imbriqués, relance et état d'erreur |
| [`17_types_avances.mispl`](17_types_avances.mispl) | `NULL`, décimaux exacts, `DATE`/`DATETIME`, binaires Base64/Hex et JSON |
| [`18_boucles_foreach_lambdas.mispl`](18_boucles_foreach_lambdas.mispl) | `FOREACH` sur tableaux/dictionnaires/texte/binaires, `BREAK`/`CONTINUE`, lambdas, closures et callbacks |
| [`19_erreurs_finally_pile.mispl`](19_erreurs_finally_pile.mispl) | Filtres `CATCH ... WHEN`, `FINALLY` sur retour/erreur/boucle, champs `Line`/`Function`/`Stack` |
| [`20_os_crypto_regex.mispl`](20_os_crypto_regex.mispl) | OS (`GetEnv`, `SetEnv`, `Args`, `Sleep`, `MonotonicMs`), crypto (`Sha256`, `HmacSha256`, `RandomBytes`, `UuidV4`) et regex POSIX (`RegexMatch`, `RegexFind`, `RegexFindAll`, `RegexReplace`) |
| [`21_modules_dynamiques.mispl`](21_modules_dynamiques.mispl) | Chargement dynamique de module natif C (`LoadModule`, `LoadedModules`, `ModuleLastError`) avec [`modules/demo_module.c`](modules/demo_module.c) |

## Sorties attendues

### 01_hello

```text
Bonjour depuis MISPL compile vers LLVM IR !
42
```

### 02_factorielle

```text
Factorielle de 10 = 3628800
3628800
```

### 03_chaines

```text
Longueur brute = 21
Trim = [Laboratoire MISPL]
Majuscules = MISPL
Minuscules = mispl
SubStr = onjo
Index de 'jour' = 4
Remplacement = 2026-01-01
Nombre d'entrees = 4
Entree n°2 = Ordre
Position de 'Ordre' = 2
Suppression = a,c,d
Caractere 65 = A
```

### 04_controle_logique

```text
1 petit normal cycle=1 [---]
2 petit normal cycle=2 [---]
3 petit repere cycle=0 [triplet]
4 petit normal cycle=1 [---]
5 moyen normal cycle=2 [---]
6 moyen normal cycle=0 [triplet]
7 moyen repere cycle=1 [---]
8 moyen normal cycle=2 [---]
9 grand normal cycle=0 [triplet]
10 grand normal cycle=1 [---]
11 grand repere cycle=2 [---]
12 grand normal cycle=0 [triplet]
Logique OK
```

### 05_contexte

Cet exemple dépend de valeurs de contexte injectées à l'exécution :

```bash
./misplc -r samples/05_contexte.mispl \
  --ctx Id=42 \
  --ctx Order.Issuer=LABO_X \
  --ctx Issuer.Ward=CARDIO \
  --ctx 'Issuer.IsGroupMember(P1)=Membre'
```

```text
Id=42
Issuer=LABO_X
Ward=CARDIO
Priorite=High
Counter=15
Groupe=Membre
```

### 06_retour_expression

```text
7
```

### 07_exemple_complet

Exemple complexe nécessitant le contexte injecté :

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

La sortie attendue et l'explication détaillée figurent dans la section 10.5 de
[`GUIDE_UTILISATEUR_MISPL.md`](../GUIDE_UTILISATEUR_MISPL.md).

### 08_math_fichiers_formatage

Ce script crée puis supprime deux fichiers temporaires (`mispl_sample_08_tmp.txt`
et `mispl_sample_08_copy.txt`) dans le répertoire courant. Sortie attendue :

```text
=== Calculs mathematiques ===
sqrt(2)        = 1.414214
pi / e         = 3.141593 / 2.718282
sin(30 deg)    = 0.500000
exp(1) / ln(e) = 2.718282 / 1.000000
2^10 / 17 mod 5 = 1024 / 2
min / max      = 1 / 7
arrondi        = 3.14
domaine invalide -> ? : TRUE
====================================================
+--------------------------------------------------+
| MISPL : math, fichiers et mise en page           |
+--------------------------------------------------+
=== Mise en page ===
=================Titre==================
Gauche..............
..............Droite
centre=[---MISPL---]
decoupe=[un texte assez long
a decouper en lignes]
nombre=1234.50
=== Fichiers ===
ecriture = TRUE
ajout    = TRUE
taille   = 17
contenu  = [alpha | beta | gamma]
ligne 1  = alpha
ligne 2  = beta
ferme    = TRUE
copie    = TRUE
nom      = mispl_sample_08_tmp.txt / .txt
supprime = TRUE / TRUE
existe   = FALSE
```

### 09_fonctions_collections_erreurs

```text
Factorielle(6) = 720
Tableau trie = 1, 2, 4, 5, 9
Somme = 21
Indice de 9 = 4
Patient = Martin, 42 ans, Lille
Cles = Nom, Age, Ville
Erreur capturee [E_AGE] : age negatif
Age valide = 30
```

### 10 à 16 — Cas unitaires

Les exemples `10_` à `16_` utilisent une fonction `Verif(nom, obtenu, attendu)`
qui affiche `[OK] nom` lorsque les deux valeurs sont égales et
`[KO] nom | attendu=[...] | obtenu=[...]` sinon. Une exécution correcte ne
produit donc aucune ligne `[KO]`.

Ils sont exécutables depuis la racine du projet avec `./misplc -r samples/<fichier>.mispl`.
Les exemples 11 et 12 créent des fichiers ou répertoires temporaires préfixés
par `mispl_sample_11_` et `mispl_sample_12_` dans le répertoire courant, puis
les suppriment à la fin de leur exécution.

#### 10_fonctions_utilisateur

```text
[OK] parametres et retour
[OK] nom de fonction insensible a la casse
[OK] recursion factorielle
[OK] recursion fibonacci
[OK] recursion croisee pair
[OK] recursion croisee impair
[OK] portee locale valeur
[OK] portee locale isolee du script
[OK] retour implicite inconnu
[OK] argument manquant inconnu
[OK] arguments supplementaires ignores
[OK] tableau passe par reference
[OK] tableau modifie chez l'appelant
```

#### 11_fichiers_lecture_ecriture

```text
=== Ecriture et lecture completes ===
[OK] ecriture complete
[OK] fichier cree
[OK] taille apres ecriture
[OK] lecture complete
[OK] ajout en fin
[OK] taille apres ajout
[OK] lecture apres ajout
=== Descripteur en lecture ===
[OK] type du descripteur
[OK] premiere ligne
[OK] position apres ligne 1
[OK] pas encore en fin
[OK] deuxieme ligne
[OK] troisieme ligne
[OK] fin de fichier atteinte
[OK] lecture apres fin inconnue
[OK] retour au debut
[OK] relecture premiere ligne
[OK] deplacement absolu
[OK] lecture apres seek
[OK] flush descripteur
[OK] fermeture
[OK] fermeture deja fermee
=== Descripteur en ecriture ===
[OK] ecriture sans saut
[OK] ecriture avec saut
[OK] flush ecriture
[OK] fermeture ecriture
[OK] contenu du second fichier
=== Lecture binaire et fermeture globale ===
[OK] FileRead complet
[OK] ouverture multiple
[OK] FileCloseAll
[OK] descripteur ferme par FileCloseAll
=== Erreurs de lecture ===
[OK] lecture fichier absent inconnue
[OK] erreur fichier renseignee
[OK] lecture dossier absent inconnue
=== Nettoyage ===
[OK] suppression fichier 1
[OK] suppression fichier 2
[OK] fichier 1 supprime
[OK] fichier 2 supprime
```

#### 12_fichiers_repertoires

```text
=== Repertoires ===
[OK] creation repertoire
[OK] repertoire existe
[OK] repertoire n'est pas un fichier
[OK] repertoire deja existant refuse
[OK] creation arborescence profonde
[OK] niveau profond existe
=== Fichiers : copie, renommage, deplacement ===
[OK] ecriture du fichier source
[OK] taille du fichier source
[OK] copie du fichier
[OK] contenu de la copie
[OK] copie visible
[OK] renommage de la copie
[OK] copie absente apres renommage
[OK] source toujours presente
[OK] deplacement du fichier
[OK] ancien chemin absent
[OK] nouveau chemin present
=== Listage de repertoire ===
[OK] liste triee
[OK] liste avec separateur personnalise
[OK] liste dossier absent inconnue
=== Chemins ===
[OK] nom du fichier
[OK] extension du fichier
[OK] dossier du fichier
[OK] fichier sans extension
[OK] nom apres jointure
[OK] dossier apres jointure
=== Suppression ===
[OK] suppression fichier source
[OK] seconde suppression refusee
[OK] suppression fichier renomme
[OK] ecriture fichier bloquant
[OK] rmdir refuse dossier non vide
[OK] suppression fichier bloquant
[OK] suppression niveau profond
[OK] suppression sous-dossier
[OK] suppression repertoire principal
[OK] repertoire principal supprime
```

#### 13_tableaux

```text
=== Creation et acces ===
[OK] type tableau
[OK] taille initiale
[OK] propriete Length
[OK] lecture index 0
[OK] lecture index negatif
[OK] index hors limites inconnu
[OK] affectation par index
[OK] extension automatique taille
[OK] extension automatique valeur
[OK] trou rempli par inconnu
[OK] IsArray vrai
[OK] IsDict faux
[OK] constructeur vide
[OK] constructeur variadique
[OK] alias ArrayNew
=== Fonctions Array* ===
[OK] ArrayPush multiple
[OK] contenu apres ArrayPush
[OK] ArrayPop
[OK] taille apres ArrayPop
[OK] ArrayInsert au milieu
[OK] contenu apres ArrayInsert
[OK] ArraySet
[OK] ArrayGet
[OK] ArrayRemoveAt valeur
[OK] contenu apres ArrayRemoveAt
[OK] ArrayRemove present
[OK] ArrayRemove absent
[OK] contenu apres ArrayRemove
[OK] ArrayContains vrai
[OK] ArrayContains faux
[OK] ArrayIndexOf present
[OK] ArrayIndexOf absent
[OK] ArraySlice positif
[OK] ArraySlice negatif
[OK] ArrayReverse
[OK] copie independante
[OK] ArraySort croissant
[OK] ArraySort decroissant
[OK] ArrayJoin separateur
=== Decoupage et nettoyage ===
[OK] ArrayFromText taille
[OK] ArrayFromText contenu
[OK] Split alias
[OK] ArrayClear
[OK] taille apres ArrayClear
[OK] ArrayPop sur tableau vide
[OK] ArrayPush apres vidage
[OK] contenu apres vidage
=== Tableaux imbriques ===
[OK] lecture imbriquee
[OK] affectation imbriquee
```

#### 14_dictionnaires

```text
=== Creation et acces ===
[OK] type dictionnaire
[OK] lecture par cle
[OK] lecture par membre
[OK] lecture valeur numerique
[OK] cle absente inconnue
[OK] membre absent inconnu
[OK] IsDict vrai
[OK] IsArray faux
[OK] affectation par cle
[OK] ajout par membre
[OK] taille apres ajout
[OK] cle conservee apres mise a jour
=== Fonctions Dict* ===
[OK] DictHas present
[OK] DictContains absent
[OK] DictGet avec defaut
[OK] DictGet absent sans defaut
[OK] DictSet
[OK] DictSet relu
[OK] DictKeys ordre insertion
[OK] DictValues ordre insertion
[OK] type de DictKeys
[OK] DictSize
[OK] DictRemove present
[OK] DictRemove absent
[OK] DictHas apres suppression
[OK] taille apres suppression
=== Constructeurs ===
[OK] constructeur cles
[OK] constructeur valeur
[OK] alias Map
[OK] alias NewDict
[OK] DictClear
[OK] taille apres DictClear
[OK] DictClear vide
=== Collections imbriquees ===
[OK] tableau dans dictionnaire
[OK] affectation tableau imbrique
[OK] dictionnaire imbrique
[OK] ajout dictionnaire imbrique
[OK] cle finale Ville
```

#### 15_fonctions_natives

```text
=== Texte ===
[OK] Len chaine
[OK] Trim
[OK] Upper
[OK] Lower
[OK] SubStr avec longueur
[OK] SubStr jusqu'a la fin
[OK] Index trouve
[OK] Index absent
[OK] Replace
[OK] Chr
[OK] IfKnownString inconnu
[OK] IfKnownString connu
=== Conversions et types ===
[OK] StringToInteger
[OK] StringToInteger invalide
[OK] StringToFractional
[OK] IntegerToString
[OK] FractionalToString
[OK] ToString entier
[OK] ToString booleen
[OK] TypeOf entier
[OK] TypeOf fraction
[OK] TypeOf logique
[OK] TypeOf chaine
[OK] TypeOf inconnu
=== Listes dans une chaine ===
[OK] NumEntries
[OK] NumEntries vide
[OK] Entry
[OK] Entry separateur
[OK] Entry hors limites
[OK] Lookup present
[OK] Lookup absent
[OK] RemoveEntry plage
[OK] RemoveEntry defaut
=== Mathematiques ===
[OK] Abs entier
[OK] Abs fraction
[OK] Sign negatif
[OK] Sign zero
[OK] Sign positif
[OK] Min variadique
[OK] Max variadique
[OK] Clamp
[OK] Sqrt
[OK] Cbrt
[OK] Pow
[OK] Round entier
[OK] Round decimales
[OK] Floor
[OK] Ceil
[OK] Trunc negatif
[OK] Mod positif
[OK] Mod negatif
[OK] Gcd
[OK] Lcm
[OK] Factorial
[OK] Hypot
[OK] Degrees
[OK] IsFinite vrai
[OK] Sqrt domaine invalide
[OK] Log domaine invalide
[OK] Mod division par zero
=== Mise en page ===
[OK] PadLeft
[OK] PadRight
[OK] Center
[OK] Repeat
[OK] Rule
[OK] FormatNumber defaut
```

#### 16_erreurs_explicites

```text
=== THROW et Error ===
[OK] THROW chaine message
[OK] THROW chaine code
[OK] THROW chaine type
[OK] Error message
[OK] Error code
[OK] Error type
[OK] ErrorMessage
[OK] ErrorCode
[OK] ErrorType
=== Assert ===
[OK] Assert code
[OK] Assert type
[OK] Assert message
[OK] Assert vrai
=== Dictionnaire d'erreur ===
[OK] dict message
[OK] dict code
[OK] dict type
[OK] dict value
=== Propagation entre fonctions ===
[OK] propagation message
[OK] propagation code
[OK] throw dict fonction code
[OK] throw dict fonction type
[OK] throw dict fonction valeur
[OK] appel valide sans erreur
=== TRY imbriques et relance ===
[OK] catch interne message
[OK] relance code conserve
[OK] relance message conserve
[OK] catch sans variable
=== Etat d'erreur apres capture ===
[OK] HasError faux apres catch
[OK] ClearError
[OK] ErrorInfo dernier message
[OK] ErrorInfo dernier code
```

#### 17_types_avances

```text
=== NULL ===
[OK] type NULL
[OK] IsNull(NULL)
[OK] IsNull(?)
[OK] NULL imprime
=== DECIMAL ===
[OK] addition exacte 0.1+0.2
[OK] echelle conservee
[OK] DecimalScale
[OK] DecimalRound
[OK] DecimalAbs
[OK] TypeOf decimal
=== DATE / DATETIME ===
[OK] Date ISO
[OK] DateTime ISO
[OK] DateAdd annee bissextile
[OK] DateDiff jours
[OK] DatePart annee
[OK] DatePart heure
=== BINARY ===
[OK] TypeOf binaire
[OK] ByteLen
[OK] BytesText
[OK] BytesBase64
[OK] BytesHex
[OK] Base64 aller-retour
[OK] Hex aller-retour
[OK] BytesGet
[OK] ByteLen slice
=== JSON ===
[OK] JSON texte
[OK] JSON tableau
[OK] JSON bool
[OK] JSON null
[OK] JSONStringify
=== Termine ===
```

#### 18_boucles_foreach_lambdas

```text
=== FOREACH tableaux ===
[OK] somme
[OK] index + valeur
=== FOREACH dictionnaires ===
[OK] cles/valeurs en ordre d'insertion
=== FOREACH texte et binaire ===
[OK] caracteres
[OK] octets
=== BREAK et CONTINUE ===
[OK] controle de boucle
=== Lambdas et closures ===
[OK] closure parametre
[OK] Apply
[OK] compteur 1
[OK] compteur 2
[OK] compteur 3
[OK] appel immediat
=== Callbacks de tableaux ===
[OK] ArrayMap
[OK] ArrayFilter
[OK] ArrayReduce
=== Capture de variable de boucle ===
[OK] closure partagee
=== Termine ===
```

#### 19_erreurs_finally_pile

Les numéros de ligne de `Stack[...]` dépendent de la présentation exacte du
source ; les noms de fonction et la structure de la pile sont stables.

```text
=== CATCH ... WHEN ===
[OK] filtre de code
=== FINALLY normal ===
[OK] execute une fois
=== FINALLY sur RETURN ===
FIN:5
[OK] retour positif
FIN:-4
[OK] retour negatif
=== FINALLY sur erreur ===
[OK] ordre erreur
=== FINALLY sur BREAK/CONTINUE ===
[OK] trace boucle
=== Pile et localisation ===
[OK] code erreur
[OK] fonction
[OK] pile non vide
Stack[0]=main:91
Stack[1]=Risque:16
=== Termine ===
```

#### 20_os_crypto_regex

```text
[OK] GetEnv defaut
[OK] SetEnv
[OK] GetEnv relu
Arguments CLI recus : 0
[OK] MonotonicMs >= 10ms
[OK] Sha256 vide
[OK] Sha256 abc
[OK] HmacSha256
[OK] RandomBytes longueur
UUID genere : <uuid-v4>
[OK] UUID uniques
[OK] RegexMatch
[OK] RegexMatch insensible
[OK] RegexFind groupe
[OK] RegexReplace
[OK] RegexFindAll
```

#### 21_modules_dynamiques

Compiler le module de démonstration sous Linux :

```bash
clang -shared -fPIC -std=c11 -Isrc/main/resources/runtime \
      samples/modules/demo_module.c -o /tmp/libdemo_module.so
./misplc -r samples/21_modules_dynamiques.mispl --run-arg /tmp/libdemo_module.so
```

Sortie attendue lorsque la bibliothèque est présente :

```text
[OK] Module charge : /tmp/libdemo_module.so (ABI v1)
Modules actifs : /tmp/libdemo_module.so
DemoGreet => Bonjour MISPL depuis un module dynamique !
DemoAdd(19, 23) => 42
```

Sans la bibliothèque, le script vérifie proprement le diagnostic renvoyé par `ModuleLastError()`.

## Remarque sur les valeurs retournées

Le runtime C imprime automatiquement la valeur renvoyée par `RETURN` :

- entier → nombre ;
- fraction → décimal (`%.15g`) ;
- booléen → `TRUE`/`FALSE` ;
- chaîne/objet → texte ;
- `?` (inconnu) ou `RETURN;` ou absence de `RETURN` → aucune ligne.

Les appels `Message(...)` affichent leurs propres lignes indépendamment de la
valeur de retour.

---

## Licence

TONDEUR, Hervé, copyleft (c) 2027

Ce projet est distribué sous licence **Apache License, Version 2.0**.
Voir le fichier [LICENSE](../LICENSE) pour le texte complet de la licence.

Vous ne pouvez utiliser ce fichier que conformément aux termes de la licence :
<http://www.apache.org/licenses/LICENSE-2.0>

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

## Remarque sur les valeurs retournées

Le runtime C imprime automatiquement la valeur renvoyée par `RETURN` :

- entier → nombre ;
- fraction → décimal (`%.15g`) ;
- booléen → `TRUE`/`FALSE` ;
- chaîne/objet → texte ;
- `?` (inconnu) ou `RETURN;` ou absence de `RETURN` → aucune ligne.

Les appels `Message(...)` affichent leurs propres lignes indépendamment de la
valeur de retour.

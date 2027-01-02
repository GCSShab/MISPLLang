/**
 * TONDEUR, Hervé, copyleft (c) 2027
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 * @author TONDEUR, Hervé
 */

package fr.mispl.compiler.ir;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * Constructeur de texte LLVM IR pour l'unique fonction {@code @mispl_main}.
 *
 * <p>Le modèle retenu est entièrement dynamique : chaque variable MISPL est
 * une {@code alloca ptr} (pointeur opaque vers une {@code MisplValue} du
 * runtime C), et chaque expression produit une valeur SSA de type {@code ptr}
 * (ou {@code i32}/{@code i1} pour les tests de vérité).</p>
 *
 * <p>Les allocations de variables et de tableaux d'arguments sont toutes
 * regroupées dans le bloc d'entrée (domination garantie, sémantique à portée
 * fonction), tandis que les instructions restantes sont émises dans des blocs
 * de base structurés par les structures de contrôle.</p>
 */
public final class IrBuilder {

    /** Un bloc de base LLVM. */
    public static final class Block {
        public final String label;
        public final List<String> instructions = new ArrayList<>();
        public boolean terminated = false;

        Block(String label) {
            this.label = label;
        }
    }

    /** Pool de chaînes globales partagé par toutes les fonctions du module. */
    public static final class StringPool {
        private final Map<String, String> globals = new LinkedHashMap<>();
        private final Map<String, String> definitions = new LinkedHashMap<>();
        private int seq = 0;
    }

    private final String sourceName;
    private final String targetTriple;
    private final String functionName;
    private final List<String> parameterNames;
    private final StringPool stringPool;

    private final List<Block> blocks = new ArrayList<>();
    private final Block entry;
    private Block current;

    /** Instructions d'allocation remontées en tête du bloc d'entrée. */
    private final List<String> entryAllocas = new ArrayList<>();
    /** Initialisations (paramètres ou valeur inconnue), après les allocas. */
    private final List<String> entryInitializers = new ArrayList<>();

    private int tempSeq = 0;
    private int labelSeq = 0;

    /** Nom LLVM de l'alloca de chaque variable MISPL (clé en majuscules). */
    private final Map<String, String> variableAllocas = new LinkedHashMap<>();
    /** Variables capturées par une lambda : leur alloca pointe vers une boîte mutable. */
    private final Set<String> boxedVariables = new LinkedHashSet<>();

    public IrBuilder(String sourceName, String targetTriple) {
        this(sourceName, targetTriple, RuntimeContract.ENTRY_FUNCTION,
                List.of(), new StringPool());
    }

    public IrBuilder(String sourceName, String targetTriple, String functionName,
                     List<String> parameterNames, StringPool stringPool) {
        this.sourceName = sourceName == null ? "mispl-script" : sourceName;
        this.targetTriple = targetTriple == null ? "" : targetTriple;
        this.functionName = functionName == null ? RuntimeContract.ENTRY_FUNCTION : functionName;
        this.parameterNames = parameterNames == null ? List.of() : List.copyOf(parameterNames);
        this.stringPool = stringPool == null ? new StringPool() : stringPool;
        this.entry = new Block("entry");
        this.blocks.add(entry);
        this.current = entry;
    }

    // ------------------------------------------------------------------
    // Nommage
    // ------------------------------------------------------------------

    /** Nouveau nom de valeur SSA unique, de la forme {@code %t7}. */
    public String freshTemp() {
        return "%t" + (tempSeq++);
    }

    private Block newBlock() {
        Block b = new Block("L" + (labelSeq++));
        blocks.add(b);
        return b;
    }

    /** Crée un nouveau bloc et le place comme bloc courant. */
    public Block createAndPositionBlock() {
        Block b = newBlock();
        this.current = b;
        return b;
    }

    /** Crée un bloc (sans le sélectionner) et le retourne. */
    public Block createBlock() {
        return newBlock();
    }

    public void position(Block b) {
        this.current = b;
    }

    public Block currentBlock() {
        return current;
    }

    public boolean isTerminated() {
        return current.terminated;
    }

    /**
     * Garantit que le bloc courant accepte une instruction. Si le bloc
     * précédent vient d'être terminé (RETURN, branche), ouvre un bloc
     * continuation (potentiellement inatteignable) pour conserver un IR
     * valide pour les instructions suivantes.
     */
    public void ensureOpen() {
        if (current.terminated) {
            createAndPositionBlock();
        }
    }

    // ------------------------------------------------------------------
    // Émission d'instructions
    // ------------------------------------------------------------------

    /** Émet une instruction (sans indentation) dans le bloc courant. */
    public void emit(String instruction) {
        if (current.terminated) {
            throw new IllegalStateException(
                    "Tentative d'émission après un terminateur dans le bloc " + current.label
                            + " : " + instruction);
        }
        current.instructions.add(instruction);
    }

    /** Émet un appel runtime et retourne le nom de la valeur résultat. */
    public String call(String returnType, String function, List<String> arguments) {
        String result = freshTemp();
        StringBuilder sb = new StringBuilder();
        sb.append(result).append(" = call ").append(returnType)
                .append(" @").append(function).append('(');
        for (int i = 0; i < arguments.size(); i++) {
            if (i > 0) {
                sb.append(", ");
            }
            sb.append(arguments.get(i));
        }
        sb.append(')');
        emit(sb.toString());
        return result;
    }

    /** Appel runtime retournant un pointeur {@code ptr}. */
    public String callPtr(String function, List<String> arguments) {
        return call("ptr", function, arguments);
    }

    /** Appel runtime retournant un entier {@code i32}. */
    public String callI32(String function, List<String> arguments) {
        return call("i32", function, arguments);
    }

    /** Appel runtime retournant un entier {@code i64}. */
    public String callI64(String function, List<String> arguments) {
        return call("i64", function, arguments);
    }

    /** Appel runtime sans valeur de retour. */
    public void callVoid(String function, List<String> arguments) {
        StringBuilder sb = new StringBuilder();
        sb.append("call void @").append(function).append('(');
        for (int i = 0; i < arguments.size(); i++) {
            if (i > 0) {
                sb.append(", ");
            }
            sb.append(arguments.get(i));
        }
        sb.append(')');
        emit(sb.toString());
    }

    /** {@code %b = icmp ne i32 %c, 0} et retourne le nom du i1 résultat. */
    public String i1NonZero(String i32Value) {
        String b = freshTemp();
        emit(b + " = icmp ne i32 " + i32Value + ", 0");
        return b;
    }

    public String i64Add(String left, String right) {
        String b = freshTemp();
        emit(b + " = add i64 " + left + ", " + right);
        return b;
    }

    public String i64Lt(String left, String right) {
        String b = freshTemp();
        emit(b + " = icmp slt i64 " + left + ", " + right);
        return b;
    }

    public String allocateI64Storage(String initialValue) {
        String ref = freshTemp();
        entryAllocas.add(ref + " = alloca i64");
        if (initialValue != null) {
            entryInitializers.add("store i64 " + initialValue + ", ptr " + ref);
        }
        return ref;
    }

    public String loadI64(String ref) {
        String value = freshTemp();
        emit(value + " = load i64, ptr " + ref);
        return value;
    }

    public void storeI64(String ref, String value) {
        emit("store i64 " + value + ", ptr " + ref);
    }

    public String allocatePtrStorage() {
        String ref = freshTemp();
        entryAllocas.add(ref + " = alloca ptr");
        return ref;
    }

    public String loadTempPtr(String ref) {
        String value = freshTemp();
        emit(value + " = load ptr, ptr " + ref);
        return value;
    }

    public void storeTempPtr(String ref, String value) {
        emit("store ptr " + value + ", ptr " + ref);
    }

    /** Branchement inconditionnel. */
    public void branch(Block target) {
        emit("br label %" + target.label);
        current.terminated = true;
    }

    /** Branchement conditionnel sur une valeur i1. */
    public void condBranch(String i1Condition, Block thenBlock, Block elseBlock) {
        emit("br i1 " + i1Condition + ", label %" + thenBlock.label
                + ", label %" + elseBlock.label);
        current.terminated = true;
    }

    /** Retour de fonction avec une valeur ptr. */
    public void returnPtr(String ptrValue) {
        emit("ret ptr " + ptrValue);
        current.terminated = true;
    }

    /** Émet un phi ptr : {@code %r = phi ptr [v1, B1], [v2, B2]}. */
    public String phiPtr(List<String> values, List<Block> predecessors) {
        if (values.size() != predecessors.size() || values.isEmpty()) {
            throw new IllegalArgumentException("phiPtr requiert des listes de même taille non vides");
        }
        String result = freshTemp();
        StringBuilder sb = new StringBuilder();
        sb.append(result).append(" = phi ptr ");
        for (int i = 0; i < values.size(); i++) {
            if (i > 0) {
                sb.append(", ");
            }
            sb.append('[').append(values.get(i)).append(", %").append(predecessors.get(i).label).append(']');
        }
        emit(sb.toString());
        return result;
    }

    // ------------------------------------------------------------------
    // Chaînes globales
    // ------------------------------------------------------------------

    /**
     * Intern une chaîne Java comme constante globale LLVM et retourne sa
     * référence (ex. {@code @.mispl.str.3}).
     */
    public String internString(String value) {
        String existing = stringPool.globals.get(value);
        if (existing != null) {
            return existing;
        }
        String name = "@.mispl.str." + (stringPool.seq++);
        int len = LlvmStrings.llvmByteLength(value);
        String escaped = LlvmStrings.toLlvmEscaped(value);
        String definition = name + " = private unnamed_addr constant [" + len + " x i8] c\""
                + escaped + "\"";
        stringPool.globals.put(value, name);
        stringPool.definitions.put(name, definition);
        return name;
    }

    // ------------------------------------------------------------------
    // Variables MISPL (portée fonction, typage dynamique)
    // ------------------------------------------------------------------

    private static String normalize(String misplIdentifier) {
        return misplIdentifier.toUpperCase(java.util.Locale.ROOT);
    }

    /** Marque une variable comme capturée (stockée dans une boîte mutable). */
    public void markVariableBoxed(String misplIdentifier) {
        boxedVariables.add(normalize(misplIdentifier));
    }

    public boolean isVariableBoxed(String misplIdentifier) {
        return boxedVariables.contains(normalize(misplIdentifier));
    }

    /**
     * Déclare (si nécessaire) la variable MISPL et retourne la référence de
     * son alloca LLVM. La variable est initialisée à la valeur {@code ?}
     * (inconnue) du runtime, ou à une boîte mutable si elle est capturée.
     */
    public String declareVariable(String misplIdentifier) {
        String key = normalize(misplIdentifier);
        String ref = variableAllocas.get(key);
        if (ref != null) {
            return ref;
        }
        ref = freshTemp();
        variableAllocas.put(key, ref);
        entryAllocas.add(ref + " = alloca ptr");
        String unknown = freshTemp();
        entryInitializers.add(unknown + " = call ptr @" + RuntimeContract.UNKNOWN + "()");
        if (boxedVariables.contains(key)) {
            String box = freshTemp();
            entryInitializers.add(box + " = call ptr @" + RuntimeContract.BOX_NEW
                    + "(ptr " + unknown + ")");
            entryInitializers.add("store ptr " + box + ", ptr " + ref);
        } else {
            entryInitializers.add("store ptr " + unknown + ", ptr " + ref);
        }
        return ref;
    }

    /**
     * Déclare un paramètre de fonction MISPL : son alloca est initialisé avec
     * la valeur SSA reçue en argument.
     */
    public String declareParameter(String misplIdentifier, String llvmArgRef) {
        String key = normalize(misplIdentifier);
        String existing = variableAllocas.get(key);
        if (existing != null) {
            return existing;
        }
        String ref = freshTemp();
        variableAllocas.put(key, ref);
        entryAllocas.add(ref + " = alloca ptr");
        if (boxedVariables.contains(key)) {
            String box = freshTemp();
            entryInitializers.add(box + " = call ptr @" + RuntimeContract.BOX_NEW
                    + "(ptr " + llvmArgRef + ")");
            entryInitializers.add("store ptr " + box + ", ptr " + ref);
        } else {
            entryInitializers.add("store ptr " + llvmArgRef + ", ptr " + ref);
        }
        return ref;
    }

    /** Charge le contenu brut de l'alloca (sans déballer une boîte). */
    public String loadRawVariable(String misplIdentifier) {
        String ref = declareVariable(misplIdentifier);
        String value = freshTemp();
        emit(value + " = load ptr, ptr " + ref);
        return value;
    }

    /** Stocke une valeur ptr dans la variable MISPL (la déclare au besoin). */
    public void storeVariable(String misplIdentifier, String valuePtr) {
        String key = normalize(misplIdentifier);
        if (boxedVariables.contains(key)) {
            String box = loadRawVariable(misplIdentifier);
            callPtr(RuntimeContract.BOX_SET, List.of("ptr " + box, "ptr " + valuePtr));
            return;
        }
        String ref = declareVariable(misplIdentifier);
        emit("store ptr " + valuePtr + ", ptr " + ref);
    }

    /** Charge la valeur ptr d'une variable MISPL (la déclare au besoin). */
    public String loadVariable(String misplIdentifier) {
        String key = normalize(misplIdentifier);
        if (boxedVariables.contains(key)) {
            String box = loadRawVariable(misplIdentifier);
            return callPtr(RuntimeContract.BOX_GET, List.of("ptr " + box));
        }
        String ref = declareVariable(misplIdentifier);
        String value = freshTemp();
        emit(value + " = load ptr, ptr " + ref);
        return value;
    }

    // ------------------------------------------------------------------
    // Tableaux d'arguments (MisplValue**)
    // ------------------------------------------------------------------

    /**
     * Alloue un tableau {@code [n x ptr]} dans le bloc d'entrée et écrit les
     * valeurs d'arguments à l'emplacement courant. Retourne la référence ptr
     * du tableau (ou {@code null} littéral LLVM si n=0).
     */
    public String buildArgumentArray(List<String> argumentValues) {
        int n = argumentValues.size();
        if (n == 0) {
            return "null";
        }
        String array = freshTemp();
        entryAllocas.add(array + " = alloca [" + n + " x ptr]");
        for (int i = 0; i < n; i++) {
            String gep = freshTemp();
            emit(gep + " = getelementptr inbounds [" + n + " x ptr], ptr " + array
                    + ", i64 0, i64 " + i);
            emit("store ptr " + argumentValues.get(i) + ", ptr " + gep);
        }
        return array;
    }

    // ------------------------------------------------------------------
    // Finalisation / rendu
    // ------------------------------------------------------------------

    /** Termine la fonction (retour inconnu par défaut) si besoin. */
    public void finishFunction() {
        if (!current.terminated) {
            String unknown = callPtr(RuntimeContract.UNKNOWN, List.of());
            returnPtr(unknown);
        }
    }

    /** Construit le module LLVM IR complet pour cette unique fonction. */
    public String render() {
        return renderModule(sourceName, targetTriple, stringPool, List.of(this));
    }

    /** Construit le module complet (déclarations, chaînes globales, fonctions). */
    public static String renderModule(String sourceName, String targetTriple,
                                      StringPool pool, List<IrBuilder> functions) {
        String safeSource = sourceName == null ? "mispl-script" : sourceName;
        String safeTriple = targetTriple == null ? "" : targetTriple;
        StringPool stringPool = pool == null ? new StringPool() : pool;
        StringBuilder out = new StringBuilder(16 * 1024);

        out.append("; ============================================================================\n");
        out.append("; MISPLLang compiler - LLVM IR genere automatiquement\n");
        out.append("; Tondeur Herve Copyright(c) 2027\n");
        out.append("; Source : ").append(safeComment(safeSource)).append('\n');
        out.append("; Modele : valeurs dynamiques MisplValue* (opaque ptr), runtime C associe\n");
        out.append("; ============================================================================\n");
        out.append("source_filename = \"").append(escapeSourceName(safeSource)).append("\"\n");
        if (!safeTriple.isEmpty()) {
            out.append("target triple = \"").append(safeTriple).append("\"\n");
        }
        out.append('\n');

        for (String decl : RuntimeContract.declarations()) {
            out.append(decl).append('\n');
        }
        out.append('\n');

        for (String name : stringPool.globals.values()) {
            out.append(stringPool.definitions.get(name)).append('\n');
        }
        if (!stringPool.globals.isEmpty()) {
            out.append('\n');
        }

        for (IrBuilder function : functions) {
            if (function != null) {
                out.append(function.renderFunction());
            }
        }
        return out.toString();
    }

    private String renderFunction() {
        StringBuilder out = new StringBuilder(8 * 1024);
        out.append("define ptr @").append(functionName).append('(');
        for (int i = 0; i < parameterNames.size(); i++) {
            if (i > 0) out.append(", ");
            out.append("ptr %").append(parameterNames.get(i));
        }
        out.append(") {\n");

        // Bloc d'entrée : allocas + initialisations + instructions propres.
        out.append(entry.label).append(":\n");
        for (String a : entryAllocas) {
            out.append("  ").append(a).append('\n');
        }
        for (String init : entryInitializers) {
            out.append("  ").append(init).append('\n');
        }
        renderBlockInstructions(out, entry);

        for (Block b : blocks) {
            if (b == entry) {
                continue;
            }
            out.append(b.label).append(":\n");
            renderBlockInstructions(out, b);
        }

        out.append("}\n");
        return out.toString();
    }

    private void renderBlockInstructions(StringBuilder out, Block b) {
        for (String insn : b.instructions) {
            out.append("  ").append(insn).append('\n');
        }
        if (!b.terminated) {
            // Sécurité : ne devrait pas arriver après finishFunction.
            out.append("  unreachable\n");
        }
    }

    private static String safeComment(String s) {
        return s.replace('\n', ' ').replace('\r', ' ');
    }

    private static String escapeSourceName(String s) {
        return s.replace("\\", "\\\\").replace("\"", "\\\"");
    }
}

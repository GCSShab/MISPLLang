package fr.mispl.compiler.ir;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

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

    private final String sourceName;
    private final String targetTriple;

    /** Globales chaînes, dans l'ordre de première rencontre, dédupliquées. */
    private final Map<String, String> stringGlobals = new LinkedHashMap<>();
    private int stringSeq = 0;

    private final List<Block> blocks = new ArrayList<>();
    private final Block entry;
    private Block current;

    /** Instructions d'allocation remontées en tête du bloc d'entrée. */
    private final List<String> entryAllocas = new ArrayList<>();
    /** Initialisations (valeur inconnue) des variables, après les allocas. */
    private final List<String> entryInitializers = new ArrayList<>();

    private int tempSeq = 0;
    private int labelSeq = 0;

    /** Nom LLVM de l'alloca de chaque variable MISPL (clé en majuscules). */
    private final Map<String, String> variableAllocas = new LinkedHashMap<>();

    public IrBuilder(String sourceName, String targetTriple) {
        this.sourceName = sourceName == null ? "mispl-script" : sourceName;
        this.targetTriple = targetTriple == null ? "" : targetTriple;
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

    /** {@code %b = icmp ne i32 %c, 0} et retourne le nom du i1 résultat. */
    public String i1NonZero(String i32Value) {
        String b = freshTemp();
        emit(b + " = icmp ne i32 " + i32Value + ", 0");
        return b;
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
        String existing = stringGlobals.get(value);
        if (existing != null) {
            return existing;
        }
        String name = "@.mispl.str." + (stringSeq++);
        int len = LlvmStrings.llvmByteLength(value);
        String escaped = LlvmStrings.toLlvmEscaped(value);
        String definition = name + " = private unnamed_addr constant [" + len + " x i8] c\""
                + escaped + "\"";
        stringGlobals.put(value, name);
        // La définition complète est mémorisée via une map parallèle à l'ordre.
        globalDefinitions.put(name, definition);
        return name;
    }

    private final Map<String, String> globalDefinitions = new LinkedHashMap<>();

    // ------------------------------------------------------------------
    // Variables MISPL (portée fonction, typage dynamique)
    // ------------------------------------------------------------------

    private static String normalize(String misplIdentifier) {
        return misplIdentifier.toUpperCase(java.util.Locale.ROOT);
    }

    /**
     * Déclare (si nécessaire) la variable MISPL et retourne la référence de
     * son alloca LLVM. La variable est initialisée à la valeur {@code ?}
     * (inconnue) du runtime.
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
        entryInitializers.add("store ptr " + unknown + ", ptr " + ref);
        return ref;
    }

    /** Stocke une valeur ptr dans la variable MISPL (la déclare au besoin). */
    public void storeVariable(String misplIdentifier, String valuePtr) {
        String ref = declareVariable(misplIdentifier);
        emit("store ptr " + valuePtr + ", ptr " + ref);
    }

    /** Charge la valeur ptr d'une variable MISPL (la déclare au besoin). */
    public String loadVariable(String misplIdentifier) {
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

    /** Construit le module LLVM IR complet sous forme de texte. */
    public String render() {
        StringBuilder out = new StringBuilder(16 * 1024);

        out.append("; ============================================================================\n");
        out.append("; MISPLLang compiler - LLVM IR genere automatiquement\n");
        out.append("; Tondeur Herve Copyright(c) 2027\n");
        out.append("; Source : ").append(safeComment(sourceName)).append('\n');
        out.append("; Modele : valeurs dynamiques MisplValue* (opaque ptr), runtime C associe\n");
        out.append("; ============================================================================\n");
        out.append("source_filename = \"").append(escapeSourceName(sourceName)).append("\"\n");
        if (!targetTriple.isEmpty()) {
            out.append("target triple = \"").append(targetTriple).append("\"\n");
        }
        out.append('\n');

        for (String decl : RuntimeContract.declarations()) {
            out.append(decl).append('\n');
        }
        out.append('\n');

        for (String name : stringGlobals.values()) {
            out.append(globalDefinitions.get(name)).append('\n');
        }
        if (!stringGlobals.isEmpty()) {
            out.append('\n');
        }

        out.append("define ptr @").append(RuntimeContract.ENTRY_FUNCTION).append("() {\n");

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

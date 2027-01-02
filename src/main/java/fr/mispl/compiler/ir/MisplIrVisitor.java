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

import fr.mispl.compiler.CompilerException;
import fr.mispl.compiler.parse.MisplParseService;
import fr.mispl.parser.MISPLBaseVisitor;
import fr.mispl.parser.MISPLParser;
import fr.mispl.parser.MISPLParser.AddSubExprContext;
import fr.mispl.parser.MISPLParser.AndExprContext;
import fr.mispl.parser.MISPLParser.ArgumentListContext;
import fr.mispl.parser.MISPLParser.ArrayLiteralExprContext;
import fr.mispl.parser.MISPLParser.AssignSuffixContext;
import fr.mispl.parser.MISPLParser.AssignableBaseContext;
import fr.mispl.parser.MISPLParser.AssignableTargetContext;
import fr.mispl.parser.MISPLParser.AssignmentStatementContext;
import fr.mispl.parser.MISPLParser.BoolLitContext;
import fr.mispl.parser.MISPLParser.BreakStatementContext;
import fr.mispl.parser.MISPLParser.CatchClauseContext;
import fr.mispl.parser.MISPLParser.ComparisonExprContext;
import fr.mispl.parser.MISPLParser.ContinueStatementContext;
import fr.mispl.parser.MISPLParser.ContextMemberExprContext;
import fr.mispl.parser.MISPLParser.DictEntryContext;
import fr.mispl.parser.MISPLParser.DictLiteralExprContext;
import fr.mispl.parser.MISPLParser.ExpressionContext;
import fr.mispl.parser.MISPLParser.ExpressionStatementContext;
import fr.mispl.parser.MISPLParser.FinallyClauseContext;
import fr.mispl.parser.MISPLParser.ForeachStatementContext;
import fr.mispl.parser.MISPLParser.FunctionCallExprContext;
import fr.mispl.parser.MISPLParser.FunctionDeclarationContext;
import fr.mispl.parser.MISPLParser.IdentifierExprContext;
import fr.mispl.parser.MISPLParser.IfExpressionContext;
import fr.mispl.parser.MISPLParser.IfStatementContext;
import fr.mispl.parser.MISPLParser.ImportStatementContext;
import fr.mispl.parser.MISPLParser.IndexExprContext;
import fr.mispl.parser.MISPLParser.InvokeExprContext;
import fr.mispl.parser.MISPLParser.LambdaExprContext;
import fr.mispl.parser.MISPLParser.LiteralExprContext;
import fr.mispl.parser.MISPLParser.MemberOrMethodExprContext;
import fr.mispl.parser.MISPLParser.MulDivExprContext;
import fr.mispl.parser.MISPLParser.NotExprContext;
import fr.mispl.parser.MISPLParser.NullLitContext;
import fr.mispl.parser.MISPLParser.NumberLitContext;
import fr.mispl.parser.MISPLParser.OrExprContext;
import fr.mispl.parser.MISPLParser.ParameterListContext;
import fr.mispl.parser.MISPLParser.ParenExprContext;
import fr.mispl.parser.MISPLParser.PrimaryExprContext;
import fr.mispl.parser.MISPLParser.ReturnStatementContext;
import fr.mispl.parser.MISPLParser.ScriptContext;
import fr.mispl.parser.MISPLParser.StatementContext;
import fr.mispl.parser.MISPLParser.StringLitContext;
import fr.mispl.parser.MISPLParser.ThrowStatementContext;
import fr.mispl.parser.MISPLParser.TryStatementContext;
import fr.mispl.parser.MISPLParser.UnaryExprContext;
import fr.mispl.parser.MISPLParser.UnknownLitContext;
import fr.mispl.parser.MISPLParser.VarDeclarationContext;
import fr.mispl.parser.MISPLParser.WhileStatementContext;
import org.antlr.v4.runtime.tree.ParseTree;
import org.antlr.v4.runtime.tree.TerminalNode;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.IdentityHashMap;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.function.Consumer;

import static fr.mispl.compiler.ir.RuntimeContract.ADD;
import static fr.mispl.compiler.ir.RuntimeContract.BOOL;
import static fr.mispl.compiler.ir.RuntimeContract.BOX_GET;
import static fr.mispl.compiler.ir.RuntimeContract.BOX_SET;
import static fr.mispl.compiler.ir.RuntimeContract.CALL_BUILTIN;
import static fr.mispl.compiler.ir.RuntimeContract.CALL_METHOD;
import static fr.mispl.compiler.ir.RuntimeContract.CALL_VALUE;
import static fr.mispl.compiler.ir.RuntimeContract.CALL_VALUE_OR_BUILTIN;
import static fr.mispl.compiler.ir.RuntimeContract.CAPTURE_ERROR;
import static fr.mispl.compiler.ir.RuntimeContract.CLOSURE_ARG;
import static fr.mispl.compiler.ir.RuntimeContract.DIV;
import static fr.mispl.compiler.ir.RuntimeContract.EQ;
import static fr.mispl.compiler.ir.RuntimeContract.ERROR_ACTIVE;
import static fr.mispl.compiler.ir.RuntimeContract.FATAL_ERROR;
import static fr.mispl.compiler.ir.RuntimeContract.FLOAT;
import static fr.mispl.compiler.ir.RuntimeContract.GC_SAFE_POINT;
import static fr.mispl.compiler.ir.RuntimeContract.FRAME_POP;
import static fr.mispl.compiler.ir.RuntimeContract.FRAME_PUSH;
import static fr.mispl.compiler.ir.RuntimeContract.GE;
import static fr.mispl.compiler.ir.RuntimeContract.GET_MEMBER;
import static fr.mispl.compiler.ir.RuntimeContract.GT;
import static fr.mispl.compiler.ir.RuntimeContract.INDEX;
import static fr.mispl.compiler.ir.RuntimeContract.INT;
import static fr.mispl.compiler.ir.RuntimeContract.IS_TRUE;
import static fr.mispl.compiler.ir.RuntimeContract.ITER_COUNT;
import static fr.mispl.compiler.ir.RuntimeContract.ITER_KEY;
import static fr.mispl.compiler.ir.RuntimeContract.ITER_VALUE;
import static fr.mispl.compiler.ir.RuntimeContract.LE;
import static fr.mispl.compiler.ir.RuntimeContract.LT;
import static fr.mispl.compiler.ir.RuntimeContract.MAKE_ARRAY;
import static fr.mispl.compiler.ir.RuntimeContract.MAKE_DICT;
import static fr.mispl.compiler.ir.RuntimeContract.MAKE_FUNCTION;
import static fr.mispl.compiler.ir.RuntimeContract.MUL;
import static fr.mispl.compiler.ir.RuntimeContract.NEQ;
import static fr.mispl.compiler.ir.RuntimeContract.NEG;
import static fr.mispl.compiler.ir.RuntimeContract.NOT;
import static fr.mispl.compiler.ir.RuntimeContract.NULL;
import static fr.mispl.compiler.ir.RuntimeContract.POS;
import static fr.mispl.compiler.ir.RuntimeContract.SET_INDEX;
import static fr.mispl.compiler.ir.RuntimeContract.SET_MEMBER;
import static fr.mispl.compiler.ir.RuntimeContract.SET_LINE;
import static fr.mispl.compiler.ir.RuntimeContract.STR;
import static fr.mispl.compiler.ir.RuntimeContract.SUB;
import static fr.mispl.compiler.ir.RuntimeContract.THROW;
import static fr.mispl.compiler.ir.RuntimeContract.UNKNOWN;

/**
 * Visiteur ANTLR qui abaisse l'arbre syntaxique MISPL en LLVM IR textuel.
 *
 * <p>Chaque méthode d'expression retourne la référence de la valeur SSA
 * (toujours un {@code ptr} vers une {@code MisplValue}, sauf les conditions
 * i1/i32 intermédiaires). Les méthodes d'instruction retournent {@code null}
 * et émettent des instructions/branches dans l'{@link IrBuilder}.</p>
 *
 * <p>Le script principal devient {@code @mispl_main}, chaque fonction
 * utilisateur devient une fonction LLVM dédiée recevant ses paramètres en
 * {@code ptr}. Les lambdas deviennent des fonctions {@code (args, env)} et
 * les variables capturées sont partagées via des boîtes mutables.</p>
 *
 * <p>Les erreurs structurées sont propagées via un drapeau du runtime : chaque
 * appel susceptible de lever une erreur est suivi d'un test qui branche vers le
 * bloc {@code CATCH} courant (ou vers le bloc de sortie d'erreur de la
 * fonction). Les clauses {@code FINALLY} sont exécutées sur tous les chemins de
 * sortie.</p>
 */
public final class MisplIrVisitor extends MISPLBaseVisitor<String> {

    private record FunctionDef(String name, String symbol, List<String> params,
                               FunctionDeclarationContext context) {
    }

    private static final class ExpandedScript {
        final List<StatementContext> statements = new ArrayList<>();
        final List<FunctionDeclarationContext> functions = new ArrayList<>();
    }

    private static final class LoopContext {
        final IrBuilder.Block breakBlock;
        final IrBuilder.Block continueBlock;
        final int depth;

        LoopContext(IrBuilder.Block breakBlock, IrBuilder.Block continueBlock, int depth) {
            this.breakBlock = breakBlock;
            this.continueBlock = continueBlock;
            this.depth = depth;
        }
    }

    private static final class FinallyContext {
        final FinallyClauseContext clause;
        final IrBuilder.Block outerHandler;
        final int loopDepth;

        FinallyContext(FinallyClauseContext clause, IrBuilder.Block outerHandler, int loopDepth) {
            this.clause = clause;
            this.outerHandler = outerHandler;
            this.loopDepth = loopDepth;
        }
    }

    private static final class Collected {
        final Set<String> explicitLocals = new LinkedHashSet<>();
        final Set<String> candidateAssigned = new LinkedHashSet<>();
        final Set<String> references = new LinkedHashSet<>();
        final List<LambdaExprContext> lambdas = new ArrayList<>();
    }

    private static final class Scope {
        final Scope parent;
        final boolean functionRoot;
        final Set<String> explicitLocals = new LinkedHashSet<>();
        final Set<String> candidateAssigned = new LinkedHashSet<>();
        final Set<String> localNames = new LinkedHashSet<>();
        final Set<String> freeNames = new LinkedHashSet<>();
        final Set<String> boxedNames = new LinkedHashSet<>();
        final Map<LambdaExprContext, Scope> children = new IdentityHashMap<>();

        Scope(Scope parent, boolean functionRoot) {
            this.parent = parent;
            this.functionRoot = functionRoot;
        }
    }

    private static final class ScopeCollector extends MISPLBaseVisitor<Void> {
        final Collected out = new Collected();

        private static String norm(String identifier) {
            return identifier.toUpperCase(Locale.ROOT);
        }

        @Override
        public Void visitIdentifierExpr(IdentifierExprContext ctx) {
            out.references.add(norm(ctx.IDENTIFIER().getText()));
            return null;
        }

        @Override
        public Void visitVarDeclaration(VarDeclarationContext ctx) {
            for (TerminalNode id : ctx.IDENTIFIER()) {
                out.explicitLocals.add(norm(id.getText()));
            }
            return null;
        }

        @Override
        public Void visitAssignmentStatement(AssignmentStatementContext ctx) {
            AssignableTargetContext target = ctx.assignableTarget();
            AssignableBaseContext base = target.assignableBase();
            if (base.IDENTIFIER() != null) {
                String name = norm(base.IDENTIFIER().getText());
                out.references.add(name);
                if (target.assignSuffix().isEmpty()) {
                    out.candidateAssigned.add(name);
                }
            } else if (base.expression() != null) {
                visit(base.expression());
            }
            for (AssignSuffixContext suffix : target.assignSuffix()) {
                if (suffix.expression() != null) {
                    visit(suffix.expression());
                }
            }
            visit(ctx.expression());
            return null;
        }

        @Override
        public Void visitForeachStatement(ForeachStatementContext ctx) {
            if (ctx.loopVariables() != null) {
                for (TerminalNode id : ctx.loopVariables().IDENTIFIER()) {
                    out.explicitLocals.add(norm(id.getText()));
                }
            }
            if (ctx.expression() != null) {
                visit(ctx.expression());
            }
            for (StatementContext st : ctx.statement()) {
                visit(st);
            }
            return null;
        }

        @Override
        public Void visitCatchClause(CatchClauseContext ctx) {
            if (ctx.IDENTIFIER() != null) {
                out.explicitLocals.add(norm(ctx.IDENTIFIER().getText()));
            }
            if (ctx.expression() != null) {
                visit(ctx.expression());
            }
            for (StatementContext st : ctx.statement()) {
                visit(st);
            }
            return null;
        }

        @Override
        public Void visitFunctionCallExpr(FunctionCallExprContext ctx) {
            if (ctx.argumentList() != null) {
                visit(ctx.argumentList());
            }
            return null;
        }

        @Override
        public Void visitMemberOrMethodExpr(MemberOrMethodExprContext ctx) {
            visit(ctx.logicExpr());
            if (ctx.argumentList() != null) {
                visit(ctx.argumentList());
            }
            return null;
        }

        @Override
        public Void visitContextMemberExpr(ContextMemberExprContext ctx) {
            if (ctx.argumentList() != null) {
                visit(ctx.argumentList());
            }
            return null;
        }

        @Override
        public Void visitLambdaExpr(LambdaExprContext ctx) {
            out.lambdas.add(ctx);
            return null;
        }
    }

    private final String sourceName;
    private final String targetTriple;
    private final Path sourcePath;
    private final IrBuilder.StringPool stringPool = new IrBuilder.StringPool();
    private final Map<String, FunctionDef> functions = new LinkedHashMap<>();
    private final Map<FunctionDeclarationContext, Scope> functionScopes = new IdentityHashMap<>();
    private final Map<LambdaExprContext, Scope> lambdaScopes = new IdentityHashMap<>();
    private final Map<LambdaExprContext, String> lambdaSymbols = new IdentityHashMap<>();
    private final List<LambdaExprContext> lambdaOrder = new ArrayList<>();

    private Scope mainScope;
    private Scope currentScope;
    private String currentEnvRef;
    private IrBuilder ir;
    private IrBuilder.Block errorHandlerBlock;
    private final List<LoopContext> loopStack = new ArrayList<>();
    private final List<FinallyContext> finallyStack = new ArrayList<>();
    private int lambdaSeq = 0;
    private Consumer<String> warningListener;

    public MisplIrVisitor(String sourceName, String targetTriple) {
        this(sourceName, targetTriple, null);
    }

    public MisplIrVisitor(String sourceName, String targetTriple, Path sourcePath) {
        this.sourceName = sourceName;
        this.targetTriple = targetTriple;
        this.sourcePath = sourcePath;
    }

    /** Enregistre un écouteur pour les avertissements de compilation. */
    public void setWarningListener(Consumer<String> warningListener) {
        this.warningListener = warningListener;
    }

    private void warn(String message) {
        if (warningListener != null) {
            warningListener.accept(message);
        }
    }

    /** Génère le module complet pour un script et retourne le texte .ll. */
    public String compile(ScriptContext script) {
        functions.clear();
        functionScopes.clear();
        lambdaScopes.clear();
        lambdaSymbols.clear();
        lambdaOrder.clear();
        lambdaSeq = 0;
        loopStack.clear();
        finallyStack.clear();
        currentScope = null;
        currentEnvRef = null;

        ExpandedScript expanded = expandRoot(script);

        // 1) Inventaire des fonctions utilisateur (indépendant de l'ordre).
        for (FunctionDeclarationContext declaration : expanded.functions) {
            String name = declaration.IDENTIFIER().getText();
            String key = name.toUpperCase(Locale.ROOT);
            if (functions.containsKey(key)) {
                throw new CompilerException("IR", "Fonction déjà définie : " + name);
            }
            List<String> params = new ArrayList<>();
            if (declaration.parameterList() != null) {
                for (TerminalNode identifier : declaration.parameterList().IDENTIFIER()) {
                    String param = identifier.getText().toUpperCase(Locale.ROOT);
                    if (params.contains(param)) {
                        throw new CompilerException("IR", "Paramètre dupliqué dans la fonction "
                                + name + " : " + identifier.getText());
                    }
                    params.add(param);
                }
            }
            String symbol = "mispl_fn_" + name.toLowerCase(Locale.ROOT);
            functions.put(key, new FunctionDef(name, symbol, params, declaration));
        }

        // 2) Analyse lexicale des variables et des lambdas.
        mainScope = analyzeFunctionScope(expanded.statements, List.of());
        for (FunctionDef def : functions.values()) {
            Scope scope = analyzeFunctionScope(def.context().statement(), def.params());
            functionScopes.put(def.context(), scope);
        }

        List<IrBuilder> builders = new ArrayList<>();
        builders.add(compileMain(expanded));
        for (FunctionDef def : functions.values()) {
            builders.add(compileFunction(def));
        }
        for (LambdaExprContext lambda : lambdaOrder) {
            builders.add(compileLambda(lambda));
        }
        return IrBuilder.renderModule(sourceName, targetTriple, stringPool, builders);
    }

    // ==================================================================
    // Imports
    // ==================================================================

    private ExpandedScript expandRoot(ScriptContext script) {
        ExpandedScript out = new ExpandedScript();
        Set<Path> imported = new HashSet<>();
        Set<Path> loading = new HashSet<>();
        Path baseDir;
        Path rootPath = null;
        if (sourcePath != null) {
            rootPath = sourcePath.toAbsolutePath().normalize();
            baseDir = rootPath.getParent();
            loading.add(rootPath);
        } else {
            baseDir = Paths.get("").toAbsolutePath();
        }
        expandScript(script, baseDir, out, imported, loading);
        if (rootPath != null) {
            loading.remove(rootPath);
        }
        return out;
    }

    private void expandScript(ScriptContext script, Path baseDir, ExpandedScript out,
                              Set<Path> imported, Set<Path> loading) {
        if (script.children == null) {
            return;
        }
        for (ParseTree child : script.children) {
            if (child instanceof FunctionDeclarationContext decl) {
                out.functions.add(decl);
            } else if (child instanceof StatementContext stmt) {
                out.statements.add(stmt);
            } else if (child instanceof ImportStatementContext imp) {
                handleImport(imp, baseDir, out, imported, loading);
            }
        }
    }

    private void handleImport(ImportStatementContext imp, Path baseDir, ExpandedScript out,
                              Set<Path> imported, Set<Path> loading) {
        String raw = imp.STRING_LITERAL().getText();
        String relative = LlvmStrings.decodeMispl(raw);
        Path target;
        try {
            target = baseDir.resolve(relative).normalize().toAbsolutePath();
        } catch (Exception e) {
            throw new CompilerException("IMPORT", "Chemin d'import invalide : " + relative);
        }
        if (loading.contains(target)) {
            throw new CompilerException("IMPORT", "Import cyclique détecté : " + target);
        }
        if (imported.contains(target)) {
            return;
        }
        if (!Files.isRegularFile(target)) {
            throw new CompilerException("IMPORT", "Fichier importé introuvable : " + target
                    + " (depuis \"" + relative + "\")");
        }
        loading.add(target);
        try {
            MisplParseService parser = new MisplParseService();
            MisplParseService.ParseResult parsed = parser.parseFile(target);
            expandScript(parsed.script(), target.getParent(), out, imported, loading);
        } finally {
            loading.remove(target);
        }
        imported.add(target);
    }

    // ==================================================================
    // Analyse des portées et lambdas
    // ==================================================================

    private static List<String> collectParameterNames(ParameterListContext list) {
        List<String> names = new ArrayList<>();
        if (list != null) {
            for (TerminalNode id : list.IDENTIFIER()) {
                names.add(id.getText().toUpperCase(Locale.ROOT));
            }
        }
        return names;
    }

    private static Collected collectStatements(List<StatementContext> statements) {
        ScopeCollector collector = new ScopeCollector();
        for (StatementContext st : statements) {
            collector.visit(st);
        }
        return collector.out;
    }

    private Scope analyzeFunctionScope(List<StatementContext> statements, List<String> params) {
        Collected collected = collectStatements(statements);
        Scope scope = new Scope(null, true);
        scope.explicitLocals.addAll(params);
        scope.explicitLocals.addAll(collected.explicitLocals);
        scope.candidateAssigned.addAll(collected.candidateAssigned);
        scope.localNames.addAll(scope.explicitLocals);
        scope.localNames.addAll(scope.candidateAssigned);
        for (LambdaExprContext lambda : collected.lambdas) {
            Scope child = analyzeLambda(lambda, scope);
            scope.children.put(lambda, child);
        }
        return scope;
    }

    private Scope analyzeLambda(LambdaExprContext ctx, Scope parent) {
        List<String> params = collectParameterNames(ctx.parameterList());
        Collected collected = collectStatements(ctx.statement());
        Scope scope = new Scope(parent, false);
        scope.explicitLocals.addAll(params);
        scope.explicitLocals.addAll(collected.explicitLocals);
        scope.candidateAssigned.addAll(collected.candidateAssigned);

        Set<String> ancestors = new LinkedHashSet<>();
        for (Scope p = parent; p != null; p = p.parent) {
            ancestors.addAll(p.localNames);
        }
        scope.localNames.addAll(scope.explicitLocals);
        for (String candidate : scope.candidateAssigned) {
            if (!ancestors.contains(candidate)) {
                scope.localNames.add(candidate);
            }
        }

        for (LambdaExprContext lambda : collected.lambdas) {
            Scope child = analyzeLambda(lambda, scope);
            scope.children.put(lambda, child);
        }

        for (String ref : collected.references) {
            if (!scope.localNames.contains(ref)) {
                scope.freeNames.add(ref);
            }
        }
        for (Scope child : scope.children.values()) {
            for (String free : child.freeNames) {
                if (!scope.localNames.contains(free)) {
                    scope.freeNames.add(free);
                }
            }
        }

        for (String free : scope.freeNames) {
            Scope owner = findOwner(parent, free);
            if (owner == null) {
                owner = findRoot(parent);
                owner.localNames.add(free);
            }
            owner.boxedNames.add(free);
        }

        lambdaScopes.put(ctx, scope);
        lambdaSymbols.put(ctx, "mispl_lambda_" + (lambdaSeq++));
        lambdaOrder.add(ctx);
        return scope;
    }

    private static Scope findOwner(Scope start, String name) {
        for (Scope p = start; p != null; p = p.parent) {
            if (p.localNames.contains(name)) {
                return p;
            }
        }
        return null;
    }

    private static Scope findRoot(Scope scope) {
        Scope p = scope;
        while (p.parent != null) {
            p = p.parent;
        }
        return p;
    }

    private void markBoxed(Scope scope) {
        for (String name : scope.boxedNames) {
            ir.markVariableBoxed(name);
        }
    }

    private void declareBoxedLocals(Scope scope, Set<String> params) {
        for (String name : scope.boxedNames) {
            if (!params.contains(name)) {
                ir.declareVariable(name);
            }
        }
    }

    // ==================================================================
    // Compilation des fonctions / lambdas
    // ==================================================================

    private IrBuilder compileMain(ExpandedScript expanded) {
        ir = new IrBuilder(sourceName, targetTriple, RuntimeContract.ENTRY_FUNCTION,
                List.of(), stringPool);
        currentScope = mainScope;
        currentEnvRef = null;
        loopStack.clear();
        finallyStack.clear();

        markBoxed(mainScope);
        declareBoxedLocals(mainScope, Set.of());

        IrBuilder.Block mainErrorBlock = ir.createBlock();
        errorHandlerBlock = mainErrorBlock;
        emitFramePush("main");
        visitStatements(expanded.statements);
        if (!ir.isTerminated()) {
            emitFramePop();
            String unknown = ir.callPtr(UNKNOWN, List.of());
            ir.returnPtr(unknown);
        }
        ir.position(mainErrorBlock);
        String fatal = ir.callPtr(FATAL_ERROR, List.of());
        ir.returnPtr(fatal);
        return ir;
    }

    private IrBuilder compileFunction(FunctionDef def) {
        List<String> llvmParams = new ArrayList<>();
        for (int i = 0; i < def.params().size(); i++) {
            llvmParams.add("arg" + i);
        }
        ir = new IrBuilder(sourceName, targetTriple, def.symbol(), llvmParams, stringPool);
        currentScope = functionScopes.get(def.context());
        currentEnvRef = null;
        loopStack.clear();
        finallyStack.clear();

        markBoxed(currentScope);
        for (int i = 0; i < def.params().size(); i++) {
            ir.declareParameter(def.params().get(i), "%arg" + i);
        }
        declareBoxedLocals(currentScope, new LinkedHashSet<>(def.params()));

        IrBuilder.Block functionErrorBlock = ir.createBlock();
        errorHandlerBlock = functionErrorBlock;
        emitFramePush(def.name());
        visitStatements(def.context().statement());
        if (!ir.isTerminated()) {
            emitFramePop();
            String unknown = ir.callPtr(UNKNOWN, List.of());
            ir.returnPtr(unknown);
        }
        ir.position(functionErrorBlock);
        emitFramePop();
        String unknown = ir.callPtr(UNKNOWN, List.of());
        ir.returnPtr(unknown);
        return ir;
    }

    private IrBuilder compileLambda(LambdaExprContext ctx) {
        Scope scope = lambdaScopes.get(ctx);
        String symbol = lambdaSymbols.get(ctx);
        ir = new IrBuilder(sourceName, targetTriple, symbol,
                List.of("args", "env"), stringPool);
        currentScope = scope;
        currentEnvRef = "%env";
        loopStack.clear();
        finallyStack.clear();

        markBoxed(scope);
        List<String> params = collectParameterNames(ctx.parameterList());
        for (int i = 0; i < params.size(); i++) {
            String argValue = ir.callPtr(CLOSURE_ARG, List.of("ptr %args", "i32 " + i));
            ir.storeVariable(params.get(i), argValue);
        }
        declareBoxedLocals(scope, new LinkedHashSet<>(params));

        IrBuilder.Block lambdaErrorBlock = ir.createBlock();
        errorHandlerBlock = lambdaErrorBlock;
        emitFramePush("<lambda>");
        visitStatements(ctx.statement());
        if (!ir.isTerminated()) {
            emitFramePop();
            String unknown = ir.callPtr(UNKNOWN, List.of());
            ir.returnPtr(unknown);
        }
        ir.position(lambdaErrorBlock);
        emitFramePop();
        String unknown = ir.callPtr(UNKNOWN, List.of());
        ir.returnPtr(unknown);
        return ir;
    }

    // ==================================================================
    // Séquence d'instructions
    // ==================================================================

    private void visitStatements(List<StatementContext> statements) {
        for (StatementContext statement : statements) {
            ir.ensureOpen();
            emitLine(statement.getStart().getLine());
            visit(statement);
        }
    }

    private void emitLine(int line) {
        ir.callVoid(SET_LINE, List.of("i32 " + line));
    }

    private void emitFramePush(String name) {
        String global = ir.internString(name);
        ir.callVoid(FRAME_PUSH, List.of("ptr " + global));
    }

    private void emitFramePop() {
        ir.callVoid(FRAME_POP, List.of());
    }

    // ==================================================================
    // Instructions
    // ==================================================================

    @Override
    public String visitVarDeclaration(VarDeclarationContext ctx) {
        for (TerminalNode identifier : ctx.IDENTIFIER()) {
            ir.declareVariable(identifier.getText());
        }
        return null;
    }

    @Override
    public String visitAssignmentStatement(AssignmentStatementContext ctx) {
        String value = visit(ctx.expression());
        AssignableTargetContext target = ctx.assignableTarget();
        AssignableBaseContext base = target.assignableBase();
        List<AssignSuffixContext> suffixes = target.assignSuffix();

        if (base.IDENTIFIER() != null) {
            if (suffixes.isEmpty()) {
                storeVariableValue(base.IDENTIFIER().getText(), value);
                return null;
            }
            String container = loadVariableValue(base.IDENTIFIER().getText());
            assignThroughSuffixes(container, suffixes, value);
            return null;
        }

        if (base.DOT() != null) {
            String firstMember = ir.internString(base.memberName().getText());
            if (suffixes.isEmpty()) {
                ir.callPtr(SET_MEMBER, List.of("ptr null", "ptr " + firstMember, "ptr " + value));
                return null;
            }
            String container = ir.callPtr(GET_MEMBER, List.of("ptr null", "ptr " + firstMember));
            assignThroughSuffixes(container, suffixes, value);
            return null;
        }

        // Base parenthésée : (expression)[index] := valeur, etc.
        if (suffixes.isEmpty()) {
            throw new CompilerException("IR",
                    "Affectation invalide : une expression parenthésée sans accès membre ou index "
                            + "ne peut pas être assignée (ligne " + ctx.getStart().getLine() + ")");
        }
        String container = visit(base.expression());
        assignThroughSuffixes(container, suffixes, value);
        return null;
    }

    private void assignThroughSuffixes(String container, List<AssignSuffixContext> suffixes,
                                       String value) {
        String current = container;
        for (int i = 0; i < suffixes.size() - 1; i++) {
            AssignSuffixContext suffix = suffixes.get(i);
            if (suffix.DOT() != null) {
                String member = ir.internString(suffix.memberName().getText());
                current = ir.callPtr(GET_MEMBER, List.of("ptr " + current, "ptr " + member));
            } else {
                String key = visit(suffix.expression());
                current = ir.callPtr(INDEX, List.of("ptr " + current, "ptr " + key));
            }
        }
        AssignSuffixContext last = suffixes.get(suffixes.size() - 1);
        if (last.DOT() != null) {
            String member = ir.internString(last.memberName().getText());
            ir.callPtr(SET_MEMBER, List.of("ptr " + current, "ptr " + member, "ptr " + value));
        } else {
            String key = visit(last.expression());
            ir.callPtr(SET_INDEX, List.of("ptr " + current, "ptr " + key, "ptr " + value));
        }
    }

    @Override
    public String visitIfStatement(IfStatementContext ctx) {
        String condition = visit(ctx.expression());
        String conditionI32 = ir.callI32(IS_TRUE, List.of("ptr " + condition));
        String conditionI1 = ir.i1NonZero(conditionI32);

        IrBuilder.Block thenBlock = ir.createBlock();
        IrBuilder.Block elseBlock = ir.createBlock();
        IrBuilder.Block endBlock = ir.createBlock();

        boolean hasElse = ctx.ELSE() != null;
        ir.condBranch(conditionI1, thenBlock, hasElse ? elseBlock : endBlock);

        int elseTokenIndex = hasElse ? ctx.ELSE().getSymbol().getTokenIndex() : Integer.MAX_VALUE;
        List<StatementContext> thenStatements = new ArrayList<>();
        List<StatementContext> elseStatements = new ArrayList<>();
        for (StatementContext statement : ctx.statement()) {
            if (hasElse && statement.getStart().getTokenIndex() > elseTokenIndex) {
                elseStatements.add(statement);
            } else {
                thenStatements.add(statement);
            }
        }

        ir.position(thenBlock);
        visitStatements(thenStatements);
        if (!ir.isTerminated()) {
            ir.branch(endBlock);
        }

        if (hasElse) {
            ir.position(elseBlock);
            visitStatements(elseStatements);
            if (!ir.isTerminated()) {
                ir.branch(endBlock);
            }
        }

        ir.position(endBlock);
        return null;
    }

    @Override
    public String visitWhileStatement(WhileStatementContext ctx) {
        IrBuilder.Block conditionBlock = ir.createBlock();
        IrBuilder.Block bodyBlock = ir.createBlock();
        IrBuilder.Block endBlock = ir.createBlock();

        ir.branch(conditionBlock);

        ir.position(conditionBlock);
        ir.callVoid(GC_SAFE_POINT, List.of());
        String condition = visit(ctx.expression());
        String conditionI32 = ir.callI32(IS_TRUE, List.of("ptr " + condition));
        String conditionI1 = ir.i1NonZero(conditionI32);
        ir.condBranch(conditionI1, bodyBlock, endBlock);

        LoopContext loop = new LoopContext(endBlock, conditionBlock, loopStack.size());
        loopStack.add(loop);
        ir.position(bodyBlock);
        visitStatements(ctx.statement());
        loopStack.remove(loopStack.size() - 1);
        if (!ir.isTerminated()) {
            ir.branch(conditionBlock);
        }

        ir.position(endBlock);
        return null;
    }

    @Override
    public String visitForeachStatement(ForeachStatementContext ctx) {
        String containerValue = visit(ctx.expression());
        String containerStorage = ir.allocatePtrStorage();
        ir.storeTempPtr(containerStorage, containerValue);

        List<TerminalNode> loopVariables = ctx.loopVariables().IDENTIFIER();
        String firstVar = loopVariables.get(0).getText();
        String secondVar = loopVariables.size() > 1 ? loopVariables.get(1).getText() : null;

        IrBuilder.Block conditionBlock = ir.createBlock();
        IrBuilder.Block bodyBlock = ir.createBlock();
        IrBuilder.Block incrementBlock = ir.createBlock();
        IrBuilder.Block endBlock = ir.createBlock();
        String indexStorage = ir.allocateI64Storage("0");

        ir.branch(conditionBlock);
        ir.position(conditionBlock);
        ir.callVoid(GC_SAFE_POINT, List.of());
        String containerCond = ir.loadTempPtr(containerStorage);
        String count = ir.callI64(ITER_COUNT, List.of("ptr " + containerCond));
        String indexCond = ir.loadI64(indexStorage);
        String cond = ir.i64Lt(indexCond, count);
        ir.condBranch(cond, bodyBlock, endBlock);

        ir.position(bodyBlock);
        String containerBody = ir.loadTempPtr(containerStorage);
        String indexBody = ir.loadI64(indexStorage);
        if (secondVar != null) {
            String key = ir.callPtr(ITER_KEY, List.of("ptr " + containerBody, "i64 " + indexBody));
            storeVariableValue(firstVar, key);
            String value = ir.callPtr(ITER_VALUE, List.of("ptr " + containerBody, "i64 " + indexBody));
            storeVariableValue(secondVar, value);
        } else {
            String value = ir.callPtr(ITER_VALUE, List.of("ptr " + containerBody, "i64 " + indexBody));
            storeVariableValue(firstVar, value);
        }

        LoopContext loop = new LoopContext(endBlock, incrementBlock, loopStack.size());
        loopStack.add(loop);
        visitStatements(ctx.statement());
        loopStack.remove(loopStack.size() - 1);
        if (!ir.isTerminated()) {
            ir.branch(incrementBlock);
        }

        ir.position(incrementBlock);
        String nextIndex = ir.i64Add(ir.loadI64(indexStorage), "1");
        ir.storeI64(indexStorage, nextIndex);
        ir.branch(conditionBlock);

        ir.position(endBlock);
        return null;
    }

    @Override
    public String visitBreakStatement(BreakStatementContext ctx) {
        if (loopStack.isEmpty()) {
            throw new CompilerException("IR", "BREAK utilisé en dehors d'une boucle");
        }
        LoopContext loop = loopStack.get(loopStack.size() - 1);
        emitFinallysForLoop(loop);
        if (!ir.isTerminated()) {
            ir.branch(loop.breakBlock);
        }
        return null;
    }

    @Override
    public String visitContinueStatement(ContinueStatementContext ctx) {
        if (loopStack.isEmpty()) {
            throw new CompilerException("IR", "CONTINUE utilisé en dehors d'une boucle");
        }
        LoopContext loop = loopStack.get(loopStack.size() - 1);
        emitFinallysForLoop(loop);
        if (!ir.isTerminated()) {
            ir.branch(loop.continueBlock);
        }
        return null;
    }

    @Override
    public String visitTryStatement(TryStatementContext ctx) {
        IrBuilder.Block outerHandler = errorHandlerBlock;
        List<CatchClauseContext> catches = ctx.catchClause();
        FinallyClauseContext finallyClause = ctx.finallyClause();
        IrBuilder.Block endBlock = ir.createBlock();
        FinallyContext finallyCtx = finallyClause != null
                ? new FinallyContext(finallyClause, outerHandler, loopStack.size())
                : null;
        if (finallyCtx != null) {
            finallyStack.add(finallyCtx);
        }

        IrBuilder.Block tryErrorBlock;
        if (!catches.isEmpty() || finallyCtx != null) {
            tryErrorBlock = ir.createBlock();
        } else {
            tryErrorBlock = outerHandler;
        }

        errorHandlerBlock = tryErrorBlock;
        visitStatements(ctx.statement());
        if (!ir.isTerminated()) {
            if (finallyCtx != null) {
                runFinally(finallyCtx);
            }
            if (!ir.isTerminated()) {
                ir.branch(endBlock);
            }
        }

        IrBuilder.Block catchErrorBlock = null;
        if (finallyCtx != null && !catches.isEmpty()) {
            catchErrorBlock = ir.createBlock();
        }
        IrBuilder.Block catchBodyErrorTarget = catchErrorBlock != null ? catchErrorBlock : outerHandler;

        if (!catches.isEmpty()) {
            IrBuilder.Block noMatchBlock = ir.createBlock();
            boolean noMatchReachable = true;

            ir.position(tryErrorBlock);
            errorHandlerBlock = outerHandler;
            String info = ir.callPtr(CAPTURE_ERROR, List.of());
            boolean reachable = true;

            for (int ci = 0; ci < catches.size() && reachable; ci++) {
                CatchClauseContext catchClause = catches.get(ci);
                boolean isLast = ci == catches.size() - 1;

                if (catchClause.IDENTIFIER() != null) {
                    storeVariableValue(catchClause.IDENTIFIER().getText(), info);
                }
                errorHandlerBlock = catchBodyErrorTarget;

                if (catchClause.expression() != null) {
                    String condition = visit(catchClause.expression());
                    String conditionI1 = truthI1(condition);
                    IrBuilder.Block bodyBlock = ir.createBlock();
                    IrBuilder.Block nextBlock = isLast ? noMatchBlock : ir.createBlock();
                    ir.condBranch(conditionI1, bodyBlock, nextBlock);

                    ir.position(bodyBlock);
                    errorHandlerBlock = catchBodyErrorTarget;
                    visitStatements(catchClause.statement());
                    if (!ir.isTerminated()) {
                        if (finallyCtx != null) {
                            runFinally(finallyCtx);
                        }
                        if (!ir.isTerminated()) {
                            ir.branch(endBlock);
                        }
                    }
                    if (!isLast) {
                        ir.position(nextBlock);
                        reachable = true;
                    } else {
                        reachable = false;
                        noMatchReachable = true;
                    }
                } else {
                    errorHandlerBlock = catchBodyErrorTarget;
                    visitStatements(catchClause.statement());
                    if (!ir.isTerminated()) {
                        if (finallyCtx != null) {
                            runFinally(finallyCtx);
                        }
                        if (!ir.isTerminated()) {
                            ir.branch(endBlock);
                        }
                    }
                    reachable = false;
                    noMatchReachable = false;
                    if (!isLast) {
                        CatchClauseContext ignored = catches.get(ci + 1);
                        warn("Clause CATCH inatteignable après un CATCH sans condition WHEN (ligne "
                                + ignored.getStart().getLine() + ")");
                    }
                    break;
                }
            }

            if (noMatchReachable) {
                ir.position(noMatchBlock);
                errorHandlerBlock = outerHandler;
                if (finallyCtx != null) {
                    runFinally(finallyCtx);
                }
                if (!ir.isTerminated()) {
                    ir.callPtr(THROW, List.of("ptr " + info));
                    ir.branch(outerHandler);
                }
            }

            if (catchErrorBlock != null) {
                ir.position(catchErrorBlock);
                errorHandlerBlock = outerHandler;
                String errInfo = ir.callPtr(CAPTURE_ERROR, List.of());
                runFinally(finallyCtx);
                if (!ir.isTerminated()) {
                    ir.callPtr(THROW, List.of("ptr " + errInfo));
                    ir.branch(outerHandler);
                }
            }
        } else if (finallyCtx != null) {
            ir.position(tryErrorBlock);
            errorHandlerBlock = outerHandler;
            String info = ir.callPtr(CAPTURE_ERROR, List.of());
            runFinally(finallyCtx);
            if (!ir.isTerminated()) {
                ir.callPtr(THROW, List.of("ptr " + info));
                ir.branch(outerHandler);
            }
        }

        ir.position(endBlock);
        errorHandlerBlock = outerHandler;
        if (finallyCtx != null) {
            finallyStack.remove(finallyCtx);
        }
        return null;
    }

    private void runFinally(FinallyContext finallyCtx) {
        int index = finallyStack.lastIndexOf(finallyCtx);
        if (index < 0) {
            return;
        }
        List<FinallyContext> saved = new ArrayList<>(finallyStack);
        finallyStack.subList(index, finallyStack.size()).clear();

        IrBuilder.Block savedHandler = errorHandlerBlock;
        errorHandlerBlock = finallyCtx.outerHandler;
        visitStatements(finallyCtx.clause.statement());
        errorHandlerBlock = savedHandler;

        finallyStack.clear();
        finallyStack.addAll(saved);
    }

    private void emitFinallysForReturn() {
        List<FinallyContext> snapshot = new ArrayList<>(finallyStack);
        for (int i = snapshot.size() - 1; i >= 0 && !ir.isTerminated(); i--) {
            runFinally(snapshot.get(i));
        }
    }

    private void emitFinallysForLoop(LoopContext loop) {
        List<FinallyContext> snapshot = new ArrayList<>(finallyStack);
        for (int i = snapshot.size() - 1; i >= 0 && !ir.isTerminated(); i--) {
            FinallyContext finallyCtx = snapshot.get(i);
            if (finallyCtx.loopDepth > loop.depth) {
                runFinally(finallyCtx);
            }
        }
    }

    @Override
    public String visitThrowStatement(ThrowStatementContext ctx) {
        ExpressionContext expression = ctx.expression();
        String value = expression != null ? visit(expression) : unknownValue();
        ir.callPtr(THROW, List.of("ptr " + value));
        if (!ir.isTerminated()) {
            ir.branch(errorHandlerBlock);
        }
        return null;
    }

    @Override
    public String visitReturnStatement(ReturnStatementContext ctx) {
        ExpressionContext expression = ctx.expression();
        String value = expression != null ? visit(expression) : unknownValue();
        emitFinallysForReturn();
        if (!ir.isTerminated()) {
            emitFramePop();
            ir.returnPtr(value);
        }
        return null;
    }

    @Override
    public String visitExpressionStatement(ExpressionStatementContext ctx) {
        // Résultat ignoré : l'appel (ex. Message(...)) conserve ses effets.
        visit(ctx.logicExpr());
        return null;
    }

    // visitEmptyStatement : l'implémentation par défaut ne fait rien (aucun enfant).

    // ==================================================================
    // Expressions
    // ==================================================================

    @Override
    public String visitExpression(ExpressionContext ctx) {
        if (ctx.ifExpression() != null) {
            return visit(ctx.ifExpression());
        }
        return visit(ctx.logicExpr());
    }

    @Override
    public String visitIfExpression(IfExpressionContext ctx) {
        List<ExpressionContext> parts = ctx.expression();
        String condition = visit(parts.get(0));
        String conditionI1 = truthI1(condition);

        IrBuilder.Block thenBlock = ir.createBlock();
        IrBuilder.Block elseBlock = ir.createBlock();
        IrBuilder.Block mergeBlock = ir.createBlock();
        ir.condBranch(conditionI1, thenBlock, elseBlock);

        ir.position(thenBlock);
        String thenValue = visit(parts.get(1));
        IrBuilder.Block thenEnd = ir.currentBlock();
        ir.branch(mergeBlock);

        ir.position(elseBlock);
        String elseValue = visit(parts.get(2));
        IrBuilder.Block elseEnd = ir.currentBlock();
        ir.branch(mergeBlock);

        ir.position(mergeBlock);
        return ir.phiPtr(List.of(thenValue, elseValue), List.of(thenEnd, elseEnd));
    }

    @Override
    public String visitAndExpr(AndExprContext ctx) {
        String left = visit(ctx.logicExpr(0));
        String leftI1 = truthI1(left);

        IrBuilder.Block rhsBlock = ir.createBlock();
        IrBuilder.Block falseBlock = ir.createBlock();
        IrBuilder.Block mergeBlock = ir.createBlock();
        ir.condBranch(leftI1, rhsBlock, falseBlock);

        // Gauche fausse => AND vaut FAUX.
        ir.position(falseBlock);
        String falseValue = ir.callPtr(BOOL, List.of("i32 0"));
        IrBuilder.Block falseEnd = ir.currentBlock();
        ir.branch(mergeBlock);

        // Gauche vraie => la valeur logique de droite.
        ir.position(rhsBlock);
        String right = visit(ctx.logicExpr(1));
        String rightI32 = ir.callI32(IS_TRUE, List.of("ptr " + right));
        String rightBool = ir.callPtr(BOOL, List.of("i32 " + rightI32));
        IrBuilder.Block rhsEnd = ir.currentBlock();
        ir.branch(mergeBlock);

        ir.position(mergeBlock);
        return ir.phiPtr(List.of(falseValue, rightBool), List.of(falseEnd, rhsEnd));
    }

    @Override
    public String visitOrExpr(OrExprContext ctx) {
        String left = visit(ctx.logicExpr(0));
        String leftI1 = truthI1(left);

        IrBuilder.Block rhsBlock = ir.createBlock();
        IrBuilder.Block trueBlock = ir.createBlock();
        IrBuilder.Block mergeBlock = ir.createBlock();
        ir.condBranch(leftI1, trueBlock, rhsBlock);

        // Gauche vraie => OR vaut VRAI.
        ir.position(trueBlock);
        String trueValue = ir.callPtr(BOOL, List.of("i32 1"));
        IrBuilder.Block trueEnd = ir.currentBlock();
        ir.branch(mergeBlock);

        // Gauche fausse => la valeur logique de droite.
        ir.position(rhsBlock);
        String right = visit(ctx.logicExpr(1));
        String rightI32 = ir.callI32(IS_TRUE, List.of("ptr " + right));
        String rightBool = ir.callPtr(BOOL, List.of("i32 " + rightI32));
        IrBuilder.Block rhsEnd = ir.currentBlock();
        ir.branch(mergeBlock);

        ir.position(mergeBlock);
        return ir.phiPtr(List.of(trueValue, rightBool), List.of(trueEnd, rhsEnd));
    }

    @Override
    public String visitUnaryExpr(UnaryExprContext ctx) {
        String value = visit(ctx.logicExpr());
        if (ctx.op.getType() == MISPLParser.PLUS) {
            return ir.callPtr(POS, List.of("ptr " + value));
        }
        return ir.callPtr(NEG, List.of("ptr " + value));
    }

    @Override
    public String visitMulDivExpr(MulDivExprContext ctx) {
        String left = visit(ctx.logicExpr(0));
        String right = visit(ctx.logicExpr(1));
        String function = ctx.op.getType() == MISPLParser.STAR ? MUL : DIV;
        return ir.callPtr(function, List.of("ptr " + left, "ptr " + right));
    }

    @Override
    public String visitAddSubExpr(AddSubExprContext ctx) {
        String left = visit(ctx.logicExpr(0));
        String right = visit(ctx.logicExpr(1));
        String function = ctx.op.getType() == MISPLParser.PLUS ? ADD : SUB;
        return ir.callPtr(function, List.of("ptr " + left, "ptr " + right));
    }

    @Override
    public String visitComparisonExpr(ComparisonExprContext ctx) {
        String left = visit(ctx.logicExpr(0));
        String right = visit(ctx.logicExpr(1));
        String function = switch (ctx.op.getType()) {
            case MISPLParser.EQ -> EQ;
            case MISPLParser.NEQ -> NEQ;
            case MISPLParser.LT -> LT;
            case MISPLParser.LE -> LE;
            case MISPLParser.GT -> GT;
            case MISPLParser.GE -> GE;
            default -> throw new IllegalStateException("Opérateur de comparaison inattendu : " + ctx.op);
        };
        return ir.callPtr(function, List.of("ptr " + left, "ptr " + right));
    }

    @Override
    public String visitNotExpr(NotExprContext ctx) {
        String value = visit(ctx.logicExpr());
        return ir.callPtr(NOT, List.of("ptr " + value));
    }

    @Override
    public String visitMemberOrMethodExpr(MemberOrMethodExprContext ctx) {
        String base = visit(ctx.logicExpr());
        String member = ctx.memberName().getText();
        String memberGlobal = ir.internString(member);

        if (ctx.LPAREN() != null) {
            List<String> arguments = evaluateArguments(ctx.argumentList());
            String array = ir.buildArgumentArray(arguments);
            String result = ir.callPtr(CALL_METHOD, List.of(
                    "ptr " + base,
                    "ptr " + memberGlobal,
                    "i32 " + arguments.size(),
                    "ptr " + array));
            return afterPotentialError(result);
        }
        return ir.callPtr(GET_MEMBER, List.of("ptr " + base, "ptr " + memberGlobal));
    }

    @Override
    public String visitIndexExpr(IndexExprContext ctx) {
        String target = visit(ctx.logicExpr());
        String key = visit(ctx.expression());
        return ir.callPtr(INDEX, List.of("ptr " + target, "ptr " + key));
    }

    @Override
    public String visitPrimaryExpr(PrimaryExprContext ctx) {
        return visit(ctx.primary());
    }

    @Override
    public String visitLiteralExpr(LiteralExprContext ctx) {
        return visit(ctx.literal());
    }

    @Override
    public String visitFunctionCallExpr(FunctionCallExprContext ctx) {
        String name = ctx.functionName().getText();
        List<String> arguments = evaluateArguments(ctx.argumentList());

        FunctionDef userFunction = functions.get(name.toUpperCase(Locale.ROOT));
        if (userFunction != null) {
            List<String> callArguments = new ArrayList<>();
            for (int i = 0; i < userFunction.params().size(); i++) {
                String arg = i < arguments.size() ? arguments.get(i) : unknownValue();
                callArguments.add("ptr " + arg);
            }
            String result = ir.callPtr(userFunction.symbol(), callArguments);
            return afterPotentialError(result);
        }

        if (isVariableInScope(name)) {
            String callable = loadVariableValue(name);
            String nameGlobal = ir.internString(name);
            String array = ir.buildArgumentArray(arguments);
            String result = ir.callPtr(CALL_VALUE_OR_BUILTIN, List.of(
                    "ptr " + callable,
                    "ptr " + nameGlobal,
                    "i32 " + arguments.size(),
                    "ptr " + array));
            return afterPotentialError(result);
        }

        String nameGlobal = ir.internString(name);
        String array = ir.buildArgumentArray(arguments);
        String result = ir.callPtr(CALL_BUILTIN, List.of(
                "ptr " + nameGlobal,
                "i32 " + arguments.size(),
                "ptr " + array));
        return afterPotentialError(result);
    }

    @Override
    public String visitInvokeExpr(InvokeExprContext ctx) {
        String callable = visit(ctx.expression());
        List<String> arguments = evaluateArguments(ctx.argumentList());
        String array = ir.buildArgumentArray(arguments);
        String result = ir.callPtr(CALL_VALUE, List.of(
                "ptr " + callable,
                "i32 " + arguments.size(),
                "ptr " + array));
        return afterPotentialError(result);
    }

    @Override
    public String visitIdentifierExpr(IdentifierExprContext ctx) {
        return loadVariableValue(ctx.IDENTIFIER().getText());
    }

    @Override
    public String visitContextMemberExpr(ContextMemberExprContext ctx) {
        // Point initial : membre de l'objet contexte courant (racine => null).
        String member = ctx.memberName().getText();
        String memberGlobal = ir.internString(member);

        if (ctx.LPAREN() != null) {
            List<String> arguments = evaluateArguments(ctx.argumentList());
            String array = ir.buildArgumentArray(arguments);
            String result = ir.callPtr(CALL_METHOD, List.of(
                    "ptr null",
                    "ptr " + memberGlobal,
                    "i32 " + arguments.size(),
                    "ptr " + array));
            return afterPotentialError(result);
        }
        return ir.callPtr(GET_MEMBER, List.of("ptr null", "ptr " + memberGlobal));
    }

    @Override
    public String visitArrayLiteralExpr(ArrayLiteralExprContext ctx) {
        List<String> arguments = evaluateArguments(ctx.argumentList());
        String array = ir.buildArgumentArray(arguments);
        return ir.callPtr(MAKE_ARRAY, List.of(
                "i32 " + arguments.size(),
                "ptr " + array));
    }

    @Override
    public String visitDictLiteralExpr(DictLiteralExprContext ctx) {
        List<String> values = new ArrayList<>();
        if (ctx.dictEntryList() != null) {
            for (DictEntryContext entry : ctx.dictEntryList().dictEntry()) {
                List<ExpressionContext> expressions = entry.expression();
                values.add(visit(expressions.get(0)));
                values.add(visit(expressions.get(1)));
            }
        }
        String array = ir.buildArgumentArray(values);
        return ir.callPtr(MAKE_DICT, List.of(
                "i32 " + values.size(),
                "ptr " + array));
    }

    @Override
    public String visitLambdaExpr(LambdaExprContext ctx) {
        Scope lambdaScope = lambdaScopes.get(ctx);
        String symbol = lambdaSymbols.get(ctx);
        if (lambdaScope == null || symbol == null) {
            throw new CompilerException("IR", "Lambda non analysée (contexte inattendu)");
        }
        List<String> pairs = new ArrayList<>();
        for (String freeName : lambdaScope.freeNames) {
            String box = loadCaptureBox(freeName);
            String keyGlobal = ir.internString(freeName);
            String keyVal = ir.callPtr(STR, List.of("ptr " + keyGlobal));
            pairs.add(keyVal);
            pairs.add(box);
        }
        String env;
        if (pairs.isEmpty()) {
            env = "null";
        } else {
            String array = ir.buildArgumentArray(pairs);
            env = ir.callPtr(MAKE_DICT, List.of(
                    "i32 " + pairs.size(),
                    "ptr " + array));
        }
        return ir.callPtr(MAKE_FUNCTION, List.of("ptr @" + symbol, "ptr " + env));
    }

    @Override
    public String visitParenExpr(ParenExprContext ctx) {
        return visit(ctx.expression());
    }

    // ==================================================================
    // Littéraux
    // ==================================================================

    @Override
    public String visitStringLit(StringLitContext ctx) {
        String raw = ctx.STRING_LITERAL().getText();
        String decoded = LlvmStrings.decodeMispl(raw);
        String global = ir.internString(decoded);
        return ir.callPtr(STR, List.of("ptr " + global));
    }

    @Override
    public String visitNumberLit(NumberLitContext ctx) {
        String text = ctx.NUMBER_LITERAL().getText();
        if (text.indexOf('.') >= 0) {
            String normalized = text.startsWith(".") ? "0" + text : text;
            double value = Double.parseDouble(normalized);
            long bits = Double.doubleToRawLongBits(value);
            String hex = String.format(Locale.ROOT, "%016x", bits);
            return ir.callPtr(FLOAT, List.of("double 0x" + hex));
        }
        try {
            long value = Long.parseLong(text);
            return ir.callPtr(INT, List.of("i64 " + value));
        } catch (NumberFormatException tooLarge) {
            double value = Double.parseDouble(text);
            String hex = String.format(Locale.ROOT, "%016x", Double.doubleToRawLongBits(value));
            return ir.callPtr(FLOAT, List.of("double 0x" + hex));
        }
    }

    @Override
    public String visitBoolLit(BoolLitContext ctx) {
        String text = ctx.getText().toUpperCase(Locale.ROOT);
        boolean value = "YES".equals(text) || "TRUE".equals(text);
        return ir.callPtr(BOOL, List.of("i32 " + (value ? 1 : 0)));
    }

    @Override
    public String visitUnknownLit(UnknownLitContext ctx) {
        return unknownValue();
    }

    @Override
    public String visitNullLit(NullLitContext ctx) {
        return ir.callPtr(NULL, List.of());
    }

    // ==================================================================
    // Helpers variables / portée / lambdas
    // ==================================================================

    private static String normalize(String identifier) {
        return identifier.toUpperCase(Locale.ROOT);
    }

    private boolean isFreeVariable(String identifier) {
        return currentScope != null && currentScope.freeNames.contains(normalize(identifier));
    }

    private boolean isVariableInScope(String identifier) {
        if (currentScope == null) {
            return false;
        }
        String key = normalize(identifier);
        return currentScope.localNames.contains(key) || currentScope.freeNames.contains(key);
    }

    private String loadCaptureBox(String identifier) {
        String key = normalize(identifier);
        if (currentEnvRef != null && currentScope != null
                && currentScope.freeNames.contains(key)) {
            String keyGlobal = ir.internString(key);
            String keyVal = ir.callPtr(STR, List.of("ptr " + keyGlobal));
            return ir.callPtr(INDEX, List.of(
                    "ptr " + currentEnvRef,
                    "ptr " + keyVal));
        }
        return ir.loadRawVariable(key);
    }

    private String loadVariableValue(String identifier) {
        if (isFreeVariable(identifier)) {
            String box = loadCaptureBox(identifier);
            return ir.callPtr(BOX_GET, List.of("ptr " + box));
        }
        return ir.loadVariable(identifier);
    }

    private void storeVariableValue(String identifier, String value) {
        if (isFreeVariable(identifier)) {
            String box = loadCaptureBox(identifier);
            ir.callPtr(BOX_SET, List.of("ptr " + box, "ptr " + value));
            return;
        }
        ir.storeVariable(identifier, value);
    }

    // ==================================================================
    // Helpers généraux
    // ==================================================================

    private String unknownValue() {
        return ir.callPtr(UNKNOWN, List.of());
    }

    /** Évalue une expression ptr et produit la condition i1 correspondante. */
    private String truthI1(String ptrValue) {
        String i32 = ir.callI32(IS_TRUE, List.of("ptr " + ptrValue));
        return ir.i1NonZero(i32);
    }

    /**
     * Après un appel susceptible de lever une erreur structurée, teste le
     * drapeau du runtime et branche vers le gestionnaire courant si besoin.
     * Le résultat de l'appel reste défini dans le bloc de continuation.
     */
    private String afterPotentialError(String value) {
        String active = ir.callI32(ERROR_ACTIVE, List.of());
        String condition = ir.i1NonZero(active);
        IrBuilder.Block continuation = ir.createBlock();
        ir.condBranch(condition, errorHandlerBlock, continuation);
        ir.position(continuation);
        return value;
    }

    private List<String> evaluateArguments(ArgumentListContext argumentList) {
        if (argumentList == null) {
            return new ArrayList<>();
        }
        List<ExpressionContext> expressions = argumentList.expression();
        List<String> values = new ArrayList<>(expressions.size());
        for (ExpressionContext expression : expressions) {
            values.add(visit(expression));
        }
        return values;
    }
}

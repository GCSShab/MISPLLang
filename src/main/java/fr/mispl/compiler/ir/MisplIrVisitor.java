package fr.mispl.compiler.ir;

import fr.mispl.compiler.CompilerException;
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
import fr.mispl.parser.MISPLParser.CatchClauseContext;
import fr.mispl.parser.MISPLParser.ComparisonExprContext;
import fr.mispl.parser.MISPLParser.ContextMemberExprContext;
import fr.mispl.parser.MISPLParser.DictEntryContext;
import fr.mispl.parser.MISPLParser.DictLiteralExprContext;
import fr.mispl.parser.MISPLParser.ExpressionContext;
import fr.mispl.parser.MISPLParser.ExpressionStatementContext;
import fr.mispl.parser.MISPLParser.FunctionCallExprContext;
import fr.mispl.parser.MISPLParser.FunctionDeclarationContext;
import fr.mispl.parser.MISPLParser.IdentifierExprContext;
import fr.mispl.parser.MISPLParser.IfExpressionContext;
import fr.mispl.parser.MISPLParser.IfStatementContext;
import fr.mispl.parser.MISPLParser.IndexExprContext;
import fr.mispl.parser.MISPLParser.LiteralExprContext;
import fr.mispl.parser.MISPLParser.MemberOrMethodExprContext;
import fr.mispl.parser.MISPLParser.MulDivExprContext;
import fr.mispl.parser.MISPLParser.NotExprContext;
import fr.mispl.parser.MISPLParser.NumberLitContext;
import fr.mispl.parser.MISPLParser.OrExprContext;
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
import org.antlr.v4.runtime.tree.TerminalNode;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

import static fr.mispl.compiler.ir.RuntimeContract.ADD;
import static fr.mispl.compiler.ir.RuntimeContract.BOOL;
import static fr.mispl.compiler.ir.RuntimeContract.CALL_BUILTIN;
import static fr.mispl.compiler.ir.RuntimeContract.CALL_METHOD;
import static fr.mispl.compiler.ir.RuntimeContract.CAPTURE_ERROR;
import static fr.mispl.compiler.ir.RuntimeContract.DIV;
import static fr.mispl.compiler.ir.RuntimeContract.EQ;
import static fr.mispl.compiler.ir.RuntimeContract.ERROR_ACTIVE;
import static fr.mispl.compiler.ir.RuntimeContract.FATAL_ERROR;
import static fr.mispl.compiler.ir.RuntimeContract.FLOAT;
import static fr.mispl.compiler.ir.RuntimeContract.GE;
import static fr.mispl.compiler.ir.RuntimeContract.GET_MEMBER;
import static fr.mispl.compiler.ir.RuntimeContract.GT;
import static fr.mispl.compiler.ir.RuntimeContract.INDEX;
import static fr.mispl.compiler.ir.RuntimeContract.INT;
import static fr.mispl.compiler.ir.RuntimeContract.IS_TRUE;
import static fr.mispl.compiler.ir.RuntimeContract.LE;
import static fr.mispl.compiler.ir.RuntimeContract.LT;
import static fr.mispl.compiler.ir.RuntimeContract.MAKE_ARRAY;
import static fr.mispl.compiler.ir.RuntimeContract.MAKE_DICT;
import static fr.mispl.compiler.ir.RuntimeContract.MUL;
import static fr.mispl.compiler.ir.RuntimeContract.NEQ;
import static fr.mispl.compiler.ir.RuntimeContract.NEG;
import static fr.mispl.compiler.ir.RuntimeContract.NOT;
import static fr.mispl.compiler.ir.RuntimeContract.POS;
import static fr.mispl.compiler.ir.RuntimeContract.SET_INDEX;
import static fr.mispl.compiler.ir.RuntimeContract.SET_MEMBER;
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
 * {@code ptr}. Les erreurs structurées sont propagées via un drapeau du
 * runtime : chaque appel susceptible de lever une erreur est suivi d'un test
 * qui branche vers le bloc {@code CATCH} courant (ou vers le bloc de sortie
 * d'erreur de la fonction).</p>
 */
public final class MisplIrVisitor extends MISPLBaseVisitor<String> {

    private record FunctionDef(String name, String symbol, List<String> params,
                               FunctionDeclarationContext context) {
    }

    private final String sourceName;
    private final String targetTriple;
    private final IrBuilder.StringPool stringPool = new IrBuilder.StringPool();
    private final Map<String, FunctionDef> functions = new LinkedHashMap<>();

    private IrBuilder ir;
    private IrBuilder.Block errorHandlerBlock;

    public MisplIrVisitor(String sourceName, String targetTriple) {
        this.sourceName = sourceName;
        this.targetTriple = targetTriple;
    }

    /** Génère le module complet pour un script et retourne le texte .ll. */
    public String compile(ScriptContext script) {
        functions.clear();

        // 1) Inventaire des fonctions utilisateur (indépendant de l'ordre).
        for (FunctionDeclarationContext declaration : script.functionDeclaration()) {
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

        List<IrBuilder> builders = new ArrayList<>();

        // 2) Corps principal (@mispl_main).
        ir = new IrBuilder(sourceName, targetTriple, RuntimeContract.ENTRY_FUNCTION,
                List.of(), stringPool);
        IrBuilder.Block mainErrorBlock = ir.createBlock();
        errorHandlerBlock = mainErrorBlock;
        visitStatements(script.statement());
        ir.finishFunction();
        ir.position(mainErrorBlock);
        String fatal = ir.callPtr(FATAL_ERROR, List.of());
        ir.returnPtr(fatal);
        builders.add(ir);

        // 3) Fonctions utilisateur.
        for (FunctionDef def : functions.values()) {
            List<String> llvmParams = new ArrayList<>();
            for (int i = 0; i < def.params().size(); i++) {
                llvmParams.add("arg" + i);
            }
            ir = new IrBuilder(sourceName, targetTriple, def.symbol(), llvmParams, stringPool);
            for (int i = 0; i < def.params().size(); i++) {
                ir.declareParameter(def.params().get(i), "%arg" + i);
            }
            IrBuilder.Block functionErrorBlock = ir.createBlock();
            errorHandlerBlock = functionErrorBlock;
            visitStatements(def.context().statement());
            ir.finishFunction();
            ir.position(functionErrorBlock);
            String unknown = ir.callPtr(UNKNOWN, List.of());
            ir.returnPtr(unknown);
            builders.add(ir);
        }

        return IrBuilder.renderModule(sourceName, targetTriple, stringPool, builders);
    }

    // ==================================================================
    // Séquence d'instructions
    // ==================================================================

    private void visitStatements(List<StatementContext> statements) {
        for (StatementContext statement : statements) {
            ir.ensureOpen();
            visit(statement);
        }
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
                ir.storeVariable(base.IDENTIFIER().getText(), value);
                return null;
            }
            String container = ir.loadVariable(base.IDENTIFIER().getText());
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
        String container = visit(base.expression());
        if (!suffixes.isEmpty()) {
            assignThroughSuffixes(container, suffixes, value);
        }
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
        String condition = visit(ctx.expression());
        String conditionI32 = ir.callI32(IS_TRUE, List.of("ptr " + condition));
        String conditionI1 = ir.i1NonZero(conditionI32);
        ir.condBranch(conditionI1, bodyBlock, endBlock);

        ir.position(bodyBlock);
        visitStatements(ctx.statement());
        if (!ir.isTerminated()) {
            ir.branch(conditionBlock);
        }

        ir.position(endBlock);
        return null;
    }

    @Override
    public String visitTryStatement(TryStatementContext ctx) {
        IrBuilder.Block outerHandler = errorHandlerBlock;
        CatchClauseContext catchClause = ctx.catchClause();

        IrBuilder.Block endBlock = ir.createBlock();
        IrBuilder.Block catchBlock = catchClause != null ? ir.createBlock() : null;

        // Le corps de TRY redirige ses erreurs vers CATCH s'il existe, sinon
        // vers le gestionnaire englobant.
        errorHandlerBlock = catchBlock != null ? catchBlock : outerHandler;
        visitStatements(ctx.statement());
        if (!ir.isTerminated()) {
            ir.branch(endBlock);
        }

        if (catchClause != null) {
            ir.position(catchBlock);
            // Une erreur survenue dans le CATCH lui-même remonte au gestionnaire
            // englobant.
            errorHandlerBlock = outerHandler;
            String captured = ir.callPtr(CAPTURE_ERROR, List.of());
            if (catchClause.IDENTIFIER() != null) {
                ir.storeVariable(catchClause.IDENTIFIER().getText(), captured);
            }
            visitStatements(catchClause.statement());
            if (!ir.isTerminated()) {
                ir.branch(endBlock);
            }
        }

        ir.position(endBlock);
        errorHandlerBlock = outerHandler;
        return null;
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
        ir.returnPtr(value);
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

        String nameGlobal = ir.internString(name);
        String array = ir.buildArgumentArray(arguments);
        String result = ir.callPtr(CALL_BUILTIN, List.of(
                "ptr " + nameGlobal,
                "i32 " + arguments.size(),
                "ptr " + array));
        return afterPotentialError(result);
    }

    @Override
    public String visitIdentifierExpr(IdentifierExprContext ctx) {
        return ir.loadVariable(ctx.IDENTIFIER().getText());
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

    // ==================================================================
    // Helpers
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

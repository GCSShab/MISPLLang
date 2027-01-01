package fr.mispl.compiler.ir;

import fr.mispl.parser.MISPLBaseVisitor;
import fr.mispl.parser.MISPLParser;
import fr.mispl.parser.MISPLParser.AddSubExprContext;
import fr.mispl.parser.MISPLParser.AndExprContext;
import fr.mispl.parser.MISPLParser.ArgumentListContext;
import fr.mispl.parser.MISPLParser.AssignableTargetContext;
import fr.mispl.parser.MISPLParser.AssignmentStatementContext;
import fr.mispl.parser.MISPLParser.BoolLitContext;
import fr.mispl.parser.MISPLParser.ComparisonExprContext;
import fr.mispl.parser.MISPLParser.ContextMemberExprContext;
import fr.mispl.parser.MISPLParser.ExpressionContext;
import fr.mispl.parser.MISPLParser.ExpressionStatementContext;
import fr.mispl.parser.MISPLParser.FunctionCallExprContext;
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
import fr.mispl.parser.MISPLParser.UnaryExprContext;
import fr.mispl.parser.MISPLParser.UnknownLitContext;
import fr.mispl.parser.MISPLParser.VarDeclarationContext;
import fr.mispl.parser.MISPLParser.WhileStatementContext;
import org.antlr.v4.runtime.tree.TerminalNode;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

import static fr.mispl.compiler.ir.RuntimeContract.ADD;
import static fr.mispl.compiler.ir.RuntimeContract.BOOL;
import static fr.mispl.compiler.ir.RuntimeContract.CALL_BUILTIN;
import static fr.mispl.compiler.ir.RuntimeContract.CALL_METHOD;
import static fr.mispl.compiler.ir.RuntimeContract.DIV;
import static fr.mispl.compiler.ir.RuntimeContract.EQ;
import static fr.mispl.compiler.ir.RuntimeContract.GE;
import static fr.mispl.compiler.ir.RuntimeContract.GET_MEMBER;
import static fr.mispl.compiler.ir.RuntimeContract.GT;
import static fr.mispl.compiler.ir.RuntimeContract.INDEX;
import static fr.mispl.compiler.ir.RuntimeContract.INT;
import static fr.mispl.compiler.ir.RuntimeContract.IS_TRUE;
import static fr.mispl.compiler.ir.RuntimeContract.LE;
import static fr.mispl.compiler.ir.RuntimeContract.LT;
import static fr.mispl.compiler.ir.RuntimeContract.MUL;
import static fr.mispl.compiler.ir.RuntimeContract.NEQ;
import static fr.mispl.compiler.ir.RuntimeContract.NEG;
import static fr.mispl.compiler.ir.RuntimeContract.NOT;
import static fr.mispl.compiler.ir.RuntimeContract.POS;
import static fr.mispl.compiler.ir.RuntimeContract.SET_MEMBER;
import static fr.mispl.compiler.ir.RuntimeContract.STR;
import static fr.mispl.compiler.ir.RuntimeContract.SUB;
import static fr.mispl.compiler.ir.RuntimeContract.UNKNOWN;
import static fr.mispl.compiler.ir.RuntimeContract.FLOAT;

/**
 * Visiteur ANTLR qui abaisse l'arbre syntaxique MISPL en LLVM IR textuel.
 *
 * <p>Chaque méthode d'expression retourne la référence de la valeur SSA
 * (toujours un {@code ptr} vers une {@code MisplValue}, sauf les conditions
 * i1/i32 intermédiaires). Les méthodes d'instruction retournent {@code null}
 * et émettent des instructions/branches dans l'{@link IrBuilder}.</p>
 */
public final class MisplIrVisitor extends MISPLBaseVisitor<String> {

    private final IrBuilder ir;

    public MisplIrVisitor(String sourceName, String targetTriple) {
        this.ir = new IrBuilder(sourceName, targetTriple);
    }

    /** Génère le module complet pour un script et retourne le texte .ll. */
    public String compile(ScriptContext script) {
        visitStatements(script.statement());
        ir.finishFunction();
        return ir.render();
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
        List<TerminalNode> identifiers = target.IDENTIFIER();
        List<TerminalNode> dots = target.DOT();

        // Seconde alternative de la règle : DOT IDENTIFIER (...)*  => point initial.
        boolean leadingDot = dots.size() == identifiers.size();

        if (!leadingDot && identifiers.size() == 1) {
            // Affectation d'une variable locale.
            ir.storeVariable(identifiers.get(0).getText(), value);
            return null;
        }

        // Affectation d'un chemin membre : a.b.c := v  ou  .a.b := v.
        String container = "null";
        int firstMember = 0;
        if (!leadingDot) {
            container = ir.loadVariable(identifiers.get(0).getText());
            firstMember = 1;
        }
        // Tous les membres intermédiaires sont lus...
        for (int i = firstMember; i < identifiers.size() - 1; i++) {
            String memberName = ir.internString(identifiers.get(i).getText());
            container = ir.callPtr(GET_MEMBER, List.of(
                    "ptr " + container, "ptr " + memberName));
        }
        // ...et le dernier est écrit via le setter du runtime.
        String lastMember = ir.internString(identifiers.get(identifiers.size() - 1).getText());
        ir.callPtr(SET_MEMBER, List.of(
                "ptr " + container, "ptr " + lastMember, "ptr " + value));
        return null;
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
        String member = ctx.IDENTIFIER().getText();
        String memberGlobal = ir.internString(member);

        if (ctx.LPAREN() != null) {
            List<String> arguments = evaluateArguments(ctx.argumentList());
            String array = ir.buildArgumentArray(arguments);
            return ir.callPtr(CALL_METHOD, List.of(
                    "ptr " + base,
                    "ptr " + memberGlobal,
                    "i32 " + arguments.size(),
                    "ptr " + array));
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
        String name = ctx.IDENTIFIER().getText();
        String nameGlobal = ir.internString(name);
        List<String> arguments = evaluateArguments(ctx.argumentList());
        String array = ir.buildArgumentArray(arguments);
        return ir.callPtr(CALL_BUILTIN, List.of(
                "ptr " + nameGlobal,
                "i32 " + arguments.size(),
                "ptr " + array));
    }

    @Override
    public String visitIdentifierExpr(IdentifierExprContext ctx) {
        return ir.loadVariable(ctx.IDENTIFIER().getText());
    }

    @Override
    public String visitContextMemberExpr(ContextMemberExprContext ctx) {
        // Point initial : membre de l'objet contexte courant (racine => null).
        String member = ctx.IDENTIFIER().getText();
        String memberGlobal = ir.internString(member);

        if (ctx.LPAREN() != null) {
            List<String> arguments = evaluateArguments(ctx.argumentList());
            String array = ir.buildArgumentArray(arguments);
            return ir.callPtr(CALL_METHOD, List.of(
                    "ptr null",
                    "ptr " + memberGlobal,
                    "i32 " + arguments.size(),
                    "ptr " + array));
        }
        return ir.callPtr(GET_MEMBER, List.of("ptr null", "ptr " + memberGlobal));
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

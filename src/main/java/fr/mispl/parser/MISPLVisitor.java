// Generated from MISPL.g4 by ANTLR 4.13.0
package fr.mispl.parser;
import org.antlr.v4.runtime.tree.ParseTreeVisitor;

/**
 * This interface defines a complete generic visitor for a parse tree produced
 * by {@link MISPLParser}.
 *
 * @param <T> The return type of the visit operation. Use {@link Void} for
 * operations with no return type.
 */
public interface MISPLVisitor<T> extends ParseTreeVisitor<T> {
	/**
	 * Visit a parse tree produced by {@link MISPLParser#script}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitScript(MISPLParser.ScriptContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#importStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitImportStatement(MISPLParser.ImportStatementContext ctx);
	/**
	 * Visit a parse tree produced by the {@code VarDeclStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitVarDeclStmt(MISPLParser.VarDeclStmtContext ctx);
	/**
	 * Visit a parse tree produced by the {@code AssignStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitAssignStmt(MISPLParser.AssignStmtContext ctx);
	/**
	 * Visit a parse tree produced by the {@code IfStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitIfStmt(MISPLParser.IfStmtContext ctx);
	/**
	 * Visit a parse tree produced by the {@code WhileStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitWhileStmt(MISPLParser.WhileStmtContext ctx);
	/**
	 * Visit a parse tree produced by the {@code TryStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitTryStmt(MISPLParser.TryStmtContext ctx);
	/**
	 * Visit a parse tree produced by the {@code ThrowStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitThrowStmt(MISPLParser.ThrowStmtContext ctx);
	/**
	 * Visit a parse tree produced by the {@code ForeachStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitForeachStmt(MISPLParser.ForeachStmtContext ctx);
	/**
	 * Visit a parse tree produced by the {@code BreakStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitBreakStmt(MISPLParser.BreakStmtContext ctx);
	/**
	 * Visit a parse tree produced by the {@code ContinueStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitContinueStmt(MISPLParser.ContinueStmtContext ctx);
	/**
	 * Visit a parse tree produced by the {@code ReturnStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitReturnStmt(MISPLParser.ReturnStmtContext ctx);
	/**
	 * Visit a parse tree produced by the {@code ExprStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitExprStmt(MISPLParser.ExprStmtContext ctx);
	/**
	 * Visit a parse tree produced by the {@code EmptyStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitEmptyStmt(MISPLParser.EmptyStmtContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#functionDeclaration}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitFunctionDeclaration(MISPLParser.FunctionDeclarationContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#parameterList}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitParameterList(MISPLParser.ParameterListContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#varDeclaration}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitVarDeclaration(MISPLParser.VarDeclarationContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#typeName}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitTypeName(MISPLParser.TypeNameContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#assignmentStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitAssignmentStatement(MISPLParser.AssignmentStatementContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#assignableTarget}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitAssignableTarget(MISPLParser.AssignableTargetContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#assignableBase}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitAssignableBase(MISPLParser.AssignableBaseContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#assignSuffix}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitAssignSuffix(MISPLParser.AssignSuffixContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#memberName}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitMemberName(MISPLParser.MemberNameContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#ifStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitIfStatement(MISPLParser.IfStatementContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#whileStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitWhileStatement(MISPLParser.WhileStatementContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#tryStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitTryStatement(MISPLParser.TryStatementContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#catchClause}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitCatchClause(MISPLParser.CatchClauseContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#finallyClause}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitFinallyClause(MISPLParser.FinallyClauseContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#foreachStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitForeachStatement(MISPLParser.ForeachStatementContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#loopVariables}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitLoopVariables(MISPLParser.LoopVariablesContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#breakStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitBreakStatement(MISPLParser.BreakStatementContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#continueStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitContinueStatement(MISPLParser.ContinueStatementContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#throwStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitThrowStatement(MISPLParser.ThrowStatementContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#returnStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitReturnStatement(MISPLParser.ReturnStatementContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#expressionStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitExpressionStatement(MISPLParser.ExpressionStatementContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#emptyStatement}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitEmptyStatement(MISPLParser.EmptyStatementContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#expression}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitExpression(MISPLParser.ExpressionContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#ifExpression}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitIfExpression(MISPLParser.IfExpressionContext ctx);
	/**
	 * Visit a parse tree produced by the {@code AndExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitAndExpr(MISPLParser.AndExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code MulDivExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitMulDivExpr(MISPLParser.MulDivExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code ComparisonExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitComparisonExpr(MISPLParser.ComparisonExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code MemberOrMethodExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitMemberOrMethodExpr(MISPLParser.MemberOrMethodExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code PrimaryExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitPrimaryExpr(MISPLParser.PrimaryExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code NotExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitNotExpr(MISPLParser.NotExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code UnaryExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitUnaryExpr(MISPLParser.UnaryExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code AddSubExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitAddSubExpr(MISPLParser.AddSubExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code OrExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitOrExpr(MISPLParser.OrExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code IndexExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitIndexExpr(MISPLParser.IndexExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code LiteralExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitLiteralExpr(MISPLParser.LiteralExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code FunctionCallExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitFunctionCallExpr(MISPLParser.FunctionCallExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code IdentifierExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitIdentifierExpr(MISPLParser.IdentifierExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code ContextMemberExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitContextMemberExpr(MISPLParser.ContextMemberExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code ParenExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitParenExpr(MISPLParser.ParenExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code ArrayLiteralExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitArrayLiteralExpr(MISPLParser.ArrayLiteralExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code DictLiteralExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitDictLiteralExpr(MISPLParser.DictLiteralExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code LambdaExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitLambdaExpr(MISPLParser.LambdaExprContext ctx);
	/**
	 * Visit a parse tree produced by the {@code InvokeExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitInvokeExpr(MISPLParser.InvokeExprContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#functionName}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitFunctionName(MISPLParser.FunctionNameContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#argumentList}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitArgumentList(MISPLParser.ArgumentListContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#dictEntryList}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitDictEntryList(MISPLParser.DictEntryListContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#dictEntry}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitDictEntry(MISPLParser.DictEntryContext ctx);
	/**
	 * Visit a parse tree produced by the {@code StringLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitStringLit(MISPLParser.StringLitContext ctx);
	/**
	 * Visit a parse tree produced by the {@code NumberLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitNumberLit(MISPLParser.NumberLitContext ctx);
	/**
	 * Visit a parse tree produced by the {@code BoolLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitBoolLit(MISPLParser.BoolLitContext ctx);
	/**
	 * Visit a parse tree produced by the {@code UnknownLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitUnknownLit(MISPLParser.UnknownLitContext ctx);
	/**
	 * Visit a parse tree produced by the {@code NullLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitNullLit(MISPLParser.NullLitContext ctx);
	/**
	 * Visit a parse tree produced by {@link MISPLParser#booleanLiteral}.
	 * @param ctx the parse tree
	 * @return the visitor result
	 */
	T visitBooleanLiteral(MISPLParser.BooleanLiteralContext ctx);
}
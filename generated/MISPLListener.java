// Generated from MISPL.g4 by ANTLR 4.13.0
import org.antlr.v4.runtime.tree.ParseTreeListener;

/**
 * This interface defines a complete listener for a parse tree produced by
 * {@link MISPLParser}.
 */
public interface MISPLListener extends ParseTreeListener {
	/**
	 * Enter a parse tree produced by {@link MISPLParser#script}.
	 * @param ctx the parse tree
	 */
	void enterScript(MISPLParser.ScriptContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#script}.
	 * @param ctx the parse tree
	 */
	void exitScript(MISPLParser.ScriptContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#importStatement}.
	 * @param ctx the parse tree
	 */
	void enterImportStatement(MISPLParser.ImportStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#importStatement}.
	 * @param ctx the parse tree
	 */
	void exitImportStatement(MISPLParser.ImportStatementContext ctx);
	/**
	 * Enter a parse tree produced by the {@code VarDeclStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterVarDeclStmt(MISPLParser.VarDeclStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code VarDeclStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitVarDeclStmt(MISPLParser.VarDeclStmtContext ctx);
	/**
	 * Enter a parse tree produced by the {@code AssignStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterAssignStmt(MISPLParser.AssignStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code AssignStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitAssignStmt(MISPLParser.AssignStmtContext ctx);
	/**
	 * Enter a parse tree produced by the {@code IfStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterIfStmt(MISPLParser.IfStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code IfStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitIfStmt(MISPLParser.IfStmtContext ctx);
	/**
	 * Enter a parse tree produced by the {@code WhileStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterWhileStmt(MISPLParser.WhileStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code WhileStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitWhileStmt(MISPLParser.WhileStmtContext ctx);
	/**
	 * Enter a parse tree produced by the {@code TryStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterTryStmt(MISPLParser.TryStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code TryStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitTryStmt(MISPLParser.TryStmtContext ctx);
	/**
	 * Enter a parse tree produced by the {@code ThrowStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterThrowStmt(MISPLParser.ThrowStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code ThrowStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitThrowStmt(MISPLParser.ThrowStmtContext ctx);
	/**
	 * Enter a parse tree produced by the {@code ForeachStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterForeachStmt(MISPLParser.ForeachStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code ForeachStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitForeachStmt(MISPLParser.ForeachStmtContext ctx);
	/**
	 * Enter a parse tree produced by the {@code BreakStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterBreakStmt(MISPLParser.BreakStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code BreakStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitBreakStmt(MISPLParser.BreakStmtContext ctx);
	/**
	 * Enter a parse tree produced by the {@code ContinueStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterContinueStmt(MISPLParser.ContinueStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code ContinueStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitContinueStmt(MISPLParser.ContinueStmtContext ctx);
	/**
	 * Enter a parse tree produced by the {@code ReturnStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterReturnStmt(MISPLParser.ReturnStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code ReturnStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitReturnStmt(MISPLParser.ReturnStmtContext ctx);
	/**
	 * Enter a parse tree produced by the {@code ExprStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterExprStmt(MISPLParser.ExprStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code ExprStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitExprStmt(MISPLParser.ExprStmtContext ctx);
	/**
	 * Enter a parse tree produced by the {@code EmptyStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void enterEmptyStmt(MISPLParser.EmptyStmtContext ctx);
	/**
	 * Exit a parse tree produced by the {@code EmptyStmt}
	 * labeled alternative in {@link MISPLParser#statement}.
	 * @param ctx the parse tree
	 */
	void exitEmptyStmt(MISPLParser.EmptyStmtContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#functionDeclaration}.
	 * @param ctx the parse tree
	 */
	void enterFunctionDeclaration(MISPLParser.FunctionDeclarationContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#functionDeclaration}.
	 * @param ctx the parse tree
	 */
	void exitFunctionDeclaration(MISPLParser.FunctionDeclarationContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#parameterList}.
	 * @param ctx the parse tree
	 */
	void enterParameterList(MISPLParser.ParameterListContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#parameterList}.
	 * @param ctx the parse tree
	 */
	void exitParameterList(MISPLParser.ParameterListContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#varDeclaration}.
	 * @param ctx the parse tree
	 */
	void enterVarDeclaration(MISPLParser.VarDeclarationContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#varDeclaration}.
	 * @param ctx the parse tree
	 */
	void exitVarDeclaration(MISPLParser.VarDeclarationContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#typeName}.
	 * @param ctx the parse tree
	 */
	void enterTypeName(MISPLParser.TypeNameContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#typeName}.
	 * @param ctx the parse tree
	 */
	void exitTypeName(MISPLParser.TypeNameContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#assignmentStatement}.
	 * @param ctx the parse tree
	 */
	void enterAssignmentStatement(MISPLParser.AssignmentStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#assignmentStatement}.
	 * @param ctx the parse tree
	 */
	void exitAssignmentStatement(MISPLParser.AssignmentStatementContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#assignableTarget}.
	 * @param ctx the parse tree
	 */
	void enterAssignableTarget(MISPLParser.AssignableTargetContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#assignableTarget}.
	 * @param ctx the parse tree
	 */
	void exitAssignableTarget(MISPLParser.AssignableTargetContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#assignableBase}.
	 * @param ctx the parse tree
	 */
	void enterAssignableBase(MISPLParser.AssignableBaseContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#assignableBase}.
	 * @param ctx the parse tree
	 */
	void exitAssignableBase(MISPLParser.AssignableBaseContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#assignSuffix}.
	 * @param ctx the parse tree
	 */
	void enterAssignSuffix(MISPLParser.AssignSuffixContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#assignSuffix}.
	 * @param ctx the parse tree
	 */
	void exitAssignSuffix(MISPLParser.AssignSuffixContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#memberName}.
	 * @param ctx the parse tree
	 */
	void enterMemberName(MISPLParser.MemberNameContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#memberName}.
	 * @param ctx the parse tree
	 */
	void exitMemberName(MISPLParser.MemberNameContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#ifStatement}.
	 * @param ctx the parse tree
	 */
	void enterIfStatement(MISPLParser.IfStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#ifStatement}.
	 * @param ctx the parse tree
	 */
	void exitIfStatement(MISPLParser.IfStatementContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#whileStatement}.
	 * @param ctx the parse tree
	 */
	void enterWhileStatement(MISPLParser.WhileStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#whileStatement}.
	 * @param ctx the parse tree
	 */
	void exitWhileStatement(MISPLParser.WhileStatementContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#tryStatement}.
	 * @param ctx the parse tree
	 */
	void enterTryStatement(MISPLParser.TryStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#tryStatement}.
	 * @param ctx the parse tree
	 */
	void exitTryStatement(MISPLParser.TryStatementContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#catchClause}.
	 * @param ctx the parse tree
	 */
	void enterCatchClause(MISPLParser.CatchClauseContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#catchClause}.
	 * @param ctx the parse tree
	 */
	void exitCatchClause(MISPLParser.CatchClauseContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#finallyClause}.
	 * @param ctx the parse tree
	 */
	void enterFinallyClause(MISPLParser.FinallyClauseContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#finallyClause}.
	 * @param ctx the parse tree
	 */
	void exitFinallyClause(MISPLParser.FinallyClauseContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#foreachStatement}.
	 * @param ctx the parse tree
	 */
	void enterForeachStatement(MISPLParser.ForeachStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#foreachStatement}.
	 * @param ctx the parse tree
	 */
	void exitForeachStatement(MISPLParser.ForeachStatementContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#loopVariables}.
	 * @param ctx the parse tree
	 */
	void enterLoopVariables(MISPLParser.LoopVariablesContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#loopVariables}.
	 * @param ctx the parse tree
	 */
	void exitLoopVariables(MISPLParser.LoopVariablesContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#breakStatement}.
	 * @param ctx the parse tree
	 */
	void enterBreakStatement(MISPLParser.BreakStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#breakStatement}.
	 * @param ctx the parse tree
	 */
	void exitBreakStatement(MISPLParser.BreakStatementContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#continueStatement}.
	 * @param ctx the parse tree
	 */
	void enterContinueStatement(MISPLParser.ContinueStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#continueStatement}.
	 * @param ctx the parse tree
	 */
	void exitContinueStatement(MISPLParser.ContinueStatementContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#throwStatement}.
	 * @param ctx the parse tree
	 */
	void enterThrowStatement(MISPLParser.ThrowStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#throwStatement}.
	 * @param ctx the parse tree
	 */
	void exitThrowStatement(MISPLParser.ThrowStatementContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#returnStatement}.
	 * @param ctx the parse tree
	 */
	void enterReturnStatement(MISPLParser.ReturnStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#returnStatement}.
	 * @param ctx the parse tree
	 */
	void exitReturnStatement(MISPLParser.ReturnStatementContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#expressionStatement}.
	 * @param ctx the parse tree
	 */
	void enterExpressionStatement(MISPLParser.ExpressionStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#expressionStatement}.
	 * @param ctx the parse tree
	 */
	void exitExpressionStatement(MISPLParser.ExpressionStatementContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#emptyStatement}.
	 * @param ctx the parse tree
	 */
	void enterEmptyStatement(MISPLParser.EmptyStatementContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#emptyStatement}.
	 * @param ctx the parse tree
	 */
	void exitEmptyStatement(MISPLParser.EmptyStatementContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#expression}.
	 * @param ctx the parse tree
	 */
	void enterExpression(MISPLParser.ExpressionContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#expression}.
	 * @param ctx the parse tree
	 */
	void exitExpression(MISPLParser.ExpressionContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#ifExpression}.
	 * @param ctx the parse tree
	 */
	void enterIfExpression(MISPLParser.IfExpressionContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#ifExpression}.
	 * @param ctx the parse tree
	 */
	void exitIfExpression(MISPLParser.IfExpressionContext ctx);
	/**
	 * Enter a parse tree produced by the {@code AndExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void enterAndExpr(MISPLParser.AndExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code AndExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void exitAndExpr(MISPLParser.AndExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code MulDivExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void enterMulDivExpr(MISPLParser.MulDivExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code MulDivExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void exitMulDivExpr(MISPLParser.MulDivExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code ComparisonExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void enterComparisonExpr(MISPLParser.ComparisonExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code ComparisonExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void exitComparisonExpr(MISPLParser.ComparisonExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code MemberOrMethodExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void enterMemberOrMethodExpr(MISPLParser.MemberOrMethodExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code MemberOrMethodExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void exitMemberOrMethodExpr(MISPLParser.MemberOrMethodExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code PrimaryExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void enterPrimaryExpr(MISPLParser.PrimaryExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code PrimaryExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void exitPrimaryExpr(MISPLParser.PrimaryExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code NotExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void enterNotExpr(MISPLParser.NotExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code NotExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void exitNotExpr(MISPLParser.NotExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code UnaryExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void enterUnaryExpr(MISPLParser.UnaryExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code UnaryExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void exitUnaryExpr(MISPLParser.UnaryExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code AddSubExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void enterAddSubExpr(MISPLParser.AddSubExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code AddSubExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void exitAddSubExpr(MISPLParser.AddSubExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code OrExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void enterOrExpr(MISPLParser.OrExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code OrExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void exitOrExpr(MISPLParser.OrExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code IndexExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void enterIndexExpr(MISPLParser.IndexExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code IndexExpr}
	 * labeled alternative in {@link MISPLParser#logicExpr}.
	 * @param ctx the parse tree
	 */
	void exitIndexExpr(MISPLParser.IndexExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code LiteralExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void enterLiteralExpr(MISPLParser.LiteralExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code LiteralExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void exitLiteralExpr(MISPLParser.LiteralExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code FunctionCallExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void enterFunctionCallExpr(MISPLParser.FunctionCallExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code FunctionCallExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void exitFunctionCallExpr(MISPLParser.FunctionCallExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code IdentifierExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void enterIdentifierExpr(MISPLParser.IdentifierExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code IdentifierExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void exitIdentifierExpr(MISPLParser.IdentifierExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code ContextMemberExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void enterContextMemberExpr(MISPLParser.ContextMemberExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code ContextMemberExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void exitContextMemberExpr(MISPLParser.ContextMemberExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code ParenExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void enterParenExpr(MISPLParser.ParenExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code ParenExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void exitParenExpr(MISPLParser.ParenExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code ArrayLiteralExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void enterArrayLiteralExpr(MISPLParser.ArrayLiteralExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code ArrayLiteralExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void exitArrayLiteralExpr(MISPLParser.ArrayLiteralExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code DictLiteralExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void enterDictLiteralExpr(MISPLParser.DictLiteralExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code DictLiteralExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void exitDictLiteralExpr(MISPLParser.DictLiteralExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code LambdaExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void enterLambdaExpr(MISPLParser.LambdaExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code LambdaExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void exitLambdaExpr(MISPLParser.LambdaExprContext ctx);
	/**
	 * Enter a parse tree produced by the {@code InvokeExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void enterInvokeExpr(MISPLParser.InvokeExprContext ctx);
	/**
	 * Exit a parse tree produced by the {@code InvokeExpr}
	 * labeled alternative in {@link MISPLParser#primary}.
	 * @param ctx the parse tree
	 */
	void exitInvokeExpr(MISPLParser.InvokeExprContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#functionName}.
	 * @param ctx the parse tree
	 */
	void enterFunctionName(MISPLParser.FunctionNameContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#functionName}.
	 * @param ctx the parse tree
	 */
	void exitFunctionName(MISPLParser.FunctionNameContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#argumentList}.
	 * @param ctx the parse tree
	 */
	void enterArgumentList(MISPLParser.ArgumentListContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#argumentList}.
	 * @param ctx the parse tree
	 */
	void exitArgumentList(MISPLParser.ArgumentListContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#dictEntryList}.
	 * @param ctx the parse tree
	 */
	void enterDictEntryList(MISPLParser.DictEntryListContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#dictEntryList}.
	 * @param ctx the parse tree
	 */
	void exitDictEntryList(MISPLParser.DictEntryListContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#dictEntry}.
	 * @param ctx the parse tree
	 */
	void enterDictEntry(MISPLParser.DictEntryContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#dictEntry}.
	 * @param ctx the parse tree
	 */
	void exitDictEntry(MISPLParser.DictEntryContext ctx);
	/**
	 * Enter a parse tree produced by the {@code StringLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 */
	void enterStringLit(MISPLParser.StringLitContext ctx);
	/**
	 * Exit a parse tree produced by the {@code StringLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 */
	void exitStringLit(MISPLParser.StringLitContext ctx);
	/**
	 * Enter a parse tree produced by the {@code NumberLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 */
	void enterNumberLit(MISPLParser.NumberLitContext ctx);
	/**
	 * Exit a parse tree produced by the {@code NumberLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 */
	void exitNumberLit(MISPLParser.NumberLitContext ctx);
	/**
	 * Enter a parse tree produced by the {@code BoolLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 */
	void enterBoolLit(MISPLParser.BoolLitContext ctx);
	/**
	 * Exit a parse tree produced by the {@code BoolLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 */
	void exitBoolLit(MISPLParser.BoolLitContext ctx);
	/**
	 * Enter a parse tree produced by the {@code UnknownLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 */
	void enterUnknownLit(MISPLParser.UnknownLitContext ctx);
	/**
	 * Exit a parse tree produced by the {@code UnknownLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 */
	void exitUnknownLit(MISPLParser.UnknownLitContext ctx);
	/**
	 * Enter a parse tree produced by the {@code NullLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 */
	void enterNullLit(MISPLParser.NullLitContext ctx);
	/**
	 * Exit a parse tree produced by the {@code NullLit}
	 * labeled alternative in {@link MISPLParser#literal}.
	 * @param ctx the parse tree
	 */
	void exitNullLit(MISPLParser.NullLitContext ctx);
	/**
	 * Enter a parse tree produced by {@link MISPLParser#booleanLiteral}.
	 * @param ctx the parse tree
	 */
	void enterBooleanLiteral(MISPLParser.BooleanLiteralContext ctx);
	/**
	 * Exit a parse tree produced by {@link MISPLParser#booleanLiteral}.
	 * @param ctx the parse tree
	 */
	void exitBooleanLiteral(MISPLParser.BooleanLiteralContext ctx);
}
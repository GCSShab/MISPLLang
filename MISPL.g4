// TONDEUR, Hervé, copyleft (c) 2027
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

grammar MISPL;

// Requires ANTLR 4.10+ (tested target: ANTLR 4.13.x).
// All keywords and identifiers are matched case-insensitively.
options {
    caseInsensitive = true;
}

// =============================================================================
// Parser Rules
// =============================================================================

script
    : (functionDeclaration | importStatement | statement)* EOF
    ;

importStatement
    : IMPORT STRING_LITERAL SEMI
    ;

statement
    : varDeclaration        # VarDeclStmt
    | assignmentStatement   # AssignStmt
    | ifStatement           # IfStmt
    | whileStatement        # WhileStmt
    | tryStatement          # TryStmt
    | throwStatement        # ThrowStmt
    | foreachStatement      # ForeachStmt
    | breakStatement        # BreakStmt
    | continueStatement     # ContinueStmt
    | returnStatement       # ReturnStmt
    | expressionStatement   # ExprStmt
    | emptyStatement        # EmptyStmt
    ;

functionDeclaration
    : FUNCTION IDENTIFIER LPAREN parameterList? RPAREN statement* ENDFUNCTION SEMI?
    ;

parameterList
    : IDENTIFIER (COMMA IDENTIFIER)*
    ;

varDeclaration
    : typeName IDENTIFIER (COMMA IDENTIFIER)* SEMI
    ;

// Covers both primitive types (STRING, INTEGER, FRACTIONAL, LOGICAL, DATE,
// DATETIME, ENUMERATED) and any domain/object class name (Order, Result,
// Specimen, Ward, RP_PRINTER, etc.).
typeName
    : IDENTIFIER
    ;

assignmentStatement
    : assignableTarget ASSIGN expression SEMI
    ;

assignableTarget
    : assignableBase assignSuffix*
    ;

assignableBase
    : IDENTIFIER
    | DOT memberName
    | LPAREN expression RPAREN
    ;

assignSuffix
    : DOT memberName
    | LBRACK expression RBRACK
    ;

memberName
    : IDENTIFIER
    | FUNCTION
    | TRY
    | CATCH
    | ENDTRY
    | THROW
    | IMPORT
    | FOREACH
    | IN
    | BREAK
    | CONTINUE
    | FINALLY
    | WHEN
    | NULL
    ;

ifStatement
    : IF expression THEN statement* (ELSE statement*)? ENDIF SEMI
    ;

whileStatement
    : WHILE expression DO statement* DONE SEMI
    ;

tryStatement
    : TRY statement* catchClause* finallyClause? ENDTRY SEMI
    ;

catchClause
    : CATCH (LPAREN IDENTIFIER? RPAREN)? (WHEN expression)? statement*
    ;

finallyClause
    : FINALLY statement*
    ;

foreachStatement
    : FOREACH loopVariables IN expression DO statement* DONE SEMI
    ;

loopVariables
    : IDENTIFIER (COMMA IDENTIFIER)?
    ;

breakStatement
    : BREAK SEMI
    ;

continueStatement
    : CONTINUE SEMI
    ;

throwStatement
    : THROW expression? SEMI
    ;

returnStatement
    : RETURN expression? SEMI
    ;

// Uses logicExpr rather than expression so that a leading IF keyword always
// dispatches unambiguously to ifStatement (inline IF expressions remain
// available inside parentheses, assignments, returns, and call arguments).
expressionStatement
    : logicExpr SEMI
    ;

emptyStatement
    : SEMI
    ;

expression
    : ifExpression
    | logicExpr
    ;

ifExpression
    : IF expression THEN expression ELSE expression
    ;

// Operator precedence from highest (top) to lowest (bottom).
logicExpr
    : logicExpr DOT memberName (LPAREN argumentList? RPAREN)?               # MemberOrMethodExpr
    | logicExpr LBRACK expression RBRACK                                    # IndexExpr
    | op=(PLUS | MINUS) logicExpr                                           # UnaryExpr
    | logicExpr op=(STAR | SLASH) logicExpr                                 # MulDivExpr
    | logicExpr op=(PLUS | MINUS) logicExpr                                 # AddSubExpr
    | logicExpr op=(EQ | NEQ | LT | LE | GT | GE) logicExpr                 # ComparisonExpr
    | op=(NOT | BANG) logicExpr                                             # NotExpr
    | logicExpr AND logicExpr                                               # AndExpr
    | logicExpr OR logicExpr                                                # OrExpr
    | primary                                                               # PrimaryExpr
    ;

primary
    : literal                                                               # LiteralExpr
    | functionName LPAREN argumentList? RPAREN                              # FunctionCallExpr
    | IDENTIFIER                                                            # IdentifierExpr
    | DOT memberName (LPAREN argumentList? RPAREN)?                         # ContextMemberExpr
    | LPAREN expression RPAREN                                              # ParenExpr
    | LBRACK argumentList? RBRACK                                           # ArrayLiteralExpr
    | LBRACE dictEntryList? RBRACE                                          # DictLiteralExpr
    | FUNCTION LPAREN parameterList? RPAREN statement* ENDFUNCTION          # LambdaExpr
    | LPAREN expression RPAREN LPAREN argumentList? RPAREN                  # InvokeExpr
    ;

functionName
    : IDENTIFIER
    | THROW
    ;

argumentList
    : expression (COMMA expression)*
    ;

dictEntryList
    : dictEntry (COMMA dictEntry)*
    ;

dictEntry
    : expression COLON expression
    ;

literal
    : STRING_LITERAL                                                        # StringLit
    | NUMBER_LITERAL                                                        # NumberLit
    | booleanLiteral                                                        # BoolLit
    | QUESTION                                                              # UnknownLit
    | NULL                                                                  # NullLit
    ;

booleanLiteral
    : YES
    | NO
    | TRUE
    | FALSE
    ;

// =============================================================================
// Lexer Rules
// =============================================================================

// Keywords (case-insensitive via grammar options)
IF          : 'if' ;
THEN        : 'then' ;
ELSE        : 'else' ;
ENDIF       : 'endif' ;
WHILE       : 'while' ;
DO          : 'do' ;
DONE        : 'done' ;
RETURN      : 'return' ;
FUNCTION    : 'function' ;
ENDFUNCTION : 'endfunction' ;
TRY         : 'try' ;
CATCH       : 'catch' ;
ENDTRY      : 'endtry' ;
THROW       : 'throw' ;
IMPORT      : 'import' ;
FOREACH     : 'foreach' ;
IN          : 'in' ;
BREAK       : 'break' ;
CONTINUE    : 'continue' ;
FINALLY     : 'finally' ;
WHEN        : 'when' ;
NULL        : 'null' ;
AND         : 'and' ;
OR          : 'or' ;
NOT         : 'not' ;
YES         : 'yes' ;
NO          : 'no' ;
TRUE        : 'true' ;
FALSE       : 'false' ;

// Operators and punctuation
ASSIGN      : ':=' ;
NEQ         : '<>' ;
LE          : '<=' ;
GE          : '>=' ;
EQ          : '=' ;
LT          : '<' ;
GT          : '>' ;
PLUS        : '+' ;
MINUS       : '-' ;
STAR        : '*' ;
SLASH       : '/' ;
BANG        : '!' ;
QUESTION    : '?' ;
DOT         : '.' ;
COMMA       : ',' ;
SEMI        : ';' ;
LPAREN      : '(' ;
RPAREN      : ')' ;
LBRACK      : '[' ;
RBRACK      : ']' ;
LBRACE      : '{' ;
RBRACE      : '}' ;
COLON       : ':' ;

// Literals
// Double quotes are escaped by doubling (""). Backslashes are literal characters
// (commonly used in Windows paths and tag-delimited strings).
STRING_LITERAL
    : '"' ( '""' | ~["\r\n] )* '"'
    ;

// Supports integers, decimals, and leading-dot decimals (e.g. .9).
NUMBER_LITERAL
    : [0-9]+ ( '.' [0-9]+ )?
    | '.' [0-9]+
    ;

// Identifiers (case-insensitive via grammar options)
IDENTIFIER
    : [a-z_] [a-z0-9_]*
    ;

// Nested block comments: /* ... /* ... */ ... */
BLOCK_COMMENT
    : '/*' ( BLOCK_COMMENT | . )*? '*/' -> skip
    ;

// Whitespace
WS
    : [ \t\r\n\f]+ -> skip
    ;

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
    : (functionDeclaration | statement)* EOF
    ;

statement
    : varDeclaration        # VarDeclStmt
    | assignmentStatement   # AssignStmt
    | ifStatement           # IfStmt
    | whileStatement        # WhileStmt
    | tryStatement          # TryStmt
    | throwStatement        # ThrowStmt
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
    ;

ifStatement
    : IF expression THEN statement* (ELSE statement*)? ENDIF SEMI
    ;

whileStatement
    : WHILE expression DO statement* DONE SEMI
    ;

tryStatement
    : TRY statement* catchClause? ENDTRY SEMI
    ;

catchClause
    : CATCH (LPAREN IDENTIFIER? RPAREN)? statement*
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

%{
#include "implementation.hpp"
%}

%union 
{
    char *text;
    int	ival;
    // float fval;
    const char *branch;
};
// %type <text> expression
%token <text> ID
%token <ival> NUM
%token <text> REAL_LITERAL;
%token <text> STRING_LITERAL
%token ENDLINE
%token PRINT
%token PRINTLN
%token READ
%token IF ELSE
%token EQ NE LE GE
%type <branch> condition
%precedence THEN
%precedence ELSE
// %left '+' '-'
%left '*' '/'
// %right '='


%start program
%%
program
    : statement_list
    |
    ;
statement_list
    : statement_list statement
    | statement 
    ;
statement
    : expression ENDLINE { valueStack.pop(); }
    | assignment ENDLINE
    | command ENDLINE
    | if_statement
    | block
    ;
block
    : '{' statement_list '}'
    | '{' '}'
    ;
if_statement
    : if_begin statement %prec THEN { emitIfEnd(); }
    | if_begin statement else_begin statement{ emitIfEnd(); }
    ;
if_begin    
    : IF '(' condition ')' { emitConditionalJump($3); }
    ;
else_begin
    : ELSE { emitElse(); }
    ;
condition
    : expression EQ expression      { $$ = "=="; }
    | expression NE expression      { $$ = "!="; }
    | expression '<' expression     { $$ = "<"; }
    | expression '>' expression     { $$ = ">"; }
    | expression LE expression      { $$ = "<="; }
    | expression GE expression      { $$ = ">="; }
    | expression {
        Operand zero = (valueStack.top().type == DataType::REAL)
            ? Operand{OperandKind::CONSTANT, DataType::REAL, newRealConstant("0.0")}
            : Operand{OperandKind:: CONSTANT, DataType::INT, "0"};
        valueStack.push(zero);
        $$ = "!=";
    }
    ;
expression
	:expression '+' term	{ emitTriple("add"); }
	|expression '-' term	{ emitTriple("sub"); }
	|term		{std::println("Bison: wyrazenie pojedyncze");}
	;
term
	:term '*' factor	{ emitTriple("mul");}
	|term '/' factor	{ emitTriple("div");}
	|factor
	;
factor
	:ID	{
        Operand op{OperandKind::VARIABLE, getVariableType($1), $1};
        valueStack.push(op);
        free($1);
    } 
	| NUM {
        Operand op{OperandKind::CONSTANT, DataType::INT, std::to_string($1)};
        valueStack.push(op);
    }
    | REAL_LITERAL {
        Operand op{OperandKind::CONSTANT, DataType::REAL, newRealConstant($1)};
        valueStack.push(op);
        free($1);
    }
    | STRING_LITERAL {
        Operand op{OperandKind::CONSTANT, DataType::STRING, newStringConstant($1)};
        valueStack.push(op);
        free($1);
    }
	|'(' expression ')'
	;
assignment
    : ID '=' expression {
        Operand value = valueStack.top();
        valueStack.pop();
        emitAssignment($1, value);
        free($1);
    }
    ;
command
    : PRINT '(' expression ')' {
        Operand value = valueStack.top();
        valueStack.pop();
        emitPrint(value);
    }
    | PRINTLN '(' expression ')' {
        Operand value = valueStack.top();
        valueStack.pop();
        emitPrintln(value);
    }
    | READ '(' ID ')' {
        emitRead($3);
        free($3);
    }
    ;

%%
int main(int argc, char *argv[])
{
	yyparse();
    std::ofstream outFile("code.asm");
    writeDataSection(outFile);

    outFile << ".text\n";
    outFile << "main:\n";
    for (auto &line : code)
    {
        if (line.back() == ':')
            outFile << line << "\n";
        else
            outFile << "\t" << line << "\n";
    }
    outFile << "\tli  $v0, 10\n\tsyscall\n";
    outFile.close();
    std::println("Saved to 'code.asm'");
	return 0;
}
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
%token PRINT PRINTLN READ
%token IF ELSE
%token FOR
%token INC DEC
%token INT_TYPE FLOAT_TYPE STRING_TYPE
%type <ival> type_name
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
    | %empty
    ;
statement_list
    : statement_list statement
    | statement 
    ;
statement
    : expression ENDLINE { valueStack.pop(); }
    | assignment ENDLINE
    | command ENDLINE
    | increment ENDLINE
    | declaration ENDLINE
    | if_statement
    | for_statement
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
for_statement
    : for_init_part for_condition_part for_inc_part statement { emitForEnd(); }
    ;
for_init_part
    : FOR '(' simple_statement ENDLINE { emitForStart(); }
    ;
for_condition_part
    : condition ENDLINE { emitForCondition($1); }
    | ENDLINE
    ;
for_inc_part
    : for_inc_begin simple_statement ')' { endForIncrement(); }
    ;
for_inc_begin
    : %empty { beginForIncrement(); }
    ;
simple_statement
    : assignment
    | increment
    | %empty
    ;
increment
    : ID INC { emitIncrement($1, "add"); free($1); }
    | ID DEC { emitIncrement($1, "sub"); free($1); }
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
	: expression '+' term	{ emitTriple("add"); }
	| expression '-' term	{ emitTriple("sub"); }
	| term		{ }
	;
term
	:term '*' factor	{ emitTriple("mul");}
	|term '/' factor	{ emitTriple("div");}
	|factor
	;
factor
	: ID	{
        Operand op{OperandKind::VARIABLE, getVariableType($1), $1};
        valueStack.push(op);
        free($1);
    } 
    | ID '[' expression ']' {
        emitArrayLoad($1);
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
	| '(' expression ')'
    | '(' type_name ')' factor  { emitCast(static_cast<DataType>($2)); }
    ;
declaration
    : type_name ID {
        emitDeclaration($2, static_cast<DataType>($1));
        free($2);
    }
    | type_name ID '=' expression {
        Operand value = valueStack.top();
        valueStack.pop();
        declareVariable($2, static_cast<DataType>($1));
        emitAssignment($2, value);
        free($2);
    }
    | type_name ID '[' NUM ']' {
        declareArray($2, static_cast<DataType>($1), $4);
        free($2);
    }
    ;
type_name
    :   INT_TYPE { $$ = static_cast<int>(DataType::INT); }
    |   FLOAT_TYPE { $$ = static_cast<int>(DataType::REAL); }
    |   STRING_TYPE { $$ = static_cast<int>(DataType::STRING); }
    ;
assignment
    : ID '=' expression {
        Operand value = valueStack.top();
        valueStack.pop();
        emitAssignment($1, value);
        free($1);
    }
    | ID '[' expression ']' '=' expression {
        emitArrayStore($1);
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
    std::println("Compiling...");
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
    outFile << "\tli  $v0, 10\n"
            << "\tsyscall\n";
    outFile.close();
    std::println("Saved to 'code.asm'");
	return 0;
}
%option noyywrap
%{
#include <stdlib.h>
#include <string.h>
#include "def.tab.hh"
#define INFILE_ERROR 1
#define OUTFILE_ERROR 2
extern int yylineno;
int yyerror(const char *, ...);
%}
%%
\+			{return '+';}
\*			{return '*';}
\(			{return '(';}
\)			{return ')';}
\/			{return '/';}
\-			{return '-';}
\^			{return '^';}
\=			{return '=';}
"++"       {return INC;}
"--"       {return DEC;}
";"       {return ENDLINE;}
0|[1-9][0-9]*		{
				// fprintf(yyout, "Flex %d: integer\n", yylineno);
				yylval.ival = atoi(yytext);
				return NUM;
			}
(0|[1-9][0-9]*)\.[0-9]+f {
                // fprintf(yyout, "Flex %d: real number\n", yylineno);
                // yylval.fval = atof(yytext);
                yylval.text = strdup(yytext);
                const size_t length = strlen(yylval.text);
                if (length > 0)
                    yylval.text[length - 1] = '\0';
                return REAL_LITERAL;
            }            
"print" {return PRINT; }
"println" {return PRINTLN;}    
"read" {return READ;  }
"if"        {return IF;}
"else"      {return ELSE;}
"for"       {return FOR;}
"int"       {return INT_TYPE;}
"float"     {return FLOAT_TYPE;}
"string"    {return STRING_TYPE;}
"=="        {return EQ;}
"!="        {return NE;}
"<="        {return LE;}
">="        {return GE;}
"<"         {return '<';}
">"         {return '>';}
"{"         {return '{';}
"}"         {return '}';}
"["         {return '[';}
"]"         {return ']';}
[A-Za-z_][A-Za-z0-9_]*	{
				// fprintf(yyout, "Flex %d: nazwa\n", yylineno);
				yylval.text = strdup(yytext);
				return ID;
			}
\"(\\.|[^"\\\n])*\" {
        // fprintf(yyout, "Flex %d: string literal\n", yylineno);
        yylval.text = strdup(yytext);
        return STRING_LITERAL;
}
[1-9]+[.]{2}		{}
\ |\t|\r			{;}
\n			{
    yylineno++;
    // return '\n';
}
.			{yyerror("Lexer error\n");}
%%
int yyerror(const char *msg,...)
{
	printf("%d: %s", yylineno, msg);
	exit(1);
}


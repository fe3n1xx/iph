#include "clex.h"
#include <stdio.h>

static const char* token_type_name(TokenType type) {
    switch (type) {
        case TOK_DIRECTIVE:  return "DIRECTIVE";
        case TOK_KW_RUN:     return "KW_RUN";
        case TOK_KW_AS:      return "KW_AS";
        case TOK_KW_NULL:    return "KW_NULL";
        case TOK_INT:        return "INT";
        case TOK_FLOAT:      return "FLOAT";
        case TOK_STRING:     return "STRING";
        case TOK_BOOL:       return "BOOL";
        case TOK_FILEPATH:   return "FILEPATH";
        case TOK_IDENT:      return "IDENT";
        case TOK_CUSTOM_SYM: return "CUSTOM_SYM";
        case TOK_LPAREN:     return "LPAREN";
        case TOK_RPAREN:     return "RPAREN";
        case TOK_LBRACE:     return "LBRACE";
        case TOK_RBRACE:     return "RBRACE";
        case TOK_SEMI:       return "SEMI";
        case TOK_COLON:      return "COLON";
        case TOK_COMMA:      return "COMMA";
        case TOK_PIPE:       return "PIPE";
        case TOK_DOT:        return "DOT";
        case TOK_EQUAL:      return "EQUAL";
        case TOK_PLUS:       return "PLUS";
        case TOK_MINUS:      return "MINUS";
        case TOK_STAR:       return "STAR";
        case TOK_SLASH:      return "SLASH";
        case TOK_EOF:        return "EOF";
        case TOK_ERROR:      return "ERROR";
        default:             return "UNKNOWN";
    }
}

int main(void) {
    const char* sample_iph =
        "#start i\n"
        "    #i <oop.biiphf>\n"
        "    #i <main.e.iph> as ext\n"
        "#end i\n"
        "\n"
        "#start d\n"
        "    /* Define initial variables */\n"
        "    #d num1 ##;\n"
        "    #d pi /3.14159/;\n"
        "    #d flag <<True>>;\n"
        "    #d dir </home/nm>;\n"
        "#end d\n"
        "\n"
        "run()iph\n"
        "\n"
        "#start f\n"
        "    #t (start: $, end: $, fName: person) {\n"
        "        name | \"\",\n"
        "        age | ##\n"
        "    };\n"
        "#end f\n"
        "\n"
        "#start c\n"
        "    p1 = $\"Jeffery\", #58#$;\n"
        "    num1.value = cl(#10# / #2#);\n"
        "    num1.deleteVariable();\n"
        "    num1 = NULL;\n"
        "#end c\n";

    Lexer lexer;
    clex_init(&lexer, sample_iph);

    printf("%-6s %-6s %-15s %s\n", "LINE", "COL", "TYPE", "LEXEME");
    printf("--------------------------------------------------\n");

    for (;;) {
        Token tok = clex_next_token(&lexer);
        printf("%-6d %-6d %-15s %.*s\n",
               tok.line,
               tok.col,
               token_type_name(tok.type),
               tok.length,
               tok.start);

        if (tok.type == TOK_EOF || tok.type == TOK_ERROR) {
            break;
        }
    }

    return 0;
}

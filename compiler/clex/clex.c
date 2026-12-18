#include "clex.h"
#include <ctype.h>
#include <string.h>

void clex_init(Lexer* lexer, const char* source) {
    lexer->start = source;
    lexer->current = source;
    lexer->line = 1;
    lexer->col = 1;
    lexer->token_start_col = 1;
    lexer->expect_value = 0;
}

static int is_at_end(Lexer* lexer) {
    return *lexer->current == '\0';
}

static char peek(Lexer* lexer) {
    return *lexer->current;
}

static char peek_next(Lexer* lexer) {
    if (is_at_end(lexer)) return '\0';
    return lexer->current[1];
}

static char advance(Lexer* lexer) {
    char c = *lexer->current++;
    if (c == '\n') {
        lexer->line++;
        lexer->col = 1;
    } else {
        lexer->col++;
    }
    return c;
}

static int match(Lexer* lexer, char expected) {
    if (is_at_end(lexer)) return 0;
    if (*lexer->current != expected) return 0;
    advance(lexer);
    return 1;
}

static Token make_token(Lexer* lexer, TokenType type) {
    Token token;
    token.type = type;
    token.start = lexer->start;
    token.length = (int)(lexer->current - lexer->start);
    token.line = lexer->line;
    token.col = lexer->token_start_col;
    return token;
}

static Token error_token(Lexer* lexer, const char* message) {
    Token token;
    token.type = TOK_ERROR;
    token.start = message;
    token.length = (int)strlen(message);
    token.line = lexer->line;
    token.col = lexer->token_start_col;
    return token;
}

static Token scan_raw_number(Lexer* lexer) {
    while (isdigit((unsigned char)peek(lexer))) {
        advance(lexer);
    }
    return make_token(lexer, TOK_RAW_NUM);
}

static void skip_whitespace_and_comments(Lexer* lexer) {
    for (;;) {
        char c = peek(lexer);
        switch (c) {
            case ' ':
            case '\r':
            case '\t':
            case '\n':
                advance(lexer);
                break;

            case '/':
                if (peek_next(lexer) == '*') {
                    advance(lexer); // consume '/'
                    advance(lexer); // consume '*'
                    while (!is_at_end(lexer)) {
                        if (peek(lexer) == '*' && peek_next(lexer) == '/') {
                            advance(lexer);
                            advance(lexer);
                            break;
                        }
                        advance(lexer);
                    }
                } else {
                    return;
                }
                break;

            default:
                return;
        }
    }
}

static TokenType check_keyword(Lexer* lexer, const char* keyword, TokenType type) {
    int len = (int)(lexer->current - lexer->start);
    if (len == (int)strlen(keyword) && strncmp(lexer->start, keyword, len) == 0) {
        return type;
    }
    return TOK_IDENT;
}

static Token scan_identifier(Lexer* lexer) {
    while (isalnum((unsigned char)peek(lexer)) || peek(lexer) == '_') {
        advance(lexer);
    }

    switch (lexer->start[0]) {
        case 'r':
            if (lexer->current - lexer->start == 3) return make_token(lexer, check_keyword(lexer, "run", TOK_KW_RUN));
            if (lexer->current - lexer->start == 6) return make_token(lexer, check_keyword(lexer, "return", TOK_KW_RETURN));
            break;
        case 'a': return make_token(lexer, check_keyword(lexer, "as", TOK_KW_AS));
        case 'N': return make_token(lexer, check_keyword(lexer, "NULL", TOK_KW_NULL));
        case 'i': return make_token(lexer, check_keyword(lexer, "if", TOK_KW_IF));
        case 'e': return make_token(lexer, check_keyword(lexer, "else", TOK_KW_ELSE));
    }

    return make_token(lexer, TOK_IDENT);
}

static Token scan_hash(Lexer* lexer) {
    char next = peek(lexer);

    // Empty integer: ##
    if (next == '#') {
        advance(lexer);
        return make_token(lexer, TOK_INT);
    }

    // Integer literal: #213# or #-5#
    if (isdigit((unsigned char)next) || (next == '-' && isdigit((unsigned char)peek_next(lexer)))) {
        if (next == '-') advance(lexer);
        while (isdigit((unsigned char)peek(lexer))) {
            advance(lexer);
        }
        if (peek(lexer) != '#') {
            return error_token(lexer, "Unterminated integer literal (expected closing '#')");
        }
        advance(lexer);
        return make_token(lexer, TOK_INT);
    }

    // Directive: #start, #end, #skip, #d, #f, #ct, #i, #global, #repeat
    if (isalpha((unsigned char)next)) {
        while (isalpha((unsigned char)peek(lexer))) {
            advance(lexer);
        }
        return make_token(lexer, TOK_DIRECTIVE);
    }

    return error_token(lexer, "Unexpected character after '#'");
}

static Token scan_string(Lexer* lexer) {
    while (!is_at_end(lexer) && peek(lexer) != '"') {
        if (peek(lexer) == '\\' && peek_next(lexer) != '\0') {
            advance(lexer);
        }
        advance(lexer);
    }

    if (is_at_end(lexer)) {
        return error_token(lexer, "Unterminated string literal");
    }

    advance(lexer); // consume closing '"'
    return make_token(lexer, TOK_STRING);
}

static Token scan_slash(Lexer* lexer) {
    if (!lexer->expect_value) {
        return make_token(lexer, TOK_SLASH);
    }

    // Empty float: //
    if (peek(lexer) == '/') {
        advance(lexer);
        return make_token(lexer, TOK_FLOAT);
    }

    // Float literal: /3.14159/ or /-0.5/
    if (peek(lexer) == '-') advance(lexer);
    int has_digits = 0;
    while (isdigit((unsigned char)peek(lexer)) || peek(lexer) == '.') {
        if (isdigit((unsigned char)peek(lexer))) has_digits = 1;
        advance(lexer);
    }

    if (!has_digits || peek(lexer) != '/') {
        return error_token(lexer, "Malformed or unterminated float literal (expected closing '/')");
    }

    advance(lexer); // consume closing '/'
    return make_token(lexer, TOK_FLOAT);
}

static Token scan_angle(Lexer* lexer) {
    char next = peek(lexer);

    // Boolean literal: <<True>> or <<False>>
    if (next == '<') {
        advance(lexer);
        while (!is_at_end(lexer) && isalpha((unsigned char)peek(lexer))) {
            advance(lexer);
        }
        if (peek(lexer) != '>' || peek_next(lexer) != '>') {
            return error_token(lexer, "Unterminated boolean literal (expected '>>')");
        }
        advance(lexer);
        advance(lexer);

        int len = (int)(lexer->current - lexer->start);
        if (!((len == 8 && strncmp(lexer->start, "<<True>>", 8) == 0) ||
              (len == 9 && strncmp(lexer->start, "<<False>>", 9) == 0))) {
            return error_token(lexer, "Boolean literal must be <<True>> or <<False>>");
        }
        return make_token(lexer, TOK_BOOL);
    }

    // FilePath literal (</home/nm>) OR Include filename (<oop.biiphf>, <main.e.iph>)
    if (next == '/' || isalpha((unsigned char)next) || next == '_' || next == '.') {
        while (!is_at_end(lexer) && peek(lexer) != '>' && peek(lexer) != '\n') {
            advance(lexer);
        }
        if (peek(lexer) != '>') {
            return error_token(lexer, "Unterminated filepath/include literal (expected closing '>')");
        }
        advance(lexer);
        return make_token(lexer, TOK_FILEPATH);
    }

    if (match(lexer, '=')) {
        return make_token(lexer, TOK_LT_EQ);
    }
    return make_token(lexer, TOK_LT);
}

static void update_expect_value(Lexer* lexer, TokenType type) {
    switch (type) {
        case TOK_KW_RETURN:
        case TOK_EQUAL:
        case TOK_EQ_EQ:
        case TOK_BANG_EQ:
        case TOK_LT:
        case TOK_LT_EQ:
        case TOK_GT:
        case TOK_GT_EQ:
        case TOK_AND:
        case TOK_OR:
        case TOK_LPAREN:
        case TOK_LBRACKET:
        case TOK_COMMA:
        case TOK_PIPE:
        case TOK_COLON:
        case TOK_DOUBLE_COLON:
        case TOK_PLUS:
        case TOK_MINUS:
        case TOK_STAR:
        case TOK_SLASH:
            lexer->expect_value = 1;
            break;

        case TOK_IDENT:
            if (lexer->after_def) {
                lexer->expect_value = 1;
                lexer->after_def = 0;
            } else {
                lexer->expect_value = 0;
            }
            break;

        case TOK_DIRECTIVE:
            if (lexer->current - lexer->start == 2 && strncmp(lexer->start, "#d", 2) == 0) {
                lexer->expect_value = 1;
                lexer->after_def = 1;
            } else {
                lexer->expect_value = 0;
                lexer->after_def = 0;
            }
            break;

        default:
            lexer->expect_value = 0;
            break;
    }
}


Token clex_next_token(Lexer* lexer) {
    skip_whitespace_and_comments(lexer);

    lexer->start = lexer->current;
    lexer->token_start_col = lexer->col;

    if (is_at_end(lexer)) {
        return make_token(lexer, TOK_EOF);
    }

    char c = advance(lexer);
    Token tok;

    if (isalpha((unsigned char)c) || c == '_') {
        tok = scan_identifier(lexer);
    } else if (isdigit((unsigned char)c)) {
        tok = scan_raw_number(lexer);
    } else if (c == '#') {
        tok = scan_hash(lexer);
    } else if (c == '"') {
        tok = scan_string(lexer);
    } else if (c == '/') {
        tok = scan_slash(lexer);
    } else if (c == '<') {
        tok = scan_angle(lexer);
    } else {
        switch (c) {
            case '(': tok = make_token(lexer, TOK_LPAREN); break;
            case ')': tok = make_token(lexer, TOK_RPAREN); break;
            case '{': tok = make_token(lexer, TOK_LBRACE); break;
            case '}': tok = make_token(lexer, TOK_RBRACE); break;
            case '[': tok = make_token(lexer, TOK_LBRACKET); break;
            case ']': tok = make_token(lexer, TOK_RBRACKET); break;
            case ';': tok = make_token(lexer, TOK_SEMI); break;
            case ':': tok = make_token(lexer, match(lexer, ':') ? TOK_DOUBLE_COLON : TOK_COLON); break;
            case ',': tok = make_token(lexer, match(lexer, ',') ? TOK_DOUBLE_COMMA : TOK_COMMA); break;
            case '|': tok = make_token(lexer, match(lexer, '|') ? TOK_OR : TOK_PIPE); break;
            case '&':
                tok = match(lexer, '&') ? make_token(lexer, TOK_AND)
                                        : error_token(lexer, "Expected '&&'");
                break;
            case '=': tok = make_token(lexer, match(lexer, '=') ? TOK_EQ_EQ : TOK_EQUAL); break;
            case '!': tok = make_token(lexer, match(lexer, '=') ? TOK_BANG_EQ : TOK_BANG); break;
            case '>': tok = make_token(lexer, match(lexer, '=') ? TOK_GT_EQ : TOK_GT); break;
            case '.': tok = make_token(lexer, TOK_DOT); break;
            case '+': tok = make_token(lexer, TOK_PLUS); break;
            case '-': tok = make_token(lexer, TOK_MINUS); break;
            case '*': tok = make_token(lexer, TOK_STAR); break;
            default:
                if (isprint((unsigned char)c)) {
                    tok = make_token(lexer, TOK_CUSTOM_SYM);
                } else {
                    tok = error_token(lexer, "Unrecognized character");
                }
                break;
        }
    }

    update_expect_value(lexer, tok.type);
    return tok;
}

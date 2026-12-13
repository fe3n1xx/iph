#include "cparse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ==========================================
// 1. ERROR REPORTING & TOKEN STREAM HELPERS
// ==========================================

static void error_at(Parser* parser, Token* token, const char* message) {
    if (parser->panic_mode) return;
    parser->panic_mode = 1;
    parser->had_error = 1;

    fprintf(stderr, "[Line %d, Col %d] Parse Error", token->line, token->col);
    if (token->type == TOK_EOF) {
        fprintf(stderr, " at end of file");
    } else if (token->type != TOK_ERROR) {
        fprintf(stderr, " at '%.*s'", token->length, token->start);
    }
    fprintf(stderr, ": %s\n", message);
}

static void error_current(Parser* parser, const char* message) {
    error_at(parser, &parser->current, message);
}

static void advance(Parser* parser) {
    parser->previous = parser->current;
    for (;;) {
        parser->current = clex_next_token(parser->lexer);
        if (parser->current.type != TOK_ERROR) break;
        error_current(parser, parser->current.start);
    }
}

static int check(Parser* parser, TokenType type) {
    return parser->current.type == type;
}

// Check if current token is a specific #directive (e.g., "#start", "#d", "#skip")
static int check_directive(Parser* parser, const char* dir_text) {
    if (parser->current.type != TOK_DIRECTIVE) return 0;
    int len = (int)strlen(dir_text);
    return parser->current.length == len &&
           strncmp(parser->current.start, dir_text, len) == 0;
}

// Check if current token is a specific identifier (e.g., section letter "i", "d", "f", "c")
static int check_ident(Parser* parser, const char* text) {
    if (parser->current.type != TOK_IDENT) return 0;
    int len = (int)strlen(text);
    return parser->current.length == len &&
           strncmp(parser->current.start, text, len) == 0;
}

static int match(Parser* parser, TokenType type) {
    if (!check(parser, type)) return 0;
    advance(parser);
    return 1;
}

static void consume(Parser* parser, TokenType type, const char* message) {
    if (parser->current.type == type) {
        advance(parser);
        return;
    }
    error_current(parser, message);
}

// Enforce IPH rule: statements inside #start ... #end must be indented (col > 1)
static void require_indented(Parser* parser) {
    if (parser->current.col <= 1) {
        error_current(parser, "Code inside #start and #end blocks must be indented.");
    }
}

// Map an empty/sample literal token (##, //, "", <<>>, </>) to its IphDataType
static IphDataType token_to_data_type(Token tok) {
    switch (tok.type) {
        case TOK_INT:      return IPH_TYPE_INT;
        case TOK_FLOAT:    return IPH_TYPE_FLOAT;
        case TOK_STRING:   return IPH_TYPE_STRING;
        case TOK_BOOL:     return IPH_TYPE_BOOL;
        case TOK_FILEPATH: return IPH_TYPE_FILEPATH;
        case TOK_KW_NULL:  return IPH_TYPE_NULL;
        default:           return IPH_TYPE_UNKNOWN;
    }
}

void cparse_init(Parser* parser, Lexer* lexer) {
    parser->lexer = lexer;
    parser->had_error = 0;
    parser->panic_mode = 0;
    parser->registered_types = NULL;
    parser->registered_type_count = 0;
    advance(parser); // Prime the first token into parser->current
}

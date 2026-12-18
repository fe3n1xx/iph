#ifndef CLEX_H
#define CLEX_H

// All distinct token types in IPH
typedef enum {
    // Directives & Keywords
    TOK_DIRECTIVE,    // #start, #end, #skip, #d, #f, #ct, #i, #global, #repeat
    TOK_KW_RUN,       // run
    TOK_KW_AS,        // as
    TOK_KW_NULL,      // NULL
    TOK_KW_IF,        // if
    TOK_KW_ELSE,      // else
    TOK_KW_RETURN,    // return

    // Literals
    TOK_INT,          // #213# or ##
    TOK_RAW_NUM,      // 2, 10 (used in #repeat counts & ::1:...:: steps)
    TOK_FLOAT,        // /3.14159/ or //
    TOK_STRING,       // "Hello" or ""
    TOK_BOOL,         // <<True>> or <<False>>
    TOK_FILEPATH,     // </home/nm> or <oop.biiphf>

    // Identifiers & Custom Type Delimiters
    TOK_IDENT,        // variable/function names
    TOK_CUSTOM_SYM,   // single custom markers like $

    // Multi-char & Single-char Punctuation
    TOK_LPAREN,       // (
    TOK_RPAREN,       // )
    TOK_LBRACE,       // {
    TOK_RBRACE,       // }
    TOK_LBRACKET,     // [
    TOK_RBRACKET,     // ]
    TOK_SEMI,         // ;
    TOK_COLON,        // :
    TOK_DOUBLE_COLON, // ::
    TOK_COMMA,        // ,
    TOK_DOUBLE_COMMA, // ,,
    TOK_PIPE,         // |
    TOK_DOT,          // .

    // Operators & Comparisons
    TOK_EQUAL,        // =
    TOK_EQ_EQ,        // ==
    TOK_BANG,         // !
    TOK_BANG_EQ,      // !=
    TOK_LT,           // <
    TOK_LT_EQ,        // <=
    TOK_GT,           // >
    TOK_GT_EQ,        // >=
    TOK_AND,          // &&
    TOK_OR,           // ||
    TOK_PLUS,         // +
    TOK_MINUS,        // -
    TOK_STAR,         // *
    TOK_SLASH,        // /

    // Control
    TOK_EOF,
    TOK_ERROR
} TokenType;


typedef struct {
    TokenType type;
    const char* start; // Points directly into the source buffer
    int length;        // Length of the token text
    int line;          // Line number for error reporting
    int col;           // Column number to enforce #start/#end indentation
} Token;

typedef struct {
    const char* start;   // Start of the current token being scanned
    const char* current; // Current character cursor
    int line;            // Current line (1-indexed)
    int col;             // Current column (1-indexed)
    int token_start_col; // Column where the current token began
    int expect_value;    // Context flag: 1 if '/' should start a float literal
    int after_def;
} Lexer;

// Functions
void clex_init(Lexer* lexer, const char* source);
Token clex_next_token(Lexer* lexer);

#endif

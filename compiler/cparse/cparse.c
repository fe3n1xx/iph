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

void cparse_register_custom_type(Parser* parser, CustomTypeNode ct) {
    parser->registered_types = (CustomTypeNode*)realloc(
        parser->registered_types,
        sizeof(CustomTypeNode) * (size_t)(parser->registered_type_count + 1)
    );
    parser->registered_types[parser->registered_type_count++] = ct;
}


// ==========================================
// 2. EXPRESSION PARSING
// ==========================================

static Expr* parse_expression(Parser* parser);

static Expr* alloc_expr(ExprKind kind, int line) {
    Expr* expr = (Expr*)calloc(1, sizeof(Expr));
    if (!expr) {
        fprintf(stderr, "Fatal: Out of memory allocating Expr\n");
        exit(1);
    }
    expr->kind = kind;
    expr->line = line;
    return expr;
}

// Look up a registered #ct custom type by its starting symbol (e.g., '$')
static CustomTypeNode* find_custom_type_by_start(Parser* parser, char sym) {
    for (int i = 0; i < parser->registered_type_count; i++) {
        if (parser->registered_types[i].start_sym == sym) {
            return &parser->registered_types[i];
        }
    }
    return NULL;
}

static int tok_equals(Token tok, const char* str);

// Primary expressions: literals, identifiers, cl(...), (grouped), and $custom$ literals
static Expr* parse_primary(Parser* parser) {
    if (match(parser, TOK_INT) || match(parser, TOK_RAW_NUM) ||
        match(parser, TOK_FLOAT) || match(parser, TOK_STRING) ||
        match(parser, TOK_BOOL) || match(parser, TOK_FILEPATH) ||
        match(parser, TOK_KW_NULL)) {
        Expr* expr = alloc_expr(EXPR_LITERAL, parser->previous.line);
        expr->as.literal.token = parser->previous;
        expr->as.literal.val_type = token_to_data_type(parser->previous);
        if (parser->previous.type == TOK_RAW_NUM) {
            expr->as.literal.val_type = IPH_TYPE_INT;
        }
        return expr;
    }

    // Array literal: [1, 2, 3] or ["a", "b"]
    if (match(parser, TOK_LBRACKET)) {
        int line = parser->previous.line;
        Expr* arr = alloc_expr(EXPR_ARRAY_LIT, line);
        arr->as.array_lit.elements = NULL;
        arr->as.array_lit.count = 0;

        if (!check(parser, TOK_RBRACKET)) {
            do {
                Expr* elem = parse_expression(parser);
                arr->as.array_lit.elements = (Expr**)realloc(
                    arr->as.array_lit.elements,
                    sizeof(Expr*) * (size_t)(arr->as.array_lit.count + 1)
                );
                arr->as.array_lit.elements[arr->as.array_lit.count++] = elem;
            } while (match(parser, TOK_COMMA));
        }
        consume(parser, TOK_RBRACKET, "Expected ']' after array elements.");
        return arr;
    }

    // Custom Type Literal: $"Jeffery", #58#$
    if (match(parser, TOK_CUSTOM_SYM)) {
        Token start_tok = parser->previous;
        char start_char = start_tok.start[0];
        CustomTypeNode* ct = find_custom_type_by_start(parser, start_char);
        if (!ct) {
            error_at(parser, &start_tok, "Unregistered custom type start delimiter.");
            return alloc_expr(EXPR_LITERAL, start_tok.line);
        }

        Expr* expr = alloc_expr(EXPR_CUSTOM_LIT, start_tok.line);
        expr->as.custom_lit.start_sym = ct->start_sym;
        expr->as.custom_lit.end_sym = ct->end_sym;
        expr->as.custom_lit.type_name = ct->type_name;
        expr->as.custom_lit.fields = NULL;
        expr->as.custom_lit.field_count = 0;

        if (!check(parser, TOK_CUSTOM_SYM) || parser->current.start[0] != ct->end_sym) {
            do {
                Expr* field_val = parse_expression(parser);
                expr->as.custom_lit.fields = (Expr**)realloc(
                    expr->as.custom_lit.fields,
                    sizeof(Expr*) * (size_t)(expr->as.custom_lit.field_count + 1)
                );
                expr->as.custom_lit.fields[expr->as.custom_lit.field_count++] = field_val;
            } while (match(parser, TOK_COMMA));
        }

        if (!check(parser, TOK_CUSTOM_SYM) || parser->current.start[0] != ct->end_sym) {
            error_current(parser, "Expected closing custom type delimiter.");
        } else {
            advance(parser);
        }
        return expr;
    }

    // Identifiers & cl(...)
    if (match(parser, TOK_IDENT)) {
        Token id = parser->previous;
        if (id.length == 2 && strncmp(id.start, "cl", 2) == 0 && match(parser, TOK_LPAREN)) {
            Expr* expr = alloc_expr(EXPR_CL, id.line);
            expr->as.cl.inner = parse_expression(parser);
            consume(parser, TOK_RPAREN, "Expected ')' after cl(...) expression.");
            return expr;
        }
        Expr* expr = alloc_expr(EXPR_IDENT, id.line);
        expr->as.ident.name = id;
        return expr;
    }

    // Parenthesized expression
    if (match(parser, TOK_LPAREN)) {
        Expr* inner = parse_expression(parser);
        consume(parser, TOK_RPAREN, "Expected ')' after expression.");
        return inner;
    }

    error_current(parser, "Expected expression.");
    advance(parser);
    return alloc_expr(EXPR_LITERAL, parser->previous.line);
}

static Expr* parse_postfix(Parser* parser) {
    Expr* expr = parse_primary(parser);

    for (;;) {
        if (check(parser, TOK_LPAREN)) {
            // Leave variable metadata methods for statement parser
            if (expr->kind == EXPR_PROP_ACCESS &&
                (tok_equals(expr->as.prop.property, "deleteVariable") ||
                 tok_equals(expr->as.prop.property, "addVariableArray"))) {
                break;
            }

            advance(parser); // consume '('

            // Method call on an object (e.g., myFile.openf(), myFile.appendf("Text"))
            if (expr->kind == EXPR_PROP_ACCESS) {
                Expr* receiver = expr->as.prop.object;
                Token method_name = expr->as.prop.property;
                int line = expr->line;
                free(expr);

                Expr* call = alloc_expr(EXPR_CALL, line);
                call->as.call.callee = method_name;
                call->as.call.receiver = receiver;
                call->as.call.args = NULL;
                call->as.call.arg_count = 0;

                if (!check(parser, TOK_RPAREN)) {
                    do {
                        Expr* arg = parse_expression(parser);
                        call->as.call.args = (Expr**)realloc(
                            call->as.call.args,
                            sizeof(Expr*) * (size_t)(call->as.call.arg_count + 1)
                        );
                        call->as.call.args[call->as.call.arg_count++] = arg;
                    } while (match(parser, TOK_COMMA));
                }
                consume(parser, TOK_RPAREN, "Expected ')' after method arguments.");
                expr = call;
                continue;
            }

            if (expr->kind != EXPR_IDENT) {
                error_at(parser, &parser->previous, "Only function names can be called directly.");
                return expr;
            }
            Token callee = expr->as.ident.name;
            int line = expr->line;
            free(expr);

            Expr* call = alloc_expr(EXPR_CALL, line);
            call->as.call.callee = callee;
            call->as.call.receiver = NULL;
            call->as.call.args = NULL;
            call->as.call.arg_count = 0;

            if (!check(parser, TOK_RPAREN)) {
                do {
                    Expr* arg = parse_expression(parser);
                    call->as.call.args = (Expr**)realloc(
                        call->as.call.args,
                        sizeof(Expr*) * (size_t)(call->as.call.arg_count + 1)
                    );
                    call->as.call.args[call->as.call.arg_count++] = arg;
                } while (match(parser, TOK_COMMA));
            }
            consume(parser, TOK_RPAREN, "Expected ')' after function arguments.");
            expr = call;
        } else if (match(parser, TOK_LBRACKET)) {
            // 1-indexed array access: arr[1] or grid[1][2]
            int line = parser->previous.line;
            Expr* idx = parse_expression(parser);
            consume(parser, TOK_RBRACKET, "Expected ']' after array index.");

            Expr* index_node = alloc_expr(EXPR_INDEX, line);
            index_node->as.index_expr.object = expr;
            index_node->as.index_expr.index = idx;
            expr = index_node;
        } else if (match(parser, TOK_DOT)) {
            consume(parser, TOK_IDENT, "Expected property name after '.'.");
            Expr* prop = alloc_expr(EXPR_PROP_ACCESS, parser->previous.line);
            prop->as.prop.object = expr;
            prop->as.prop.property = parser->previous;
            expr = prop;
        } else {
            break;
        }
    }

    return expr;
}

// Unary: !expr, -expr
static Expr* parse_unary(Parser* parser) {
    if (match(parser, TOK_BANG) || match(parser, TOK_MINUS)) {
        Token op = parser->previous;
        Expr* expr = alloc_expr(EXPR_UNARY, op.line);
        expr->as.unary.op = op;
        expr->as.unary.right = parse_unary(parser);
        return expr;
    }
    return parse_postfix(parser);
}

// Multiplication & Division: * /
static Expr* parse_factor(Parser* parser) {
    Expr* expr = parse_unary(parser);
    while (match(parser, TOK_STAR) || match(parser, TOK_SLASH)) {
        Token op = parser->previous;
        Expr* right = parse_unary(parser);
        Expr* bin = alloc_expr(EXPR_BINARY, op.line);
        bin->as.binary.left = expr;
        bin->as.binary.op = op;
        bin->as.binary.right = right;
        expr = bin;
    }
    return expr;
}

// Addition & Subtraction: + -
static Expr* parse_term(Parser* parser) {
    Expr* expr = parse_factor(parser);
    while (match(parser, TOK_PLUS) || match(parser, TOK_MINUS)) {
        Token op = parser->previous;
        Expr* right = parse_factor(parser);
        Expr* bin = alloc_expr(EXPR_BINARY, op.line);
        bin->as.binary.left = expr;
        bin->as.binary.op = op;
        bin->as.binary.right = right;
        expr = bin;
    }
    return expr;
}

// Relational Comparisons: < <= > >=
static Expr* parse_comparison(Parser* parser) {
    Expr* expr = parse_term(parser);
    while (match(parser, TOK_LT) || match(parser, TOK_LT_EQ) ||
           match(parser, TOK_GT) || match(parser, TOK_GT_EQ)) {
        Token op = parser->previous;
        Expr* right = parse_term(parser);
        Expr* bin = alloc_expr(EXPR_BINARY, op.line);
        bin->as.binary.left = expr;
        bin->as.binary.op = op;
        bin->as.binary.right = right;
        expr = bin;
    }
    return expr;
}

// Equality: == !=
static Expr* parse_equality(Parser* parser) {
    Expr* expr = parse_comparison(parser);
    while (match(parser, TOK_EQ_EQ) || match(parser, TOK_BANG_EQ)) {
        Token op = parser->previous;
        Expr* right = parse_comparison(parser);
        Expr* bin = alloc_expr(EXPR_BINARY, op.line);
        bin->as.binary.left = expr;
        bin->as.binary.op = op;
        bin->as.binary.right = right;
        expr = bin;
    }
    return expr;
}

// Logical AND: &&
static Expr* parse_logic_and(Parser* parser) {
    Expr* expr = parse_equality(parser);
    while (match(parser, TOK_AND)) {
        Token op = parser->previous;
        Expr* right = parse_equality(parser);
        Expr* bin = alloc_expr(EXPR_BINARY, op.line);
        bin->as.binary.left = expr;
        bin->as.binary.op = op;
        bin->as.binary.right = right;
        expr = bin;
    }
    return expr;
}

// Logical OR: ||
static Expr* parse_logic_or(Parser* parser) {
    Expr* expr = parse_logic_and(parser);
    while (match(parser, TOK_OR)) {
        Token op = parser->previous;
        Expr* right = parse_logic_and(parser);
        Expr* bin = alloc_expr(EXPR_BINARY, op.line);
        bin->as.binary.left = expr;
        bin->as.binary.op = op;
        bin->as.binary.right = right;
        expr = bin;
    }
    return expr;
}

static Expr* parse_expression(Parser* parser) {
    return parse_logic_or(parser);
}

// ==========================================
// 3. STATEMENT PARSING
// ==========================================

static Stmt* parse_statement(Parser* parser);

static Stmt* alloc_stmt(StmtKind kind, int line) {
    Stmt* stmt = (Stmt*)calloc(1, sizeof(Stmt));
    if (!stmt) {
        fprintf(stderr, "Fatal: Out of memory allocating Stmt\n");
        exit(1);
    }
    stmt->kind = kind;
    stmt->line = line;
    return stmt;
}

// Parse a { ... } block of statements
static Stmt** parse_block(Parser* parser, int* out_count) {
    consume(parser, TOK_LBRACE, "Expected '{' to start block.");
    Stmt** stmts = NULL;
    int count = 0;

    while (!check(parser, TOK_RBRACE) && !check(parser, TOK_EOF)) {
        require_indented(parser);
        Stmt* stmt = parse_statement(parser);
        stmts = (Stmt**)realloc(stmts, sizeof(Stmt*) * (count + 1));
        stmts[count++] = stmt;
    }

    consume(parser, TOK_RBRACE, "Expected '}' to close block.");
    *out_count = count;
    return stmts;
}

// Parse optional algorithm rules inside #repeat: (::1:toPrint:helloOne::2:toPrint:helloTwo::)
static AlgoRule* parse_algo_schedule(Parser* parser, int* out_count) {
    AlgoRule* rules = NULL;
    int count = 0;

    consume(parser, TOK_LPAREN, "Expected '(' before algorithm schedule.");
    consume(parser, TOK_DOUBLE_COLON, "Algorithm schedule must start with '::'.");

    // Loop until we hit ')' after the closing '::'
    while (!check(parser, TOK_RPAREN) && !check(parser, TOK_EOF)) {
        AlgoRule rule;
        rule.iteration = parse_expression(parser);
        consume(parser, TOK_COLON, "Expected ':' after algorithm iteration step.");

        consume(parser, TOK_IDENT, "Expected target variable name in algorithm rule.");
        rule.target_var = parser->previous;

        consume(parser, TOK_COLON, "Expected ':' before target value in algorithm rule.");
        rule.value_expr = parse_expression(parser);

        consume(parser, TOK_DOUBLE_COLON, "Expected '::' after algorithm rule.");

        rules = (AlgoRule*)realloc(rules, sizeof(AlgoRule) * (count + 1));
        rules[count++] = rule;
    }

    consume(parser, TOK_RPAREN, "Expected ')' after algorithm schedule.");
    *out_count = count;
    return rules;
}

// Parse #repeat <count> [(::...::)] { ... }
static Stmt* parse_repeat_statement(Parser* parser) {
    int line = parser->previous.line;
    Stmt* stmt = alloc_stmt(STMT_REPEAT, line);

    // Parse repeat count (e.g., 2, #2#, var, or cl(...))
    stmt->as.repeat_stmt.count = parse_primary(parser);

    // Optional algorithm schedule in parentheses
    if (check(parser, TOK_LPAREN)) {
        stmt->as.repeat_stmt.algos = parse_algo_schedule(parser, &stmt->as.repeat_stmt.algo_count);
    } else {
        stmt->as.repeat_stmt.algos = NULL;
        stmt->as.repeat_stmt.algo_count = 0;
    }

    stmt->as.repeat_stmt.body = parse_block(parser, &stmt->as.repeat_stmt.body_count);
    return stmt;
}

// Parse #if (cond) { ... } [#else if (cond) { ... }] [#else { ... }]
static Stmt* parse_if_statement(Parser* parser) {
    int line = parser->previous.line;
    Stmt* stmt = alloc_stmt(STMT_IF, line);

    consume(parser, TOK_LPAREN, "Expected '(' after '#if' (comparisons must be in brackets).");
    stmt->as.if_stmt.condition = parse_expression(parser);
    consume(parser, TOK_RPAREN, "Expected ')' after '#if' condition.");

    stmt->as.if_stmt.then_branch = parse_block(parser, &stmt->as.if_stmt.then_count);

    if (check_directive(parser, "#else") || match(parser, TOK_KW_ELSE)) {
        if (check_directive(parser, "#else")) advance(parser);

        // Check for '#else if (...)'
        if (match(parser, TOK_KW_IF)) {
            Stmt* elif_stmt = parse_if_statement(parser);
            stmt->as.if_stmt.else_branch = (Stmt**)malloc(sizeof(Stmt*));
            stmt->as.if_stmt.else_branch[0] = elif_stmt;
            stmt->as.if_stmt.else_count = 1;
        } else {
            stmt->as.if_stmt.else_branch = parse_block(parser, &stmt->as.if_stmt.else_count);
        }
    } else {
        stmt->as.if_stmt.else_branch = NULL;
        stmt->as.if_stmt.else_count = 0;
    }

    return stmt;
}

// Parse return [expr];
static Stmt* parse_return_statement(Parser* parser) {
    int line = parser->previous.line;
    Stmt* stmt = alloc_stmt(STMT_RETURN, line);

    if (!check(parser, TOK_SEMI)) {
        stmt->as.return_stmt.value = parse_expression(parser);
    } else {
        stmt->as.return_stmt.value = NULL;
    }

    consume(parser, TOK_SEMI, "Expected ';' after return statement.");
    return stmt;
}

// Helper to check if a property name matches deleteVariable or addVariableArray
static int tok_equals(Token tok, const char* str) {
    int len = (int)strlen(str);
    return tok.length == len && strncmp(tok.start, str, len) == 0;
}

// Parse assignments, variable methods, or standalone expression statements
static Stmt* parse_expr_or_assign_statement(Parser* parser) {
    Expr* expr = parse_expression(parser);
    int line = expr->line;

    // Case 1: Assignment (x = expr; or x.value = expr; or grid[1][2] = expr;)
    if (match(parser, TOK_EQUAL)) {
        if (expr->kind != EXPR_IDENT &&
            expr->kind != EXPR_PROP_ACCESS &&
            expr->kind != EXPR_INDEX) {
            error_at(parser, &parser->previous, "Invalid assignment target.");
        }
        Stmt* stmt = alloc_stmt(STMT_ASSIGN, line);
        stmt->as.assign.target = expr;
        stmt->as.assign.value = parse_expression(parser);
        consume(parser, TOK_SEMI, "Expected ';' after assignment.");
        return stmt;
    }

    // Case 2: Built-in Variable Methods: var.deleteVariable(); or var.addVariableArray(name, type);
    if (expr->kind == EXPR_PROP_ACCESS && expr->as.prop.object->kind == EXPR_IDENT) {
        Token method = expr->as.prop.property;
        if (tok_equals(method, "deleteVariable")) {
            consume(parser, TOK_LPAREN, "Expected '(' after deleteVariable.");
            consume(parser, TOK_RPAREN, "Expected ')' after deleteVariable.");
            consume(parser, TOK_SEMI, "Expected ';' after deleteVariable().");

            Stmt* stmt = alloc_stmt(STMT_VAR_METHOD, line);
            stmt->as.var_method.var_name = expr->as.prop.object->as.ident.name;
            stmt->as.var_method.method_name = method;
            free(expr->as.prop.object);
            free(expr);
            return stmt;
        }

        if (tok_equals(method, "addVariableArray")) {
            consume(parser, TOK_LPAREN, "Expected '(' after addVariableArray.");
            consume(parser, TOK_IDENT, "Expected new variable name as first argument.");
            Token new_name = parser->previous;
            consume(parser, TOK_COMMA, "Expected ',' between name and type.");
            consume(parser, TOK_IDENT, "Expected type name (e.g., str, int, flt) as second argument.");
            Token new_type = parser->previous;
            consume(parser, TOK_RPAREN, "Expected ')' after addVariableArray arguments.");
            consume(parser, TOK_SEMI, "Expected ';' after addVariableArray().");

            Stmt* stmt = alloc_stmt(STMT_VAR_METHOD, line);
            stmt->as.var_method.var_name = expr->as.prop.object->as.ident.name;
            stmt->as.var_method.method_name = method;
            stmt->as.var_method.arg_name = new_name;
            stmt->as.var_method.arg_type = new_type;
            free(expr->as.prop.object);
            free(expr);
            return stmt;
        }
    }

    // Case 3: Standalone expression statement (e.g., out("Hi"); or rs(main);)
    consume(parser, TOK_SEMI, "Expected ';' after statement.");
    Stmt* stmt = alloc_stmt(STMT_EXPR, line);
    stmt->as.expr_stmt.expr = expr;
    return stmt;
}

static Stmt* parse_statement(Parser* parser) {
        // Handle tch(typeName, start: ^, end: %, fName: newName);
    if (check_ident(parser, "tch")) {
        advance(parser);
        consume(parser, TOK_LPAREN, "Expected '(' after 'tch'.");
        consume(parser, TOK_IDENT, "Expected existing custom type name as first argument to 'tch'.");
        Token target_name = parser->previous;

        CustomTypeNode* target_ct = NULL;
        for (int i = 0; i < parser->registered_type_count; i++) {
            Token t = parser->registered_types[i].type_name;
            if (t.length == target_name.length && strncmp(t.start, target_name.start, (size_t)t.length) == 0) {
                target_ct = &parser->registered_types[i];
                break;
            }
        }
        if (!target_ct) {
            error_at(parser, &target_name, "Unknown custom type name in 'tch(...)'.");
        }

        while (match(parser, TOK_COMMA)) {
            if (check_ident(parser, "start")) {
                advance(parser);
                consume(parser, TOK_COLON, "Expected ':' after 'start'.");
                advance(parser);
                if (target_ct) target_ct->start_sym = parser->previous.start[0];
            } else if (check_ident(parser, "end")) {
                advance(parser);
                consume(parser, TOK_COLON, "Expected ':' after 'end'.");
                advance(parser);
                if (target_ct) target_ct->end_sym = parser->previous.start[0];
            } else if (check_ident(parser, "fName")) {
                advance(parser);
                consume(parser, TOK_COLON, "Expected ':' after 'fName'.");
                consume(parser, TOK_IDENT, "Expected new name after 'fName:'.");
                if (target_ct) target_ct->type_name = parser->previous;
            } else {
                advance(parser);
            }
        }

        consume(parser, TOK_RPAREN, "Expected ')' after 'tch(...)' arguments.");
        consume(parser, TOK_SEMI, "Expected ';' after 'tch(...)'.");

        // Emit a harmless no-op statement
        Stmt* noop = alloc_stmt(STMT_EXPR, target_name.line);
        noop->as.expr_stmt.expr = NULL;
        return noop;
    }

    if (check_directive(parser, "#d")) {
        advance(parser);
        consume(parser, TOK_IDENT, "Expected variable name after '#d'.");
        Token var_tok = parser->previous;
        Expr* ident_expr = alloc_expr(EXPR_IDENT, var_tok.line);
        ident_expr->as.ident.name = var_tok;

        Stmt* stmt = alloc_stmt(STMT_ASSIGN, var_tok.line);
        stmt->as.assign.target = ident_expr;
        stmt->as.assign.value = parse_expression(parser);
        consume(parser, TOK_SEMI, "Expected ';' after local '#d' definition.");
        return stmt;
    }
    if (check_directive(parser, "#repeat")) {
        advance(parser);
        return parse_repeat_statement(parser);
    }
    if (check_directive(parser, "#if") || match(parser, TOK_KW_IF)) {
        if (check_directive(parser, "#if")) advance(parser);
        return parse_if_statement(parser);
    }
    if (match(parser, TOK_KW_RETURN)) {
        return parse_return_statement(parser);
    }
    return parse_expr_or_assign_statement(parser);
}

// ==========================================
// 4. TOP-LEVEL SECTIONS & PROGRAM PARSING
// ==========================================

static int is_reserved_builtin(Token tok) {
    const char* builtins[] = {"str", "int", "flt", "fp", "bool", "out", "rs", "cl", "in"};
    int num_builtins = 9;
    for (int i = 0; i < num_builtins; i++) {
        if (tok_equals(tok, builtins[i])) return 1;
    }
    return 0;
}


static void check_valid_var_name(Parser* parser, Token name) {
    if (is_reserved_builtin(name)) {
        error_at(parser, &name, "Cannot name a variable the same as a built-in function.");
    }
}

// Helper to match either '#skip <sec>' or '#start <sec>'
// Returns 1 if '#start <sec>' was matched (meaning caller should parse body), 0 if skipped.
static int enter_section(Parser* parser, const char* sec_name) {
    if (check_directive(parser, "#skip")) {
        advance(parser); // consume '#skip'
        if (!check_ident(parser, sec_name)) {
            error_current(parser, "Expected matching section letter after '#skip' (order: i, d, run, f, c).");
        } else {
            advance(parser); // consume section letter
        }
        return 0;
    }

    if (check_directive(parser, "#start")) {
        advance(parser); // consume '#start'
        if (!check_ident(parser, sec_name)) {
            error_current(parser, "Section out of order! Expected sections in exact sequence: i -> d -> run -> f -> c.");
        } else {
            advance(parser); // consume section letter
        }
        return 1;
    }

    error_current(parser, "Expected '#start' or '#skip' for section.");
    return 0;
}

static void exit_section(Parser* parser, const char* sec_name) {
    if (!check_directive(parser, "#end")) {
        error_current(parser, "Expected '#end' to close section.");
        return;
    }
    advance(parser); // consume '#end'
    if (!check_ident(parser, sec_name)) {
        error_current(parser, "Mismatched section identifier after '#end'.");
        return;
    }
    advance(parser); // consume section letter
}

// Section 1: Include (#start i ... #end i)
static void parse_include_section(Parser* parser, ProgramNode* prog) {
    if (!enter_section(parser, "i")) return;

    while (!check_directive(parser, "#end") && !check(parser, TOK_EOF)) {
        require_indented(parser);
        if (!check_directive(parser, "#i")) {
            error_current(parser, "Expected '#i' directive inside include section.");
            advance(parser);
            continue;
        }
        advance(parser); // consume '#i'

        IncludeNode inc;
        inc.line = parser->previous.line;
        consume(parser, TOK_FILEPATH, "Expected '<filename>' after '#i'.");
        inc.path = parser->previous;

        if ((inc.path.length == 11 && strncmp(inc.path.start, "<oop.biiph>", 11) == 0) ||
            (inc.path.length == 12 && strncmp(inc.path.start, "<oop.biiphf>", 12) == 0)) {
            prog->has_oop = 1;
            parser->has_oop = 1;
        }


        if (match(parser, TOK_KW_AS)) {
            consume(parser, TOK_IDENT, "Expected alias identifier after 'as'.");
            inc.alias = parser->previous;
        } else {
            inc.alias.start = NULL;
            inc.alias.length = 0;
        }

        prog->includes = (IncludeNode*)realloc(prog->includes, sizeof(IncludeNode) * (prog->include_count + 1));
        prog->includes[prog->include_count++] = inc;
    }

    exit_section(parser, "i");
}

// Section 2: Definitions (#start d ... #end d)
// Section 2: Definitions (#start d ... #end d)
static void parse_def_section(Parser* parser, ProgramNode* prog) {
    if (!enter_section(parser, "d")) return;

    while (!check_directive(parser, "#end") && !check(parser, TOK_EOF)) {
        require_indented(parser);
        int is_global = 0;
        if (check_directive(parser, "#global")) {
            is_global = 1;
            advance(parser);
        }

        if (!check_directive(parser, "#d")) {
            error_current(parser, "Expected '#d' directive in definitions section.");
            advance(parser);
            continue;
        }
        advance(parser); // consume '#d'

        DefNode def;
        def.is_global = is_global;
        def.line = parser->previous.line;

        consume(parser, TOK_IDENT, "Expected variable name after '#d'.");
        def.name = parser->previous;
        check_valid_var_name(parser, def.name);
        def.array_dims = 0;

        // Check for array declaration: #d array[]; or #d 3darray[][][];
        if (check(parser, TOK_LBRACKET)) {
            while (match(parser, TOK_LBRACKET)) {
                consume(parser, TOK_RBRACKET, "Expected ']' in array declaration.");
                def.array_dims++;
            }
            def.init_value = NULL;
            def.inferred_type = IPH_TYPE_ARRAY;
        } else if (check(parser, TOK_CUSTOM_SYM)) {
            Token open_sym = parser->current;
            advance(parser); // consume first '$'
            if (check(parser, TOK_CUSTOM_SYM)) {
                Token close_sym = parser->current;
                advance(parser); // consume second '$'
                Expr* empty_ct = alloc_expr(EXPR_CUSTOM_LIT, open_sym.line);
                empty_ct->as.custom_lit.start_sym = open_sym.start[0];
                empty_ct->as.custom_lit.end_sym = close_sym.start[0];
                def.init_value = empty_ct;
                def.inferred_type = IPH_TYPE_CUSTOM;
            } else {
                error_current(parser, "Expected matching closing delimiter in '#d' custom type declaration.");
            }
        } else {
            def.init_value = parse_expression(parser);
            def.inferred_type = (def.init_value->kind == EXPR_LITERAL)
                                    ? def.init_value->as.literal.val_type
                                    : IPH_TYPE_UNKNOWN;
        }

        consume(parser, TOK_SEMI, "Expected ';' after variable definition.");

        prog->defs = (DefNode*)realloc(prog->defs, sizeof(DefNode) * (prog->def_count + 1));
        prog->defs[prog->def_count++] = def;
    }

    exit_section(parser, "d");
}


// run()iph directive
static void parse_run_section(Parser* parser, ProgramNode* prog) {
    if (check_directive(parser, "#skip")) {
        advance(parser);
        if (check(parser, TOK_KW_RUN)) advance(parser);
        match(parser, TOK_SEMI);
        prog->has_run = 0;
        return;
    }

    consume(parser, TOK_KW_RUN, "Expected 'run()iph' after definitions section.");
    consume(parser, TOK_LPAREN, "Expected '(' after 'run'.");

    // Optional runtime CLI args: run(arg[2])iph
    if (match(parser, TOK_IDENT)) {
        prog->run_arg_name = parser->previous;
        if (match(parser, TOK_LBRACKET)) {
            consume(parser, TOK_RAW_NUM, "Expected argument count inside '[...]'.");
            prog->run_arg_count = (int)strtol(parser->previous.start, NULL, 10);
            consume(parser, TOK_RBRACKET, "Expected ']' after runtime argument count.");
        }
    }

    consume(parser, TOK_RPAREN, "Expected ')' in 'run(...)iph'.");
    if (!check_ident(parser, "iph")) {
        error_current(parser, "Expected 'iph' immediately after 'run(...)'.");
    } else {
        advance(parser);
    }
    match(parser, TOK_SEMI);
    prog->has_run = 1;
}

static void free_expr(Expr* expr);

// Helper: Parse custom type #ct (start: $, end: $, fName: person) { name | "", age | ## };
static CustomTypeNode parse_custom_type(Parser* parser, int is_global) {
    int line = parser->previous.line;
    if (!parser->has_oop) {
        error_at(parser, &parser->previous, "Custom types ('#ct') require '#i <oop.biiph>' or '#i <oop.biiphf>' in the include section.");
    }

    CustomTypeNode ct;
    memset(&ct, 0, sizeof(CustomTypeNode));
    ct.is_global = is_global;
    ct.line = line;

    consume(parser, TOK_LPAREN, "Expected '(' after '#ct'.");

    while (!check(parser, TOK_RPAREN) && !check(parser, TOK_EOF)) {
        if (check_ident(parser, "start")) {
            advance(parser);
            consume(parser, TOK_COLON, "Expected ':' after 'start'.");
            if (check(parser, TOK_CUSTOM_SYM) || check(parser, TOK_STAR) || check(parser, TOK_SLASH)) {
                advance(parser);
                ct.start_sym = parser->previous.start[0];
            } else {
                error_current(parser, "Expected custom start symbol.");
                advance(parser);
            }
        } else if (check_ident(parser, "end")) {
            advance(parser);
            consume(parser, TOK_COLON, "Expected ':' after 'end'.");
            if (check(parser, TOK_CUSTOM_SYM) || check(parser, TOK_STAR) || check(parser, TOK_SLASH)) {
                advance(parser);
                ct.end_sym = parser->previous.start[0];
            } else {
                error_current(parser, "Expected custom end symbol.");
                advance(parser);
            }
        } else if (check_ident(parser, "fName")) {
            advance(parser);
            consume(parser, TOK_COLON, "Expected ':' after 'fName'.");
            consume(parser, TOK_IDENT, "Expected custom type name after 'fName:'.");
            ct.type_name = parser->previous;
        } else {
            error_current(parser, "Unknown '#ct' attribute (expected 'start', 'end', or 'fName').");
            advance(parser);
        }
        match(parser, TOK_COMMA);
    }

    consume(parser, TOK_RPAREN, "Expected ')' after '#ct' header.");

    // Auto-generate a unique name if fName: was omitted
    if (ct.type_name.length == 0) {
        char* auto_name = (char*)malloc(32);
        snprintf(auto_name, 32, "anon_%d", line);
        ct.type_name.start = auto_name;
        ct.type_name.length = (int)strlen(auto_name);
        ct.type_name.line = line;
    }

    consume(parser, TOK_LBRACE, "Expected '{' before custom type fields.");

    while (!check(parser, TOK_RBRACE) && !check(parser, TOK_EOF)) {
        consume(parser, TOK_IDENT, "Expected field name in custom type.");
        CustomField field;
        field.name = parser->previous;
        consume(parser, TOK_PIPE, "Expected '|' after custom type field name.");

        Expr* default_val = parse_expression(parser);
        field.field_type = (default_val->kind == EXPR_LITERAL)
                               ? default_val->as.literal.val_type
                               : IPH_TYPE_UNKNOWN;
        free_expr(default_val);

        ct.fields = (CustomField*)realloc(ct.fields, sizeof(CustomField) * (size_t)(ct.field_count + 1));
        ct.fields[ct.field_count++] = field;

        if (!match(parser, TOK_COMMA)) break;
    }

    consume(parser, TOK_RBRACE, "Expected '}' after custom type fields.");
    match(parser, TOK_SEMI);
    cparse_register_custom_type(parser, ct);
    return ct;
}


// Helper: Parse function #f name(p1, "" ,, p2, ##) { ... };
static FuncNode parse_function(Parser* parser, int is_global) {
    FuncNode fn;
    memset(&fn, 0, sizeof(FuncNode));
    fn.is_global = is_global;
    fn.line = parser->previous.line;

    consume(parser, TOK_IDENT, "Expected function name after '#f'.");
    fn.name = parser->previous;
    check_valid_var_name(parser, fn.name);

    consume(parser, TOK_LPAREN, "Expected '(' after function name.");

    // Parse parameters separated by double comma ',,'
    if (!check(parser, TOK_RPAREN)) {
        do {
            ParamNode param;
            consume(parser, TOK_IDENT, "Expected parameter name.");
            param.name = parser->previous;
            check_valid_var_name(parser, param.name);

            consume(parser, TOK_COMMA, "Expected ',' between parameter name and type literal.");

            // Consume type example literal ("", ##, //, <<>>, </>)
            advance(parser);
            param.param_type = token_to_data_type(parser->previous);
            if (param.param_type == IPH_TYPE_UNKNOWN) {
                error_at(parser, &parser->previous, "Expected parameter type literal (\"\", ##, //, <<>>, </>).");
            }

            fn.params = (ParamNode*)realloc(fn.params, sizeof(ParamNode) * (fn.param_count + 1));
            fn.params[fn.param_count++] = param;
        } while (match(parser, TOK_DOUBLE_COMMA));
    }

    consume(parser, TOK_RPAREN, "Expected ')' after function parameters.");
    fn.body = parse_block(parser, &fn.body_count);
    consume(parser, TOK_SEMI, "Expected ';' after function body.");

    return fn;
}

// Section 4: Functions & Custom Types (#start f ... #end f)
static void parse_func_section(Parser* parser, ProgramNode* prog) {
    if (!enter_section(parser, "f")) return;

    while (!check_directive(parser, "#end") && !check(parser, TOK_EOF)) {
        require_indented(parser);
        int is_global = 0;
        if (check_directive(parser, "#global")) {
            is_global = 1;
            advance(parser);
        }

        if (check_directive(parser, "#ct")) {
            advance(parser);
            CustomTypeNode ct = parse_custom_type(parser, is_global);
            prog->custom_types = (CustomTypeNode*)realloc(
                prog->custom_types,
                sizeof(CustomTypeNode) * (prog->custom_type_count + 1)
            );
            prog->custom_types[prog->custom_type_count++] = ct;
        } else if (check_directive(parser, "#f")) {
            advance(parser);
            FuncNode fn = parse_function(parser, is_global);
            prog->funcs = (FuncNode*)realloc(prog->funcs, sizeof(FuncNode) * (prog->func_count + 1));
            prog->funcs[prog->func_count++] = fn;
        } else {
            error_current(parser, "Expected '#ct' or '#f' inside functions/types section.");
            advance(parser);
        }
    }

    exit_section(parser, "f");
}

// Section 5: Executable Code (#start c ... #end c)
static void parse_code_section(Parser* parser, ProgramNode* prog) {
    if (!enter_section(parser, "c")) return;

    while (!check_directive(parser, "#end") && !check(parser, TOK_EOF)) {
        require_indented(parser);
        Stmt* stmt = parse_statement(parser);
        prog->code_stmts = (Stmt**)realloc(prog->code_stmts, sizeof(Stmt*) * (prog->code_count + 1));
        prog->code_stmts[prog->code_count++] = stmt;
    }

    exit_section(parser, "c");
}

static int is_section_directive(Parser* parser, const char* sec_letter) {
    if (!check_directive(parser, "#start") && !check_directive(parser, "#skip")) {
        return 0;
    }
    const char* p = parser->lexer->current;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    int len = (int)strlen(sec_letter);
    return strncmp(p, sec_letter, (size_t)len) == 0 &&
           (p[len] == ' ' || p[len] == '\t' || p[len] == '\r' || p[len] == '\n' || p[len] == '\0');
}

ProgramNode* cparse_program(Parser* parser) {
    ProgramNode* prog = (ProgramNode*)calloc(1, sizeof(ProgramNode));
    if (!prog) {
        fprintf(stderr, "Fatal: Out of memory allocating ProgramNode\n");
        exit(1);
    }

    // Header files (.h.iph) omit the 'i' section and start directly with 'd'
    int is_header_only = is_section_directive(parser, "d");

    if (!is_header_only) {
        parse_include_section(parser, prog);
    }

    parse_def_section(parser, prog);

    if (is_header_only) {
        // Header files only have 'd' and optional 'f' sections
        if (check_directive(parser, "#start") || check_directive(parser, "#skip")) {
            parse_func_section(parser, prog);
        }
    } else {
        parse_run_section(parser, prog);
        parse_func_section(parser, prog);
        parse_code_section(parser, prog);
    }

    if (!check(parser, TOK_EOF)) {
        error_current(parser, "Unexpected tokens after end of sections.");
    }

    return prog;
}

// ==========================================
// 5. AST MEMORY CLEANUP
// ==========================================

static void free_expr(Expr* expr) {
    if (!expr) return;
    switch (expr->kind) {
        case EXPR_PROP_ACCESS:
            free_expr(expr->as.prop.object);
            break;
        case EXPR_BINARY:
            free_expr(expr->as.binary.left);
            free_expr(expr->as.binary.right);
            break;
        case EXPR_UNARY:
            free_expr(expr->as.unary.right);
            break;
        case EXPR_CL:
            free_expr(expr->as.cl.inner);
            break;
        case EXPR_CALL:
            for (int i = 0; i < expr->as.call.arg_count; i++) {
                free_expr(expr->as.call.args[i]);
            }
            free(expr->as.call.args);
            break;
        case EXPR_CUSTOM_LIT:
            for (int i = 0; i < expr->as.custom_lit.field_count; i++) {
                free_expr(expr->as.custom_lit.fields[i]);
            }
            free(expr->as.custom_lit.fields);
            break;
        default:
            break;
    }
    free(expr);
}

static void free_stmt(Stmt* stmt) {
    if (!stmt) return;
    switch (stmt->kind) {
        case STMT_ASSIGN:
            free_expr(stmt->as.assign.target);
            free_expr(stmt->as.assign.value);
            break;
        case STMT_EXPR:
            free_expr(stmt->as.expr_stmt.expr);
            break;
        case STMT_IF:
            free_expr(stmt->as.if_stmt.condition);
            for (int i = 0; i < stmt->as.if_stmt.then_count; i++) free_stmt(stmt->as.if_stmt.then_branch[i]);
            free(stmt->as.if_stmt.then_branch);
            for (int i = 0; i < stmt->as.if_stmt.else_count; i++) free_stmt(stmt->as.if_stmt.else_branch[i]);
            free(stmt->as.if_stmt.else_branch);
            break;
        case STMT_REPEAT:
            free_expr(stmt->as.repeat_stmt.count);
            for (int i = 0; i < stmt->as.repeat_stmt.algo_count; i++) {
                free_expr(stmt->as.repeat_stmt.algos[i].iteration);
                free_expr(stmt->as.repeat_stmt.algos[i].value_expr);
            }
            free(stmt->as.repeat_stmt.algos);
            for (int i = 0; i < stmt->as.repeat_stmt.body_count; i++) free_stmt(stmt->as.repeat_stmt.body[i]);
            free(stmt->as.repeat_stmt.body);
            break;
        case STMT_RETURN:
            free_expr(stmt->as.return_stmt.value);
            break;
        default:
            break;
    }
    free(stmt);
}

void cparse_free_program(ProgramNode* prog) {
    if (!prog) return;
    free(prog->includes);
    for (int i = 0; i < prog->def_count; i++) free_expr(prog->defs[i].init_value);
    free(prog->defs);
    for (int i = 0; i < prog->custom_type_count; i++) free(prog->custom_types[i].fields);
    free(prog->custom_types);
    for (int i = 0; i < prog->func_count; i++) {
        free(prog->funcs[i].params);
        for (int j = 0; j < prog->funcs[i].body_count; j++) free_stmt(prog->funcs[i].body[j]);
        free(prog->funcs[i].body);
    }
    free(prog->funcs);
    for (int i = 0; i < prog->code_count; i++) free_stmt(prog->code_stmts[i]);
    free(prog->code_stmts);
    free(prog);
}

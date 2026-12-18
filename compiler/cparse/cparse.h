#ifndef CPARSE_H
#define CPARSE_H

#include "../clex/clex.h"

typedef struct Expr Expr;
typedef struct Stmt Stmt;

typedef enum {
    IPH_TYPE_UNKNOWN,
    IPH_TYPE_INT,
    IPH_TYPE_FLOAT,
    IPH_TYPE_STRING,
    IPH_TYPE_BOOL,
    IPH_TYPE_FILEPATH,
    IPH_TYPE_CUSTOM,
    IPH_TYPE_ARRAY,
    IPH_TYPE_NULL
} IphDataType;

// ==========================================
// 1. EXPRESSIONS
// ==========================================
typedef enum {
    EXPR_LITERAL,      // #213#, /3.14/, "Hi", <<True>>, </path>, NULL
    EXPR_IDENT,        // variable name
    EXPR_PROP_ACCESS,  // var.value, var.name, p1.age
    EXPR_INDEX,        // arr[1], grid[1][2]
    EXPR_ARRAY_LIT,    // [1, 2, 3]
    EXPR_BINARY,       // a + b, a == b, a && b
    EXPR_UNARY,        // !flag, -x
    EXPR_CL,           // cl(...) math wrapper
    EXPR_CALL,         // func(arg1, arg2), str(#12#), fp.openf()
    EXPR_CUSTOM_LIT    // $"Jeffery", #58#$
} ExprKind;

struct Expr {
    ExprKind kind;
    int line;
    union {
        struct {
            Token token;
            IphDataType val_type;
        } literal;

        struct {
            Token name;
        } ident;

        struct {
            Expr* object;
            Token property;
        } prop;

        struct {
            Expr* object;
            Expr* index;
        } index_expr;

        struct {
            Expr** elements;
            int count;
        } array_lit;

        struct {
            Expr* left;
            Token op;
            Expr* right;
        } binary;

        struct {
            Token op;
            Expr* right;
        } unary;

        struct {
            Expr* inner;
        } cl;

        struct {
            Token callee;
            Expr* receiver; // non-NULL for method calls like fp.openf()
            Expr** args;
            int arg_count;
        } call;

        struct {
            char start_sym;
            char end_sym;
            Token type_name;
            Expr** fields;
            int field_count;
        } custom_lit;

    } as;
};

// ==========================================
// 2. STATEMENTS
// ==========================================
typedef struct {
    Expr* iteration;
    Token target_var;
    Expr* value_expr;
} AlgoRule;

typedef enum {
    STMT_ASSIGN,       // x = expr; x.value = expr; arr[1][2] = expr;
    STMT_EXPR,         // out("Hi"); rs(main); fp.appendf("Text");
    STMT_VAR_METHOD,   // x.deleteVariable(); x.addVariableArray(name, type);
    STMT_IF,           // #if (cond) { ... } #else if (...) { ... } #else { ... }
    STMT_REPEAT,       // #repeat 2 (::...::) { ... }
    STMT_RETURN        // return expr;
} StmtKind;

struct Stmt {
    StmtKind kind;
    int line;
    union {
        struct {
            Expr* target; // EXPR_IDENT, EXPR_PROP_ACCESS, or EXPR_INDEX
            Expr* value;
        } assign;

        struct {
            Expr* expr;
        } expr_stmt;

        struct {
            Token var_name;
            Token method_name;
            Token arg_name;
            Token arg_type;
        } var_method;

        struct {
            Expr* condition;
            Stmt** then_branch;
            int then_count;
            Stmt** else_branch;
            int else_count;
        } if_stmt;

        struct {
            Expr* count;
            AlgoRule* algos;
            int algo_count;
            Stmt** body;
            int body_count;
        } repeat_stmt;

        struct {
            Expr* value;
        } return_stmt;
    } as;
};

// ==========================================
// 3. TOP-LEVEL DECLARATIONS & PROGRAM AST
// ==========================================
typedef struct {
    Token path;
    Token alias;
    int line;
} IncludeNode;

typedef struct {
    int is_global;
    Token name;
    Expr* init_value;
    IphDataType inferred_type;
    int array_dims; // 0 if scalar, 1 for [], 2 for [][], 3 for [][][]
    int line;
} DefNode;

typedef struct {
    Token name;
    IphDataType field_type;
} CustomField;

typedef struct {
    int is_global;
    char start_sym;
    char end_sym;
    Token type_name;
    CustomField* fields;
    int field_count;
    int line;
} CustomTypeNode;

typedef struct {
    Token name;
    IphDataType param_type;
} ParamNode;

typedef struct {
    int is_global;
    Token name;
    ParamNode* params;
    int param_count;
    Stmt** body;
    int body_count;
    int line;
} FuncNode;

typedef struct {
    IncludeNode* includes;
    int include_count;
    int has_oop;

    DefNode* defs;
    int def_count;

    int has_run;
    Token run_arg_name; // e.g., "arg" in run(arg[2])iph (length 0 if none)
    int run_arg_count;  // e.g., 2 in run(arg[2])iph

    CustomTypeNode* custom_types;
    int custom_type_count;

    FuncNode* funcs;
    int func_count;

    Stmt** code_stmts;
    int code_count;
} ProgramNode;

// ==========================================
// 4. PARSER STATE & PUBLIC API
// ==========================================
typedef struct {
    Lexer* lexer;
    Token current;
    Token previous;
    int had_error;
    int panic_mode;
    int has_oop;

    CustomTypeNode* registered_types;
    int registered_type_count;
} Parser;

void cparse_init(Parser* parser, Lexer* lexer);
void cparse_register_custom_type(Parser* parser, CustomTypeNode ct);
ProgramNode* cparse_program(Parser* parser);
void cparse_free_program(ProgramNode* program);

#endif

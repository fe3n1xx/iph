#ifndef CPARSE_H
#define CPARSE_H

#include "../clex/clex.h"

// Forward declarations
typedef struct Expr Expr;
typedef struct Stmt Stmt;

// Built-in IPH data types
typedef enum {
    IPH_TYPE_UNKNOWN,
    IPH_TYPE_INT,
    IPH_TYPE_FLOAT,
    IPH_TYPE_STRING,
    IPH_TYPE_BOOL,
    IPH_TYPE_FILEPATH,
    IPH_TYPE_CUSTOM,
    IPH_TYPE_NULL
} IphDataType;

// ==========================================
// 1. EXPRESSIONS (Values, Math, Calls)
// ==========================================
typedef enum {
    EXPR_LITERAL,      // #213#, /3.14/, "Hi", <<True>>, </path>, NULL
    EXPR_IDENT,        // variable name (e.g., num1)
    EXPR_PROP_ACCESS,  // var.value, var.name, var.type, var.address, var.ptr, p1.age
    EXPR_BINARY,       // a + b, a == b, a && b
    EXPR_UNARY,        // !flag, -x
    EXPR_CL,           // cl(...) math wrapper
    EXPR_CALL,         // func(arg1, arg2) or str(#12#)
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
            Token property; // value, name, type, address, ptr, or custom field
        } prop;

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
            Expr** args;
            int arg_count;
        } call;

        struct {
            char start_sym;
            char end_sym;
            Expr** fields;
            int field_count;
        } custom_lit;
    } as;
};

// ==========================================
// 2. STATEMENTS (Actions, Loops, Control Flow)
// ==========================================

// One entry inside ::1:toPrint:helloOne::
typedef struct {
    Expr* iteration;  // e.g., 1, variable, or cl(...)
    Token target_var; // e.g., toPrint
    Expr* value_expr; // e.g., helloOne
} AlgoRule;

typedef enum {
    STMT_ASSIGN,       // x = expr; or x.value = expr;
    STMT_EXPR,         // standalone call like out("Hi"); or rs(main);
    STMT_VAR_METHOD,   // x.deleteVariable(); or x.addVariableArray(name, type);
    STMT_IF,           // if (cond) { ... } else { ... }
    STMT_REPEAT,       // #repeat 2 (::...::) { ... }
    STMT_RETURN        // return expr;
} StmtKind;

struct Stmt {
    StmtKind kind;
    int line;
    union {
        struct {
            Expr* target; // EXPR_IDENT or EXPR_PROP_ACCESS
            Expr* value;
        } assign;

        struct {
            Expr* expr;
        } expr_stmt;

        struct {
            Token var_name;
            Token method_name; // deleteVariable or addVariableArray
            Token arg_name;    // used for addVariableArray(name, type)
            Token arg_type;    // used for addVariableArray(name, type)
        } var_method;

        struct {
            Expr* condition;
            Stmt** then_branch;
            int then_count;
            Stmt** else_branch;
            int else_count;
        } if_stmt;

        struct {
            Expr* count;        // raw number, #int#, var, or cl(...)
            AlgoRule* algos;    // optional ::...:: rules
            int algo_count;
            Stmt** body;
            int body_count;
        } repeat_stmt;

        struct {
            Expr* value; // NULL if bare 'return;'
        } return_stmt;
    } as;
};

// ==========================================
// 3. TOP-LEVEL DECLARATIONS & PROGRAM AST
// ==========================================

// #i <file.h.iph> [as alias]
typedef struct {
    Token path;
    Token alias;     // length == 0 if no 'as' alias
    int line;
} IncludeNode;

// [#global] #d name init_value;
typedef struct {
    int is_global;
    Token name;
    Expr* init_value;
    IphDataType inferred_type;
    int line;
} DefNode;

// Field inside #ct: name | ""
typedef struct {
    Token name;
    IphDataType field_type;
} CustomField;

// [#global] #ct (start: $, end: $, fName: person) { ... };
typedef struct {
    int is_global;
    char start_sym;
    char end_sym;
    Token type_name; // optional fName (empty if omitted)
    CustomField* fields;
    int field_count;
    int line;
} CustomTypeNode;

// Function parameter: (toPrint, "")
typedef struct {
    Token name;
    IphDataType param_type;
} ParamNode;

// [#global] #f name(p1, "" ,, p2, ##) { ... };
typedef struct {
    int is_global;
    Token name;
    ParamNode* params;
    int param_count;
    Stmt** body;
    int body_count;
    int line;
} FuncNode;

// Complete parsed .iph file
typedef struct {
    IncludeNode* includes;
    int include_count;

    DefNode* defs;
    int def_count;

    int has_run; // 1 if run()iph was present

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

    // Active custom type markers registered in #f (e.g., '$')
    CustomTypeNode* registered_types;
    int registered_type_count;
} Parser;

void cparse_init(Parser* parser, Lexer* lexer);
ProgramNode* cparse_program(Parser* parser);
void cparse_free_program(ProgramNode* program);

#endif

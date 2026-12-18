#include "../clex/clex.h"
#include "cparse.h"
#include <stdio.h>

static const char* type_name(IphDataType t) {
    switch (t) {
        case IPH_TYPE_INT:      return "INT";
        case IPH_TYPE_FLOAT:    return "FLOAT";
        case IPH_TYPE_STRING:   return "STRING";
        case IPH_TYPE_BOOL:     return "BOOL";
        case IPH_TYPE_FILEPATH: return "FILEPATH";
        case IPH_TYPE_CUSTOM:   return "CUSTOM";
        case IPH_TYPE_NULL:     return "NULL";
        default:                return "UNKNOWN";
    }
}

static void print_indent(int depth) {
    for (int i = 0; i < depth; i++) printf("  ");
}

static void print_expr(Expr* expr) {
    if (!expr) {
        printf("NULL");
        return;
    }
    switch (expr->kind) {
        case EXPR_LITERAL:
            printf("%.*s", expr->as.literal.token.length, expr->as.literal.token.start);
            break;
        case EXPR_IDENT:
            printf("%.*s", expr->as.ident.name.length, expr->as.ident.name.start);
            break;
        case EXPR_PROP_ACCESS:
            print_expr(expr->as.prop.object);
            printf(".%.*s", expr->as.prop.property.length, expr->as.prop.property.start);
            break;
        case EXPR_BINARY:
            printf("(");
            print_expr(expr->as.binary.left);
            printf(" %.*s ", expr->as.binary.op.length, expr->as.binary.op.start);
            print_expr(expr->as.binary.right);
            printf(")");
            break;
        case EXPR_UNARY:
            printf("(%.*s", expr->as.unary.op.length, expr->as.unary.op.start);
            print_expr(expr->as.unary.right);
            printf(")");
            break;
        case EXPR_CL:
            printf("cl(");
            print_expr(expr->as.cl.inner);
            printf(")");
            break;
        case EXPR_CALL:
            printf("%.*s(", expr->as.call.callee.length, expr->as.call.callee.start);
            for (int i = 0; i < expr->as.call.arg_count; i++) {
                if (i > 0) printf(", ");
                print_expr(expr->as.call.args[i]);
            }
            printf(")");
            break;
        case EXPR_CUSTOM_LIT:
            printf("%c", expr->as.custom_lit.start_sym);
            for (int i = 0; i < expr->as.custom_lit.field_count; i++) {
                if (i > 0) printf(", ");
                print_expr(expr->as.custom_lit.fields[i]);
            }
            printf("%c", expr->as.custom_lit.end_sym);
            break;
    }
}

static void print_stmt(Stmt* stmt, int depth) {
    if (!stmt) return;
    print_indent(depth);
    switch (stmt->kind) {
        case STMT_ASSIGN:
            printf("ASSIGN: ");
            print_expr(stmt->as.assign.target);
            printf(" = ");
            print_expr(stmt->as.assign.value);
            printf("\n");
            break;
        case STMT_EXPR:
            printf("CALL/EXPR: ");
            print_expr(stmt->as.expr_stmt.expr);
            printf("\n");
            break;
        case STMT_VAR_METHOD:
            printf("VAR_METHOD: %.*s.%.*s(",
                   stmt->as.var_method.var_name.length, stmt->as.var_method.var_name.start,
                   stmt->as.var_method.method_name.length, stmt->as.var_method.method_name.start);
            if (stmt->as.var_method.arg_name.length > 0) {
                printf("%.*s, %.*s",
                       stmt->as.var_method.arg_name.length, stmt->as.var_method.arg_name.start,
                       stmt->as.var_method.arg_type.length, stmt->as.var_method.arg_type.start);
            }
            printf(")\n");
            break;
        case STMT_IF:
            printf("IF ");
            print_expr(stmt->as.if_stmt.condition);
            printf(":\n");
            for (int i = 0; i < stmt->as.if_stmt.then_count; i++) {
                print_stmt(stmt->as.if_stmt.then_branch[i], depth + 1);
            }
            if (stmt->as.if_stmt.else_count > 0) {
                print_indent(depth);
                printf("ELSE:\n");
                for (int i = 0; i < stmt->as.if_stmt.else_count; i++) {
                    print_stmt(stmt->as.if_stmt.else_branch[i], depth + 1);
                }
            }
            break;
        case STMT_REPEAT:
            printf("REPEAT (count=");
            print_expr(stmt->as.repeat_stmt.count);
            printf(", algos=%d):\n", stmt->as.repeat_stmt.algo_count);
            for (int i = 0; i < stmt->as.repeat_stmt.algo_count; i++) {
                print_indent(depth + 1);
                printf("ALGO step ");
                print_expr(stmt->as.repeat_stmt.algos[i].iteration);
                printf(" -> %.*s = ",
                       stmt->as.repeat_stmt.algos[i].target_var.length,
                       stmt->as.repeat_stmt.algos[i].target_var.start);
                print_expr(stmt->as.repeat_stmt.algos[i].value_expr);
                printf("\n");
            }
            for (int i = 0; i < stmt->as.repeat_stmt.body_count; i++) {
                print_stmt(stmt->as.repeat_stmt.body[i], depth + 1);
            }
            break;
        case STMT_RETURN:
            printf("RETURN ");
            print_expr(stmt->as.return_stmt.value);
            printf("\n");
            break;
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
        "    #d num1 ##;\n"
        "    #d toPrint \"\";\n"
        "    #d helloOne \"Hello 1\\n\";\n"
        "    #d helloTwo \"Hello 2\\n\";\n"
        "#end d\n"
        "\n"
        "run()iph\n"
        "\n"
        "#start f\n"
        "    #ct (start: $, end: $, fName: person) {\n"
        "        name | \"\",\n"
        "        age | ##\n"
        "    };\n"
        "    #f add(a, ## ,, b, ##) {\n"
        "        return cl(a + b);\n"
        "    };\n"
        "#end f\n"
        "\n"
        "#start c\n"
        "    p1 = $\"Jeffery\", #58#$;\n"
        "    num1.value = add(#4# , #5#);\n"
        "    if (num1.value == #9#) {\n"
        "        #repeat 2 (::1:toPrint:helloOne::2:toPrint:helloTwo::) {\n"
        "            out(toPrint);\n"
        "        }\n"
        "    } else {\n"
        "        out(\"Math failed\");\n"
        "    }\n"
        "    num1.addVariableArray(extra, str);\n"
        "    num1.deleteVariable();\n"
        "#end c\n";

    Lexer lexer;
    clex_init(&lexer, sample_iph);

    Parser parser;
    cparse_init(&parser, &lexer);

    ProgramNode* prog = cparse_program(&parser);
    if (parser.had_error) {
        printf("Parsing failed with errors.\n");
        cparse_free_program(prog);
        return 1;
    }

    printf("=== AST SUMMARY ===\n");
    printf("Includes (%d):\n", prog->include_count);
    for (int i = 0; i < prog->include_count; i++) {
        printf("  #i %.*s", prog->includes[i].path.length, prog->includes[i].path.start);
        if (prog->includes[i].alias.length > 0) {
            printf(" as %.*s", prog->includes[i].alias.length, prog->includes[i].alias.start);
        }
        printf("\n");
    }

    printf("Definitions (%d):\n", prog->def_count);
    for (int i = 0; i < prog->def_count; i++) {
        printf("  #d %.*s (%s) = ",
               prog->defs[i].name.length, prog->defs[i].name.start,
               type_name(prog->defs[i].inferred_type));
        print_expr(prog->defs[i].init_value);
        printf("\n");
    }

    printf("Has run()iph: %s\n", prog->has_run ? "YES" : "NO");

    printf("Custom Types (%d) & Functions (%d):\n", prog->custom_type_count, prog->func_count);
    for (int i = 0; i < prog->custom_type_count; i++) {
        CustomTypeNode* ct = &prog->custom_types[i];
        printf("  #ct %.*s (start='%c', end='%c', fields=%d)\n",
               ct->type_name.length, ct->type_name.start,
               ct->start_sym, ct->end_sym, ct->field_count);
    }
    for (int i = 0; i < prog->func_count; i++) {
        FuncNode* fn = &prog->funcs[i];
        printf("  #f %.*s (params=%d):\n", fn->name.length, fn->name.start, fn->param_count);
        for (int j = 0; j < fn->body_count; j++) {
            print_stmt(fn->body[j], 2);
        }
    }

    printf("Code Statements (%d):\n", prog->code_count);
    for (int i = 0; i < prog->code_count; i++) {
        print_stmt(prog->code_stmts[i], 1);
    }

    cparse_free_program(prog);
    return 0;
}

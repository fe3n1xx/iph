#include "codegen.h"
#include <stdlib.h>
#include <string.h>

// ==========================================
// 1. INDENTATION & HELPER UTILITIES
// ==========================================

static void emit_indent(Codegen* cg) {
    for (int i = 0; i < cg->indent_level; i++) {
        fprintf(cg->out, "    ");
    }
}

static int tok_is(Token tok, const char* str) {
    int len = (int)strlen(str);
    return tok.length == len && strncmp(tok.start, str, len) == 0;
}

// Find a custom type definition by its start delimiter (e.g., '$')
static CustomTypeNode* find_custom_type(Codegen* cg, char start_sym) {
    for (int i = 0; i < cg->program->custom_type_count; i++) {
        if (cg->program->custom_types[i].start_sym == start_sym) {
            return &cg->program->custom_types[i];
        }
    }
    return NULL;
}

static CustomTypeNode* find_custom_type_by_name(Codegen* cg, Token name) {
    if (name.length == 0) return NULL;
    for (int i = 0; i < cg->program->custom_type_count; i++) {
        Token t = cg->program->custom_types[i].type_name;
        if (t.length == name.length && strncmp(t.start, name.start, (size_t)name.length) == 0) {
            return &cg->program->custom_types[i];
        }
    }
    return NULL;
}

static CustomTypeNode* find_var_custom_type(Codegen* cg, Token var_name) {
    // 1. Check #c assignments (e.g., p2 = ^"Alice", #30#%;)
    for (int i = 0; i < cg->program->code_count; i++) {
        Stmt* s = cg->program->code_stmts[i];
        if (s->kind == STMT_ASSIGN &&
            s->as.assign.target->kind == EXPR_IDENT &&
            s->as.assign.value->kind == EXPR_CUSTOM_LIT) {
            Token target_tok = s->as.assign.target->as.ident.name;
            if (target_tok.length == var_name.length &&
                strncmp(target_tok.start, var_name.start, (size_t)var_name.length) == 0) {
                CustomTypeNode* by_name = find_custom_type_by_name(cg, s->as.assign.value->as.custom_lit.type_name);
                if (by_name) return by_name;
                return find_custom_type(cg, s->as.assign.value->as.custom_lit.start_sym);
            }
        }
    }

    // 2. Check #d definitions (e.g., #d p2 ^%;)
    for (int i = 0; i < cg->program->def_count; i++) {
        DefNode* d = &cg->program->defs[i];
        if (d->init_value && d->init_value->kind == EXPR_CUSTOM_LIT &&
            d->name.length == var_name.length &&
            strncmp(d->name.start, var_name.start, (size_t)var_name.length) == 0) {
            return find_custom_type(cg, d->init_value->as.custom_lit.start_sym);
        }
    }

    return NULL;
}

// Map type keyword (str, int, flt, fp, bool) to runtime enum string
static const char* type_ident_to_rt_enum(Token tok) {
    if (tok_is(tok, "int"))  return "IPH_RT_INT";
    if (tok_is(tok, "flt"))  return "IPH_RT_FLOAT";
    if (tok_is(tok, "str"))  return "IPH_RT_STRING";
    if (tok_is(tok, "bool")) return "IPH_RT_BOOL";
    if (tok_is(tok, "fp"))   return "IPH_RT_FILEPATH";
    return "IPH_RT_NULL";
}

// ==========================================
// 2. EXPRESSION CODE GENERATION
// ==========================================

static void emit_expr(Codegen* cg, Expr* expr, int raw_mode);

// Emit a literal either as an iph_var_t constructor or raw C literal (inside cl(...))
static void emit_literal(Codegen* cg, Expr* expr, int raw_mode) {
    Token tok = expr->as.literal.token;

    switch (expr->as.literal.val_type) {
        case IPH_TYPE_INT: {
            if (tok.type == TOK_RAW_NUM) {
                if (raw_mode) fprintf(cg->out, "%.*sLL", tok.length, tok.start);
                else fprintf(cg->out, "iph_make_int(NULL, %.*sLL)", tok.length, tok.start);
            } else if (tok.length == 2) { // ## -> 0
                if (raw_mode) fprintf(cg->out, "0LL");
                else fprintf(cg->out, "iph_make_int(NULL, 0LL)");
            } else { // #213# -> strip leading and trailing '#'
                if (raw_mode) fprintf(cg->out, "%.*sLL", tok.length - 2, tok.start + 1);
                else fprintf(cg->out, "iph_make_int(NULL, %.*sLL)", tok.length - 2, tok.start + 1);
            }
            break;
        }
        case IPH_TYPE_FLOAT: {
            if (tok.length == 2) { // // -> 0.0
                if (raw_mode) fprintf(cg->out, "0.0");
                else fprintf(cg->out, "iph_make_float(NULL, 0.0)");
            } else { // /3.14159/ -> strip leading and trailing '/'
                if (raw_mode) fprintf(cg->out, "%.*s", tok.length - 2, tok.start + 1);
                else fprintf(cg->out, "iph_make_float(NULL, %.*s)", tok.length - 2, tok.start + 1);
            }
            break;
        }
        case IPH_TYPE_STRING: {
            // tok already includes quotes: "Hello"
            if (raw_mode) fprintf(cg->out, "%.*s", tok.length, tok.start);
            else fprintf(cg->out, "iph_make_string(NULL, %.*s)", tok.length, tok.start);
            break;
        }
        case IPH_TYPE_BOOL: {
            int is_true = (tok.length == 8 && strncmp(tok.start, "<<True>>", 8) == 0);
            if (raw_mode) fprintf(cg->out, "%d", is_true ? 1 : 0);
            else fprintf(cg->out, "iph_make_bool(NULL, %d)", is_true ? 1 : 0);
            break;
        }
        case IPH_TYPE_FILEPATH: {
            // </home/nm> -> strip '<' and '>' and wrap in quotes
            if (raw_mode) fprintf(cg->out, "\"%.*s\"", tok.length - 2, tok.start + 1);
            else fprintf(cg->out, "iph_make_filepath(NULL, \"%.*s\")", tok.length - 2, tok.start + 1);
            break;
        }
        case IPH_TYPE_NULL:
        default:
            if (raw_mode) fprintf(cg->out, "0");
            else fprintf(cg->out, "iph_make_null(NULL)");
            break;
    }
}

// Emit property access: var.value, var.name, var.type, var.address, var.ptr, or custom_var.field
static void emit_prop_access(Codegen* cg, Expr* expr, int raw_mode) {
    Expr* obj = expr->as.prop.object;
    Token prop = expr->as.prop.property;

    // 1. Check custom type fields FIRST (so jeff.name accesses the struct field, while jeff.vName gets variable metadata)
    if (obj->kind == EXPR_IDENT && !tok_is(prop, "vName") &&
        !tok_is(prop, "type") && !tok_is(prop, "address") &&
        !tok_is(prop, "ptr") && !tok_is(prop, "value")) {
        CustomTypeNode* ct = find_var_custom_type(cg, obj->as.ident.name);
        if (ct) {
            if (raw_mode) {
                fprintf(cg->out, "(((iph_type_%.*s*)", ct->type_name.length, ct->type_name.start);
                emit_expr(cg, obj, 0);
                fprintf(cg->out, ".val.custom)->%.*s.type == IPH_RT_FLOAT ? ((iph_type_%.*s*)",
                        prop.length, prop.start, ct->type_name.length, ct->type_name.start);
                emit_expr(cg, obj, 0);
                fprintf(cg->out, ".val.custom)->%.*s.val.f : (double)((iph_type_%.*s*)",
                        prop.length, prop.start, ct->type_name.length, ct->type_name.start);
                emit_expr(cg, obj, 0);
                fprintf(cg->out, ".val.custom)->%.*s.val.i)", prop.length, prop.start);
            } else {
                fprintf(cg->out, "((iph_type_%.*s*)", ct->type_name.length, ct->type_name.start);
                emit_expr(cg, obj, 0);
                fprintf(cg->out, ".val.custom)->%.*s", prop.length, prop.start);
            }
            return;
        }
    }

    // 2. Built-in variable metadata properties
    if (tok_is(prop, "value")) {
        if (raw_mode) {
            fprintf(cg->out, "(");
            emit_expr(cg, obj, 0);
            fprintf(cg->out, ".type == IPH_RT_FLOAT ? ");
            emit_expr(cg, obj, 0);
            fprintf(cg->out, ".val.f : (double)");
            emit_expr(cg, obj, 0);
            fprintf(cg->out, ".val.i)");
        } else {
            emit_expr(cg, obj, 0);
        }
        return;
    }

    if (tok_is(prop, "name") || tok_is(prop, "vName")) {
        fprintf(cg->out, "iph_make_string(NULL, ");
        emit_expr(cg, obj, 0);
        fprintf(cg->out, ".name)");
        return;
    }

    if (tok_is(prop, "type")) {
        fprintf(cg->out, "iph_make_int(NULL, (int64_t)");
        emit_expr(cg, obj, 0);
        fprintf(cg->out, ".type)");
        return;
    }

    if (tok_is(prop, "address")) {
        fprintf(cg->out, "iph_make_int(NULL, (int64_t)");
        emit_expr(cg, obj, 0);
        fprintf(cg->out, ".address)");
        return;
    }

    if (tok_is(prop, "ptr")) {
        fprintf(cg->out, "iph_make_int(NULL, (int64_t)(uintptr_t)");
        emit_expr(cg, obj, 0);
        fprintf(cg->out, ".ptr)");
        return;
    }

    // 3. Custom ABV sub-variable access (created via .addVariableArray(name, type))
    if (raw_mode) {
        fprintf(cg->out, "(iph_get_child(&(");
        emit_expr(cg, obj, 0);
        fprintf(cg->out, "), \"%.*s\")->type == IPH_RT_FLOAT ? iph_get_child(&(", prop.length, prop.start);
        emit_expr(cg, obj, 0);
        fprintf(cg->out, "), \"%.*s\")->val.f : (double)iph_get_child(&(", prop.length, prop.start);
        emit_expr(cg, obj, 0);
        fprintf(cg->out, "), \"%.*s\")->val.i)", prop.length, prop.start);
    } else {
        fprintf(cg->out, "(*iph_get_child(&(");
        emit_expr(cg, obj, 0);
        fprintf(cg->out, "), \"%.*s\"))", prop.length, prop.start);
    }
}

static void emit_index_lvalue_ptr(Codegen* cg, Expr* expr);

static void emit_expr(Codegen* cg, Expr* expr, int raw_mode) {
    if (!expr) {
        fprintf(cg->out, "iph_make_null(NULL)");
        return;
    }

    switch (expr->kind) {
        case EXPR_LITERAL:
            emit_literal(cg, expr, raw_mode);
            break;

        case EXPR_IDENT:
            if (raw_mode) {
                fprintf(cg->out, "(iph_%.*s.type == IPH_RT_FLOAT ? iph_%.*s.val.f : (double)iph_%.*s.val.i)",
                        expr->as.ident.name.length, expr->as.ident.name.start,
                        expr->as.ident.name.length, expr->as.ident.name.start,
                        expr->as.ident.name.length, expr->as.ident.name.start);
            } else {
                fprintf(cg->out, "iph_%.*s", expr->as.ident.name.length, expr->as.ident.name.start);
            }
            break;

        case EXPR_PROP_ACCESS:
            emit_prop_access(cg, expr, raw_mode);
            break;

        case EXPR_CL:
            if (raw_mode) {
                fprintf(cg->out, "(");
                emit_expr(cg, expr->as.cl.inner, 1);
                fprintf(cg->out, ")");
            } else {
                fprintf(cg->out, "iph_make_float(NULL, (double)(");
                emit_expr(cg, expr->as.cl.inner, 1);
                fprintf(cg->out, "))");
            }
            break;

        case EXPR_UNARY:
            fprintf(cg->out, "(%.*s", expr->as.unary.op.length, expr->as.unary.op.start);
            emit_expr(cg, expr->as.unary.right, 1);
            fprintf(cg->out, ")");
            break;

        case EXPR_BINARY: {
            Token op = expr->as.binary.op;
            if (tok_is(op, "==") || tok_is(op, "!=")) {
                fprintf(cg->out, "(%siph_eq(", tok_is(op, "!=") ? "!" : "");
                emit_expr(cg, expr->as.binary.left, 0);
                fprintf(cg->out, ", ");
                emit_expr(cg, expr->as.binary.right, 0);
                fprintf(cg->out, "))");
            } else if (tok_is(op, "+") && !raw_mode) {
                fprintf(cg->out, "iph_add(");
                emit_expr(cg, expr->as.binary.left, 0);
                fprintf(cg->out, ", ");
                emit_expr(cg, expr->as.binary.right, 0);
                fprintf(cg->out, ")");
            } else {
                fprintf(cg->out, "(");
                emit_expr(cg, expr->as.binary.left, 1);
                fprintf(cg->out, " %.*s ", op.length, op.start);
                emit_expr(cg, expr->as.binary.right, 1);
                fprintf(cg->out, ")");
            }
            break;
        }

        case EXPR_CALL: {
            Token fn = expr->as.call.callee;

            // File I/O method calls on FilePath variables (e.g., fp.openf(), fp.appendf("Hi"))
            if (expr->as.call.receiver != NULL) {
                if (tok_is(fn, "openf")) {
                    fprintf(cg->out, "iph_openf(");
                    emit_expr(cg, expr->as.call.receiver, 0);
                    fprintf(cg->out, ")");
                } else if (tok_is(fn, "writef")) {
                    fprintf(cg->out, "iph_writef(");
                    emit_expr(cg, expr->as.call.receiver, 0);
                    fprintf(cg->out, ", ");
                    if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                    else fprintf(cg->out, "iph_make_null(NULL)");
                    fprintf(cg->out, ")");
                } else if (tok_is(fn, "appendf")) {
                    fprintf(cg->out, "iph_appendf(");
                    emit_expr(cg, expr->as.call.receiver, 0);
                    fprintf(cg->out, ", ");
                    if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                    else fprintf(cg->out, "iph_make_null(NULL)");
                    fprintf(cg->out, ")");
                } else if (tok_is(fn, "deletef")) {
                    fprintf(cg->out, "iph_deletef(");
                    emit_expr(cg, expr->as.call.receiver, 0);
                    fprintf(cg->out, ")");
                } else {
                    fprintf(stderr, "[Line %d] Codegen Error: Unknown method '%.*s'.\n",
                            expr->line, fn.length, fn.start);
                    cg->had_error = 1;
                }
                break;
            }

            // Standalone built-in & stdlib functions
            if (tok_is(fn, "out")) {
                fprintf(cg->out, "(");
                for (int i = 0; i < expr->as.call.arg_count; i++) {
                    if (i > 0) fprintf(cg->out, ", ");
                    fprintf(cg->out, "iph_out(");
                    emit_expr(cg, expr->as.call.args[i], 0);
                    fprintf(cg->out, ")");
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "rs")) {
                fprintf(cg->out, "iph_rs(");
                if (expr->as.call.arg_count > 0 && expr->as.call.args[0]->kind == EXPR_IDENT) {
                    Token ext = expr->as.call.args[0]->as.ident.name;
                    fprintf(cg->out, "\"./%.*s.cx\"", ext.length, ext.start);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "in")) {
                fprintf(cg->out, "iph_in(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                else fprintf(cg->out, "iph_make_null(NULL)");
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "str")) {
                fprintf(cg->out, "iph_to_str(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "int")) {
                fprintf(cg->out, "iph_to_int(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "flt")) {
                fprintf(cg->out, "iph_to_flt(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "fp")) {
                fprintf(cg->out, "iph_to_fp(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "bool")) {
                fprintf(cg->out, "iph_to_bool(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__sha256")) {
                fprintf(cg->out, "iph_sha256(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__encrypt")) {
                fprintf(cg->out, "iph_encrypt(");
                if (expr->as.call.arg_count > 1) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__decrypt")) {
                fprintf(cg->out, "iph_decrypt(");
                if (expr->as.call.arg_count > 1) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__json_get")) {
                fprintf(cg->out, "iph_json_get(");
                if (expr->as.call.arg_count > 1) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__json_add")) {
                fprintf(cg->out, "iph_json_add(");
                if (expr->as.call.arg_count > 2) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[2], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__json_remove")) {
                fprintf(cg->out, "iph_json_remove(");
                if (expr->as.call.arg_count > 1) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__time_now")) {
                fprintf(cg->out, "iph_time_now()");
            } else if (tok_is(fn, "__time_fmt")) {
                fprintf(cg->out, "iph_time_format()");
            } else if (tok_is(fn, "__sleep_ms")) {
                fprintf(cg->out, "iph_sleep_ms(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__rand_int")) {
                fprintf(cg->out, "iph_rand_int(");
                if (expr->as.call.arg_count > 1) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__rand_flt")) {
                fprintf(cg->out, "iph_rand_float()");
            } else if (tok_is(fn, "__net_listen")) {
                fprintf(cg->out, "iph_net_listen(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__net_accept")) {
                fprintf(cg->out, "iph_net_accept(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__net_connect")) {
                fprintf(cg->out, "iph_net_connect(");
                if (expr->as.call.arg_count > 1) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__net_send")) {
                fprintf(cg->out, "iph_net_send(");
                if (expr->as.call.arg_count > 1) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__net_recv")) {
                fprintf(cg->out, "iph_net_recv(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__net_close")) {
                fprintf(cg->out, "iph_net_close(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__mem_alloc")) {
                fprintf(cg->out, "iph_mem_alloc(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__mem_realloc")) {
                fprintf(cg->out, "iph_mem_realloc(");
                if (expr->as.call.arg_count > 1) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__mem_free")) {
                fprintf(cg->out, "iph_mem_free(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__mem_write_byte")) {
                fprintf(cg->out, "iph_mem_write_byte(");
                if (expr->as.call.arg_count > 2) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[2], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__mem_read_byte")) {
                fprintf(cg->out, "iph_mem_read_byte(");
                if (expr->as.call.arg_count > 1) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__mem_write_str")) {
                fprintf(cg->out, "iph_mem_write_str(");
                if (expr->as.call.arg_count > 1) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                }
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__mem_read_str")) {
                fprintf(cg->out, "iph_mem_read_str(");
                if (expr->as.call.arg_count > 0) emit_expr(cg, expr->as.call.args[0], 0);
                fprintf(cg->out, ")");
            } else if (tok_is(fn, "__mem_copy")) {
                fprintf(cg->out, "iph_mem_copy(");
                if (expr->as.call.arg_count > 2) {
                    emit_expr(cg, expr->as.call.args[0], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[1], 0);
                    fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[2], 0);
                }
                fprintf(cg->out, ")");
            } else {
                fprintf(cg->out, "iph_fn_%.*s(", fn.length, fn.start);
                for (int i = 0; i < expr->as.call.arg_count; i++) {
                    if (i > 0) fprintf(cg->out, ", ");
                    emit_expr(cg, expr->as.call.args[i], 0);
                }
                fprintf(cg->out, ")");
            }
            break;
        }

        case EXPR_CUSTOM_LIT: {
            CustomTypeNode* ct = find_custom_type_by_name(cg, expr->as.custom_lit.type_name);
            if (!ct) ct = find_custom_type(cg, expr->as.custom_lit.start_sym);
            if (!ct) {
                fprintf(cg->out, "iph_make_null(NULL)");
                break;
            }

            fprintf(cg->out, "iph_make_custom(NULL, memcpy(malloc(sizeof(iph_type_%.*s)), &(iph_type_%.*s){",
                    ct->type_name.length, ct->type_name.start,
                    ct->type_name.length, ct->type_name.start);
            for (int i = 0; i < expr->as.custom_lit.field_count; i++) {
                if (i > 0) fprintf(cg->out, ", ");
                emit_expr(cg, expr->as.custom_lit.fields[i], 0);
            }
            fprintf(cg->out, "}, sizeof(iph_type_%.*s)))", ct->type_name.length, ct->type_name.start);
            break;
        }

        case EXPR_INDEX: {
            fprintf(cg->out, "*(");
            emit_index_lvalue_ptr(cg, expr);
            fprintf(cg->out, ")");
            break;
        }

        case EXPR_ARRAY_LIT: {
            fprintf(cg->out, "({ iph_var_t _arr = iph_make_array(NULL); ");
            for (int i = 0; i < expr->as.array_lit.count; i++) {
                fprintf(cg->out, "*iph_array_slot(&_arr, %d) = ", i + 1);
                emit_expr(cg, expr->as.array_lit.elements[i], 0);
                fprintf(cg->out, "; ");
            }
            fprintf(cg->out, "_arr; })");
            break;
        }
    }
}

// ==========================================
// 3. STATEMENT CODE GENERATION
// ==========================================

static void emit_stmt(Codegen* cg, Stmt* stmt);

static void emit_stmt_list(Codegen* cg, Stmt** stmts, int count) {
    for (int i = 0; i < count; i++) {
        emit_stmt(cg, stmts[i]);
    }
}

static void emit_index_lvalue_ptr(Codegen* cg, Expr* expr) {
    if (expr->kind == EXPR_INDEX) {
        fprintf(cg->out, "iph_array_slot(");
        emit_index_lvalue_ptr(cg, expr->as.index_expr.object);
        fprintf(cg->out, ", (int64_t)(");
        emit_expr(cg, expr->as.index_expr.index, 1);
        fprintf(cg->out, "))");
    } else {
        fprintf(cg->out, "&(");
        emit_expr(cg, expr, 0);
        fprintf(cg->out, ")");
    }
}


static void emit_assignment(Codegen* cg, Stmt* stmt) {
    Expr* target = stmt->as.assign.target;
    Expr* val = stmt->as.assign.value;

    // Case 0: Array index assignment (arr[1] = val; or 3darray[1][2] = "Hello";)
    if (target->kind == EXPR_INDEX) {
        emit_indent(cg);
        fprintf(cg->out, "*(");
        emit_index_lvalue_ptr(cg, target);
        fprintf(cg->out, ") = ");
        emit_expr(cg, val, 0);
        fprintf(cg->out, ";\n");
        return;
    }

    // Case A: Direct variable assignment (e.g., x = #5#; or x = NULL;)
    if (target->kind == EXPR_IDENT) {
        Token var = target->as.ident.name;
        emit_indent(cg);
        fprintf(cg->out, "{\n");
        cg->indent_level++;

        emit_indent(cg);
        fprintf(cg->out, "char* _old_name = iph_%.*s.name;\n", var.length, var.start);

        emit_indent(cg);
        fprintf(cg->out, "iph_%.*s = ", var.length, var.start);
        emit_expr(cg, val, 0);
        fprintf(cg->out, ";\n");

        emit_indent(cg);
        fprintf(cg->out, "iph_%.*s.name = _old_name;\n", var.length, var.start);

        emit_indent(cg);
        fprintf(cg->out, "iph_bind_addr(&iph_%.*s);\n", var.length, var.start);

        cg->indent_level--;
        emit_indent(cg);
        fprintf(cg->out, "}\n");
        return;
    }

    // Case B: Property assignment (x.value = ..., x.name = ..., x.type = ..., p1.age = ...)
    if (target->kind == EXPR_PROP_ACCESS) {
        Expr* obj = target->as.prop.object;
        Token prop = target->as.prop.property;

        if (tok_is(prop, "address")) {
            fprintf(stderr, "[Line %d] Codegen Error: '.address' is read-only and cannot be modified.\n", stmt->line);
            cg->had_error = 1;
            return;
        }

        if (tok_is(prop, "value")) {
            emit_indent(cg);
            fprintf(cg->out, "{\n");
            cg->indent_level++;

            emit_indent(cg);
            fprintf(cg->out, "iph_var_t _tmp = ");
            emit_expr(cg, val, 0);
            fprintf(cg->out, ";\n");

            emit_indent(cg);
            emit_expr(cg, obj, 0);
            fprintf(cg->out, ".type = _tmp.type;\n");

            emit_indent(cg);
            emit_expr(cg, obj, 0);
            fprintf(cg->out, ".val = _tmp.val;\n");

            cg->indent_level--;
            emit_indent(cg);
            fprintf(cg->out, "}\n");
            return;
        }

        if (tok_is(prop, "name") || tok_is(prop, "vName")) {
            emit_indent(cg);
            fprintf(cg->out, "if (");
            emit_expr(cg, obj, 0);
            fprintf(cg->out, ".name) free(");
            emit_expr(cg, obj, 0);
            fprintf(cg->out, ".name);\n");

            emit_indent(cg);
            emit_expr(cg, obj, 0);
            if (val->kind == EXPR_IDENT) {
                Token new_name = val->as.ident.name;
                fprintf(cg->out, ".name = strdup(\"%.*s\");\n", new_name.length, new_name.start);
            } else {
                fprintf(cg->out, ".name = strdup(iph_to_str(");
                emit_expr(cg, val, 0);
                fprintf(cg->out, ").val.s);\n");
            }
            return;
        }

        if (tok_is(prop, "type")) {
            emit_indent(cg);
            emit_expr(cg, obj, 0);
            if (val->kind == EXPR_IDENT) {
                fprintf(cg->out, ".type = %s;\n", type_ident_to_rt_enum(val->as.ident.name));
            } else {
                fprintf(cg->out, ".type = (iph_rt_type_t)iph_to_int(");
                emit_expr(cg, val, 0);
                fprintf(cg->out, ").val.i;\n");
            }
            return;
        }

     // Check if target object is a #ct custom type
    if (obj->kind == EXPR_IDENT) {
        CustomTypeNode* ct = find_var_custom_type(cg, obj->as.ident.name);
        if (ct) {
            emit_indent(cg);
            emit_prop_access(cg, target, 0);
            fprintf(cg->out, " = ");
            emit_expr(cg, val, 0);
            fprintf(cg->out, ";\n");
            return;
        }
    }

    // Otherwise, assign to custom ABV sub-variable created via .addVariableArray()
    emit_indent(cg);
    fprintf(cg->out, "{\n");
    cg->indent_level++;
    emit_indent(cg);
    fprintf(cg->out, "iph_var_t* _sub = iph_get_child(&(");
    emit_expr(cg, obj, 0);
    fprintf(cg->out, "), \"%.*s\");\n", prop.length, prop.start);
    emit_indent(cg);
    fprintf(cg->out, "char* _sub_name = _sub->name;\n");
    emit_indent(cg);
    fprintf(cg->out, "*_sub = ");
    emit_expr(cg, val, 0);
    fprintf(cg->out, ";\n");
    emit_indent(cg);
    fprintf(cg->out, "_sub->name = _sub_name;\n");
    emit_indent(cg);
    fprintf(cg->out, "iph_bind_addr(_sub);\n");
    cg->indent_level--;
    emit_indent(cg);
    fprintf(cg->out, "}\n");

    }
}

static void emit_stmt(Codegen* cg, Stmt* stmt) {
    if (!stmt) return;

    switch (stmt->kind) {
        case STMT_ASSIGN:
            emit_assignment(cg, stmt);
            break;

        case STMT_EXPR:
            emit_indent(cg);
            emit_expr(cg, stmt->as.expr_stmt.expr, 0);
            fprintf(cg->out, ";\n");
            break;

        case STMT_VAR_METHOD: {
            Token var = stmt->as.var_method.var_name;
            Token method = stmt->as.var_method.method_name;
            emit_indent(cg);
            if (tok_is(method, "deleteVariable")) {
                fprintf(cg->out, "iph_delete_var(&iph_%.*s);\n", var.length, var.start);
            } else if (tok_is(method, "addVariableArray")) {
                Token sub_name = stmt->as.var_method.arg_name;
                const char* rt_type = type_ident_to_rt_enum(stmt->as.var_method.arg_type);
                fprintf(cg->out, "iph_add_var_array(&iph_%.*s, \"%.*s\", %s);\n",
                        var.length, var.start,
                        sub_name.length, sub_name.start,
                        rt_type);
            }
            break;
        }

        case STMT_IF:
            emit_indent(cg);
            fprintf(cg->out, "if (");
            emit_expr(cg, stmt->as.if_stmt.condition, 1);
            fprintf(cg->out, ") {\n");
            cg->indent_level++;
            emit_stmt_list(cg, stmt->as.if_stmt.then_branch, stmt->as.if_stmt.then_count);
            cg->indent_level--;
            emit_indent(cg);
            fprintf(cg->out, "}");
            if (stmt->as.if_stmt.else_count > 0) {
                fprintf(cg->out, " else {\n");
                cg->indent_level++;
                emit_stmt_list(cg, stmt->as.if_stmt.else_branch, stmt->as.if_stmt.else_count);
                cg->indent_level--;
                emit_indent(cg);
                fprintf(cg->out, "}");
            }
            fprintf(cg->out, "\n");
            break;

        case STMT_REPEAT: {
            int loop_id = stmt->line;
            emit_indent(cg);
            fprintf(cg->out, "for (int64_t _rep_%d = 1; _rep_%d <= (int64_t)(", loop_id, loop_id);
            emit_expr(cg, stmt->as.repeat_stmt.count, 1);
            fprintf(cg->out, "); _rep_%d++) {\n", loop_id);
            cg->indent_level++;

            // Emit algorithm schedule rules at top of each iteration
            for (int i = 0; i < stmt->as.repeat_stmt.algo_count; i++) {
                AlgoRule* rule = &stmt->as.repeat_stmt.algos[i];
                emit_indent(cg);
                fprintf(cg->out, "if (_rep_%d == (int64_t)(", loop_id);
                emit_expr(cg, rule->iteration, 1);
                fprintf(cg->out, ")) {\n");
                cg->indent_level++;

                emit_indent(cg);
                fprintf(cg->out, "iph_%.*s = ", rule->target_var.length, rule->target_var.start);
                emit_expr(cg, rule->value_expr, 0);
                fprintf(cg->out, ";\n");

                emit_indent(cg);
                fprintf(cg->out, "iph_bind_addr(&iph_%.*s);\n", rule->target_var.length, rule->target_var.start);

                cg->indent_level--;
                emit_indent(cg);
                fprintf(cg->out, "}\n");
            }

            emit_stmt_list(cg, stmt->as.repeat_stmt.body, stmt->as.repeat_stmt.body_count);
            cg->indent_level--;
            emit_indent(cg);
            fprintf(cg->out, "}\n");
            break;
        }

        case STMT_RETURN:
            emit_indent(cg);
            if (stmt->as.return_stmt.value) {
                fprintf(cg->out, "return ");
                emit_expr(cg, stmt->as.return_stmt.value, 0);
                fprintf(cg->out, ";\n");
            } else {
                fprintf(cg->out, "return iph_make_null(NULL);\n");
            }
            break;
    }
}
// ==========================================
// 4. TOP-LEVEL PROGRAM EMISSION
// ==========================================

static int is_var_declared(ProgramNode* prog, Token name, char** extra_vars, int extra_count) {
    for (int i = 0; i < prog->def_count; i++) {
        Token d = prog->defs[i].name;
        if (d.length == name.length && strncmp(d.start, name.start, name.length) == 0) {
            return 1;
        }
    }
    for (int i = 0; i < extra_count; i++) {
        if ((int)strlen(extra_vars[i]) == name.length &&
            strncmp(extra_vars[i], name.start, name.length) == 0) {
            return 1;
        }
    }
    return 0;
}

// Collect variables assigned in #c that weren't explicitly listed in #d
static char** collect_implicit_vars(ProgramNode* prog, int* out_count) {
    char** list = NULL;
    int count = 0;

    for (int i = 0; i < prog->code_count; i++) {
        Stmt* s = prog->code_stmts[i];
        if (s->kind == STMT_ASSIGN && s->as.assign.target->kind == EXPR_IDENT) {
            Token name = s->as.assign.target->as.ident.name;
            if (!is_var_declared(prog, name, list, count)) {
                char* copy = (char*)malloc(name.length + 1);
                memcpy(copy, name.start, name.length);
                copy[name.length] = '\0';
                list = (char**)realloc(list, sizeof(char*) * (count + 1));
                list[count++] = copy;
            }
        }
    }

    *out_count = count;
    return list;
}

static void emit_custom_types(Codegen* cg) {
    for (int i = 0; i < cg->program->custom_type_count; i++) {
        CustomTypeNode* ct = &cg->program->custom_types[i];
        if (ct->type_name.length == 0) continue;

        fprintf(cg->out, "typedef struct {\n");
        for (int j = 0; j < ct->field_count; j++) {
            CustomField* f = &ct->fields[j];
            fprintf(cg->out, "    iph_var_t %.*s;\n", f->name.length, f->name.start);
        }
        fprintf(cg->out, "} iph_type_%.*s;\n\n", ct->type_name.length, ct->type_name.start);
    }
}

static int is_func_local_declared(Codegen* cg, FuncNode* fn, Token name, char** locals, int local_count) {
    // Check function parameters
    for (int p = 0; p < fn->param_count; p++) {
        Token param = fn->params[p].name;
        if (param.length == name.length && strncmp(param.start, name.start, name.length) == 0) {
            return 1;
        }
    }
    // Check global #d definitions
    for (int d = 0; d < cg->program->def_count; d++) {
        Token def = cg->program->defs[d].name;
        if (def.length == name.length && strncmp(def.start, name.start, name.length) == 0) {
            return 1;
        }
    }
    // Check already-collected locals in this function
    for (int i = 0; i < local_count; i++) {
        if ((int)strlen(locals[i]) == name.length && strncmp(locals[i], name.start, name.length) == 0) {
            return 1;
        }
    }
    return 0;
}

static void collect_func_locals(Codegen* cg, FuncNode* fn, Stmt** stmts, int count, char*** locals, int* local_count) {
    for (int i = 0; i < count; i++) {
        Stmt* s = stmts[i];
        if (!s) continue;
        if (s->kind == STMT_ASSIGN && s->as.assign.target->kind == EXPR_IDENT) {
            Token name = s->as.assign.target->as.ident.name;
            if (!is_func_local_declared(cg, fn, name, *locals, *local_count)) {
                char* copy = (char*)malloc((size_t)name.length + 1);
                memcpy(copy, name.start, (size_t)name.length);
                copy[name.length] = '\0';
                *locals = (char**)realloc(*locals, sizeof(char*) * (size_t)(*local_count + 1));
                (*locals)[(*local_count)++] = copy;
            }
        } else if (s->kind == STMT_IF) {
            collect_func_locals(cg, fn, s->as.if_stmt.then_branch, s->as.if_stmt.then_count, locals, local_count);
            collect_func_locals(cg, fn, s->as.if_stmt.else_branch, s->as.if_stmt.else_count, locals, local_count);
        } else if (s->kind == STMT_REPEAT) {
            collect_func_locals(cg, fn, s->as.repeat_stmt.body, s->as.repeat_stmt.body_count, locals, local_count);
        }
    }
}

static void emit_functions(Codegen* cg) {
    // 1. Forward-declare all #f functions so any function can call any other function regardless of header order
    for (int i = 0; i < cg->program->func_count; i++) {
        FuncNode* fn = &cg->program->funcs[i];
        if (!fn->is_global) {
            fprintf(cg->out, "static ");
        }
        fprintf(cg->out, "iph_var_t iph_fn_%.*s(", fn->name.length, fn->name.start);
        if (fn->param_count == 0) {
            fprintf(cg->out, "void");
        } else {
            for (int p = 0; p < fn->param_count; p++) {
                if (p > 0) fprintf(cg->out, ", ");
                fprintf(cg->out, "iph_var_t iph_%.*s",
                        fn->params[p].name.length, fn->params[p].name.start);
            }
        }
        fprintf(cg->out, ");\n");
    }
    if (cg->program->func_count > 0) fprintf(cg->out, "\n");

    // 2. Emit full function definitions
    for (int i = 0; i < cg->program->func_count; i++) {
        FuncNode* fn = &cg->program->funcs[i];
        if (!fn->is_global) {
            fprintf(cg->out, "static ");
        }
        fprintf(cg->out, "iph_var_t iph_fn_%.*s(", fn->name.length, fn->name.start);

        if (fn->param_count == 0) {
            fprintf(cg->out, "void");
        } else {
            for (int p = 0; p < fn->param_count; p++) {
                if (p > 0) fprintf(cg->out, ", ");
                fprintf(cg->out, "iph_var_t iph_%.*s",
                        fn->params[p].name.length, fn->params[p].name.start);
            }
        }
        fprintf(cg->out, ") {\n");

        cg->indent_level = 1;
        for (int p = 0; p < fn->param_count; p++) {
            emit_indent(cg);
            fprintf(cg->out, "iph_bind_addr(&iph_%.*s);\n",
                    fn->params[p].name.length, fn->params[p].name.start);
        }

        // Declare any local #d variables inside this function
        char** locals = NULL;
        int local_count = 0;
        collect_func_locals(cg, fn, fn->body, fn->body_count, &locals, &local_count);
        for (int l = 0; l < local_count; l++) {
            emit_indent(cg);
            fprintf(cg->out, "iph_var_t iph_%s = iph_make_null(\"%s\");\n", locals[l], locals[l]);
            emit_indent(cg);
            fprintf(cg->out, "iph_bind_addr(&iph_%s);\n", locals[l]);
            free(locals[l]);
        }
        free(locals);

        emit_stmt_list(cg, fn->body, fn->body_count);

        emit_indent(cg);
        fprintf(cg->out, "return iph_make_null(NULL);\n");
        cg->indent_level = 0;
        fprintf(cg->out, "}\n\n");
    }
}



int codegen_emit_c(ProgramNode* program, FILE* out_file, const char* runtime_header_path) {
    Codegen cg;
    cg.out = out_file;
    cg.program = program;
    cg.indent_level = 0;
    cg.had_error = 0;

    // 1. Runtime Header
    fprintf(cg.out, "#include \"%s\"\n\n", runtime_header_path);

    // 2. Custom Types (#ct)
    emit_custom_types(&cg);

    // 3. Global Variable Declarations (#d + implicit #c vars)
    for (int i = 0; i < program->def_count; i++) {
        DefNode* d = &program->defs[i];
        if (!d->is_global) fprintf(cg.out, "static ");
        fprintf(cg.out, "iph_var_t iph_%.*s;\n", d->name.length, d->name.start);
    }

    int implicit_count = 0;
    char** implicit_vars = collect_implicit_vars(program, &implicit_count);
    for (int i = 0; i < implicit_count; i++) {
        fprintf(cg.out, "static iph_var_t iph_%s;\n", implicit_vars[i]);
    }
    fprintf(cg.out, "\n");

    // 4. User Functions (#f)
    emit_functions(&cg);

    // 5. Main Entry Point (#c)
    fprintf(cg.out, "int main(int argc, char** argv) {\n");
    cg.indent_level = 1;

    emit_indent(&cg);
    fprintf(cg.out, "(void)argc; (void)argv;\n");

    // Initialize runtime CLI argument array if run(arg[N])iph was specified
    if (program->run_arg_name.length > 0) {
        if (program->run_arg_count > 0) {
            emit_indent(&cg);
            fprintf(cg.out, "if (argc - 1 < %d) {\n", program->run_arg_count);
            cg.indent_level++;
            emit_indent(&cg);
            fprintf(cg.out, "fprintf(stderr, \"Runtime Error: Expected at least %d CLI argument(s), got %%d.\\n\", argc - 1);\n",
                    program->run_arg_count);
            emit_indent(&cg);
            fprintf(cg.out, "return 1;\n");
            cg.indent_level--;
            emit_indent(&cg);
            fprintf(cg.out, "}\n");
        }

        emit_indent(&cg);
        fprintf(cg.out, "iph_var_t iph_%.*s = iph_make_array(\"%.*s\");\n",
                program->run_arg_name.length, program->run_arg_name.start,
                program->run_arg_name.length, program->run_arg_name.start);

        emit_indent(&cg);
        fprintf(cg.out, "iph_bind_addr(&iph_%.*s);\n",
                program->run_arg_name.length, program->run_arg_name.start);

        emit_indent(&cg);
        fprintf(cg.out, "for (int _ai = 1; _ai < argc; _ai++) {\n");
        cg.indent_level++;
        emit_indent(&cg);
        fprintf(cg.out, "*iph_array_slot(&iph_%.*s, _ai) = iph_make_string(NULL, argv[_ai]);\n",
                program->run_arg_name.length, program->run_arg_name.start);
        cg.indent_level--;
        emit_indent(&cg);
        fprintf(cg.out, "}\n");
    }

    // Initialize #d variables with their runtime metadata names & addresses
    for (int i = 0; i < program->def_count; i++) {
        DefNode* d = &program->defs[i];
        emit_indent(&cg);
        if (d->array_dims > 0) {
            fprintf(cg.out, "iph_%.*s = iph_make_array(\"%.*s\");\n",
                    d->name.length, d->name.start, d->name.length, d->name.start);
        } else {
            fprintf(cg.out, "iph_%.*s = ", d->name.length, d->name.start);
            emit_expr(&cg, d->init_value, 0);
            fprintf(cg.out, ";\n");

            emit_indent(&cg);
            fprintf(cg.out, "iph_%.*s.name = iph_strdup(\"%.*s\");\n",
                    d->name.length, d->name.start, d->name.length, d->name.start);
        }

        emit_indent(&cg);
        fprintf(cg.out, "iph_bind_addr(&iph_%.*s);\n", d->name.length, d->name.start);
    }

    // Initialize implicit variables to NULL with their metadata names
    for (int i = 0; i < implicit_count; i++) {
        emit_indent(&cg);
        fprintf(cg.out, "iph_%s = iph_make_null(\"%s\");\n", implicit_vars[i], implicit_vars[i]);
        emit_indent(&cg);
        fprintf(cg.out, "iph_bind_addr(&iph_%s);\n", implicit_vars[i]);
        free(implicit_vars[i]);
    }
    free(implicit_vars);

    if (program->def_count > 0 || implicit_count > 0 || program->run_arg_name.length > 0) {
        fprintf(cg.out, "\n");
    }

    // Emit #start c executable statements
    emit_stmt_list(&cg, program->code_stmts, program->code_count);

    emit_indent(&cg);
    fprintf(cg.out, "return 0;\n");
    cg.indent_level = 0;
    fprintf(cg.out, "}\n");

    return !cg.had_error;
}

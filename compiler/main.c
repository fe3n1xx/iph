#include "clex/clex.h"
#include "cparse/cparse.h"
#include "codegen/codegen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
    #include <io.h>
    #include <process.h>
    #define access _access
    #define F_OK 0
    #define getpid _getpid
#else
    #include <unistd.h>
#endif

static void print_banner(void) {
    printf("\n");
    printf("  ___ ____  _   _  ____ \n");
    printf(" |_ _|  _ \\| | | |/ ___|\n");
    printf("  | || |_) | |_| | |    \n");
    printf("  | ||  __/|  _  | |___ \n");
    printf(" |___|_|   |_| |_|\\____|\n");
    printf("  IPH Language Compiler v1.0dev\n");
    printf(" ----------------------------------------\n");
}

static char* read_file(const char* path) {
    FILE* file = fopen(path, "rb");
    if (!file) {
        fprintf(stderr, "Error: Could not open file '%s'.\n", path);
        return NULL;
    }

    fseek(file, 0L, SEEK_END);
    long file_size = ftell(file);
    rewind(file);

    char* buffer = (char*)malloc(file_size + 1);
    if (!buffer) {
        fprintf(stderr, "Error: Out of memory reading '%s'.\n", path);
        fclose(file);
        return NULL;
    }

    size_t bytes_read = fread(buffer, sizeof(char), file_size, file);
    buffer[bytes_read] = '\0';
    fclose(file);
    return buffer;
}

static void resolve_runtime_path(const char* argv0, char* out_buf, size_t buf_size) {
    const char* last_slash = strrchr(argv0, '/');
    if (last_slash) {
        size_t dir_len = (size_t)(last_slash - argv0);
        snprintf(out_buf, buf_size, "%.*s/runtime/iph_runtime.h", (int)dir_len, argv0);
        if (access(out_buf, F_OK) == 0) return;
    }

    if (access("/usr/local/include/iph/iph_runtime.h", F_OK) == 0) {
        snprintf(out_buf, buf_size, "/usr/local/include/iph/iph_runtime.h");
        return;
    }

    snprintf(out_buf, buf_size, "runtime/iph_runtime.h");
}
// Resolve a .h.iph/.h.ip header: 1) input file directory, 2) built-in include/iph directory
static int resolve_header_path(const char* input_dir, const char* rel_name, const char* argv0, char* out_buf, size_t buf_size) {
    // 1. Check local / input file directory first
    snprintf(out_buf, buf_size, "%s%s", input_dir, rel_name);
    if (access(out_buf, F_OK) == 0) {
        return 1;
    }

    // 2. Check relative to the iphc binary location (<bin>/include/iph/ or <bin>/../include/iph/)
    const char* last_slash = strrchr(argv0, '/');
    const char* last_bslash = strrchr(argv0, '\\');
    if (last_bslash && (!last_slash || last_bslash > last_slash)) {
        last_slash = last_bslash;
    }

    if (last_slash) {
        size_t dir_len = (size_t)(last_slash - argv0);
        snprintf(out_buf, buf_size, "%.*s/include/iph/%s", (int)dir_len, argv0, rel_name);
        if (access(out_buf, F_OK) == 0) return 1;

        snprintf(out_buf, buf_size, "%.*s/../include/iph/%s", (int)dir_len, argv0, rel_name);
        if (access(out_buf, F_OK) == 0) return 1;
    }

    // 3. Standard system installation directories (when invoked via PATH)
    snprintf(out_buf, buf_size, "/usr/local/include/iph/%s", rel_name);
    if (access(out_buf, F_OK) == 0) return 1;

    snprintf(out_buf, buf_size, "/opt/homebrew/include/iph/%s", rel_name);
    if (access(out_buf, F_OK) == 0) return 1;

    snprintf(out_buf, buf_size, "C:/Program Files/iphc/include/iph/%s", rel_name);
    if (access(out_buf, F_OK) == 0) return 1;

    return 0;
}


static void get_dir_prefix(const char* filepath, char* out_dir, size_t buf_size) {
    const char* last_slash = strrchr(filepath, '/');
    if (last_slash) {
        size_t len = (size_t)(last_slash - filepath + 1);
        if (len >= buf_size) len = buf_size - 1;
        memcpy(out_dir, filepath, len);
        out_dir[len] = '\0';
    } else {
        out_dir[0] = '\0';
    }
}

static int ends_with(const char* str, const char* suffix) {
    size_t str_len = strlen(str);
    size_t suf_len = strlen(suffix);
    if (suf_len > str_len) return 0;
    return strcmp(str + str_len - suf_len, suffix) == 0;
}

static int merge_header_file(ProgramNode* main_prog, const char* header_path) {
    char* src = read_file(header_path);
    if (!src) return 0;

    Lexer lex;
    clex_init(&lex, src);

    Parser parser;
    cparse_init(&parser, &lex);

    ProgramNode* hdr = cparse_program(&parser);
    if (parser.had_error) {
        cparse_free_program(hdr);
        free(src);
        return 0;
    }

    for (int i = 0; i < hdr->def_count; i++) {
        if (hdr->defs[i].is_global) {
            main_prog->defs = (DefNode*)realloc(main_prog->defs, sizeof(DefNode) * (main_prog->def_count + 1));
            main_prog->defs[main_prog->def_count++] = hdr->defs[i];
            hdr->defs[i].init_value = NULL;
        }
    }

    for (int i = 0; i < hdr->custom_type_count; i++) {
        if (hdr->custom_types[i].is_global) {
            main_prog->custom_types = (CustomTypeNode*)realloc(
                main_prog->custom_types,
                sizeof(CustomTypeNode) * (main_prog->custom_type_count + 1)
            );
            main_prog->custom_types[main_prog->custom_type_count++] = hdr->custom_types[i];
            hdr->custom_types[i].fields = NULL;
        }
    }

    for (int i = 0; i < hdr->func_count; i++) {
        if (hdr->funcs[i].is_global) {
            main_prog->funcs = (FuncNode*)realloc(main_prog->funcs, sizeof(FuncNode) * (main_prog->func_count + 1));
            main_prog->funcs[main_prog->func_count++] = hdr->funcs[i];
            hdr->funcs[i].params = NULL;
            hdr->funcs[i].body = NULL;
            hdr->funcs[i].body_count = 0;
        }
    }

    cparse_free_program(hdr);
    return 1;
}
// Pre-scan source for #i <header.h.iph> and register any #global #ct delimiters before parsing main file
static void preregister_header_custom_types(Parser* main_parser, const char* source, const char* input_path, const char* argv0) {
    char input_dir[512];
    get_dir_prefix(input_path, input_dir, sizeof(input_dir));

    Lexer scan_lex;
    clex_init(&scan_lex, source);

    for (;;) {
        Token tok = clex_next_token(&scan_lex);
        if (tok.type == TOK_EOF || tok.type == TOK_ERROR) break;

        if (tok.type == TOK_DIRECTIVE && tok.length == 2 && strncmp(tok.start, "#i", 2) == 0) {
            Token path_tok = clex_next_token(&scan_lex);
            if (path_tok.type == TOK_FILEPATH && path_tok.length > 2) {
                char rel_name[256];
                int raw_len = path_tok.length - 2;
                if (raw_len < (int)sizeof(rel_name)) {
                    memcpy(rel_name, path_tok.start + 1, (size_t)raw_len);
                    rel_name[raw_len] = '\0';

                    if (ends_with(rel_name, ".h.iph") || ends_with(rel_name, ".h.ip")) {
                        char full_path[768];
                        if (resolve_header_path(input_dir, rel_name, argv0, full_path, sizeof(full_path))) {
                            char* hdr_src = read_file(full_path);
                            if (hdr_src) {
                                Lexer hlex;
                                clex_init(&hlex, hdr_src);
                                Parser hparse;
                                cparse_init(&hparse, &hlex);
                                ProgramNode* hdr = cparse_program(&hparse);
                                for (int i = 0; i < hdr->custom_type_count; i++) {
                                    if (hdr->custom_types[i].is_global) {
                                        cparse_register_custom_type(main_parser, hdr->custom_types[i]);
                                        hdr->custom_types[i].fields = NULL;
                                    }
                                }
                                cparse_free_program(hdr);
                                free(hdr_src);
                            }
                        }
                    }
                }
            }
        }
    }
}

static int process_includes(ProgramNode* program, const char* input_path, const char* output_path, const char* argv0, int quiet) {
    char input_dir[512];
    char out_dir[512];
    get_dir_prefix(input_path, input_dir, sizeof(input_dir));
    get_dir_prefix(output_path, out_dir, sizeof(out_dir));

    for (int i = 0; i < program->include_count; i++) {
        IncludeNode* inc = &program->includes[i];
        char rel_name[256];
        int raw_len = inc->path.length - 2;
        if (raw_len <= 0 || raw_len >= (int)sizeof(rel_name)) continue;
        memcpy(rel_name, inc->path.start + 1, raw_len);
        rel_name[raw_len] = '\0';

        if (ends_with(rel_name, ".biiph") || ends_with(rel_name, ".biiphf")) {
            continue;
        }

        char full_inc_path[768];
        snprintf(full_inc_path, sizeof(full_inc_path), "%s%s", input_dir, rel_name);

        if (ends_with(rel_name, ".e.iph") || ends_with(rel_name, ".e.ip")) {
            char ext_out_name[1024];
            if (inc->alias.length > 0) {
                snprintf(ext_out_name, sizeof(ext_out_name), "%s%.*s.cx",
                         out_dir, inc->alias.length, inc->alias.start);
            } else {
                const char* dot = strstr(rel_name, ".e.ip");
                int base_len = dot ? (int)(dot - rel_name) : (int)strlen(rel_name);
                snprintf(ext_out_name, sizeof(ext_out_name), "%s%.*s.cx", out_dir, base_len, rel_name);
            }

            if (!quiet) {
                printf("  [EXT] Building extension '%s' -> '%s'\n", rel_name, ext_out_name);
            }

            char cmd[2048];
            snprintf(cmd, sizeof(cmd), "%s --quiet \"%s\" -o \"%s\"", argv0, full_inc_path, ext_out_name);
            if (system(cmd) != 0) {
                fprintf(stderr, "  [ERR] Failed to compile extension '%s'.\n", full_inc_path);
                return 0;
            }
            continue;
        }

        // 3. Header file (<utils.h.iph> or <math.h.iph>)
        char resolved_hdr[768];
        if (!resolve_header_path(input_dir, rel_name, argv0, resolved_hdr, sizeof(resolved_hdr))) {
            fprintf(stderr, "  [ERR] Header '%s' not found locally or in built-in include directory.\n", rel_name);
            return 0;
        }

        if (!quiet) {
            printf("  [INC] Merging header '%s'\n", resolved_hdr);
        }
        if (!merge_header_file(program, resolved_hdr)) {
            fprintf(stderr, "  [ERR] Failed to include header '%s'.\n", resolved_hdr);
            return 0;
        }

    }

    return 1;
}

int main(int argc, char** argv) {
    const char* input_path = NULL;
    const char* output_path = "a.cx";
    int keep_c = 0;
    int quiet = 0;
    int check_only = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            output_path = argv[++i];
        } else if (strcmp(argv[i], "--emit-c") == 0) {
            keep_c = 1;
        } else if (strcmp(argv[i], "--quiet") == 0 || strcmp(argv[i], "-q") == 0) {
            quiet = 1;
        } else if (argv[i][0] != '-') {
            input_path = argv[i];
        } else if (strcmp(argv[i], "--check") == 0) {
            check_only = 1;
            quiet = 1;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            return 1;
        }
    }

    if (!quiet) {
        print_banner();
    }

    if (!input_path) {
        fprintf(stderr, "Usage: %s <input.iph> [-o <output.cx>] [--emit-c] [--quiet]\n\n", argv[0]);
        return 1;
    }

    char* source = read_file(input_path);
    if (!source) return 1;

    if (!quiet) {
        printf("  [1/3] Lexing & parsing '%s'...\n", input_path);
    }

    Lexer lexer;
    clex_init(&lexer, source);

    Parser parser;
    cparse_init(&parser, &lexer);
    preregister_header_custom_types(&parser, source, input_path, argv[0]);

    

    ProgramNode* program = cparse_program(&parser);
    if (parser.had_error) {
        cparse_free_program(program);
        free(source);
        return 1;
    }

    if (!process_includes(program, input_path, output_path, argv[0], quiet)) {
        cparse_free_program(program);
        free(source);
        return 1;
    }

    if (!quiet) {
        printf("  [2/3] Generating C code...\n");
    }

    char temp_c_path[512];
    if (keep_c) {
        snprintf(temp_c_path, sizeof(temp_c_path), "%s.c", output_path);
    } else {
        snprintf(temp_c_path, sizeof(temp_c_path), "/tmp/iph_out_%d.c", (int)getpid());
    }

    FILE* c_out = fopen(temp_c_path, "w");
    if (!c_out) {
        fprintf(stderr, "Error: Could not create intermediate C file '%s'.\n", temp_c_path);
        cparse_free_program(program);
        free(source);
        return 1;
    }

    char runtime_path[512];
    resolve_runtime_path(argv[0], runtime_path, sizeof(runtime_path));

    int codegen_ok = codegen_emit_c(program, c_out, runtime_path);
    fclose(c_out);

    cparse_free_program(program);
    free(source);

    if (!codegen_ok) {
        if (!keep_c) remove(temp_c_path);
        return 1;
    }

    if (check_only) {
        remove(temp_c_path);
        return 0;
    }


    if (!quiet) {
        printf("  [3/3] Compiling executable '%s' via GCC...\n", output_path);
    }

    char gcc_cmd[1024];
#ifdef _WIN32
    snprintf(gcc_cmd, sizeof(gcc_cmd), "gcc -O2 \"%s\" -o \"%s\" -lws2_32", temp_c_path, output_path);
#else
    snprintf(gcc_cmd, sizeof(gcc_cmd), "gcc -O2 \"%s\" -o \"%s\"", temp_c_path, output_path);
#endif


    int gcc_status = system(gcc_cmd);
    if (!keep_c) {
        remove(temp_c_path);
    } else if (!quiet) {
        printf("  [C]   Saved generated C code to '%s'\n", temp_c_path);
    }

    if (gcc_status != 0) {
        fprintf(stderr, "Error: GCC compilation failed (exit status %d).\n", gcc_status);
        return 1;
    }

    if (!quiet) {
        printf(" ----------------------------------------\n");
        printf("  Success! Built '%s'\n", output_path);
        printf("  Thank you for using IPH!\n\n");
    }

    return 0;
}

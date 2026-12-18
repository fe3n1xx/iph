#ifndef CODEGEN_H
#define CODEGEN_H

#include "../cparse/cparse.h"
#include <stdio.h>

typedef struct {
    FILE* out;
    ProgramNode* program;
    int indent_level;
    int had_error;
} Codegen;

// Generates C source code from the parsed ProgramNode into `out_file`.
// Returns 1 on success, 0 if an error occurred during code generation.
int codegen_emit_c(ProgramNode* program, FILE* out_file, const char* runtime_header_path);

#endif

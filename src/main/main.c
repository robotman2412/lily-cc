
// SPDX-FileCopyrightText: 2024-2025 Julian Scheffers <julian@scheffers.net>
// SPDX-FileType: SOURCE
// SPDX-License-Identifier: MIT

#include "asm_print.h"
#include "backend.h"
#include "c_ast.h"
#include "c_compile.h"
#include "c_compiler.h"
#include "c_ir.h"
#include "c_lower.h"
#include "c_parser.h"
#include "codegen.h"
#include "ir.h"
#include "ir_serialization.h"
#include "optimizer.h"

#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool           optimize        = false;
static opt_level_t    opt_level       = OPT_LEVEL_2;
static vec_opt_pass_t selected_passes = VEC_INIT;
static bool           emit_ir         = false;
static bool           dump_ast        = false;
static bool           dump_cir        = false;
static bool           selected        = false;
static bool           ssa             = false;

typedef enum {
    INPUT_AUTO,
    INPUT_C,
    INPUT_IR,
} input_language_t;

static input_language_t input_language = INPUT_AUTO;

static struct {
    char const *name;
    opt_level_t level;
} const opt_levels[] = {
    {"0", OPT_LEVEL_0},
    {"1", OPT_LEVEL_1},
    {"2", OPT_LEVEL_2},
    {"3", OPT_LEVEL_3},
    {"fast", OPT_LEVEL_FAST},
    {"s", OPT_LEVEL_SIZE},
    {"z", OPT_LEVEL_AGGRESSIVE_SIZE},
    {"g", OPT_LEVEL_DEBUG},
};

static void print_passes(void) {
    opt_passes_t passes = opt_pass_get_all();
    for (size_t i = 0; i < passes.passes_len; i++) {
        opt_pass_t const *pass = &passes.passes[i];
        printf("  %s: %s\n      %s\n", pass->id, pass->name, pass->brief);
    }
}

static bool print_pass_info(char const *id) {
    opt_pass_t const *pass = opt_pass_get(id);
    if (!pass) {
        fprintf(stderr, "Unknown optimization pass: '%s'\n", id);
        return false;
    }
    printf("%s: %s\n%s\n\n%s\n\nEnabled at:", pass->id, pass->name, pass->brief, pass->desc);
    for (size_t i = 0; i < sizeof(opt_levels) / sizeof(*opt_levels); i++) {
        if (pass->opt_levels & (1u << opt_levels[i].level)) {
            printf(" -O%s", opt_levels[i].name);
        }
    }
    printf("\n");
    return true;
}

static void print_help(char const *program) {
    printf(
        "Usage: %s [options] file...\n"
        "Compile C source or Lily-CC IR files to assembly on standard output.\n\n"
        "Options:\n"
        "  -h, --help          Show this help menu and exit\n"
        "  -O[LEVEL], --optimize[=LEVEL]\n"
        "                      Optimization level: 0, 1, 2 (default), 3, fast, s, z, g\n"
        "      --passes=LIST   Run selected comma-separated passes until nothing changes\n"
        "      --list-passes   List available passes and exit\n"
        "      --pass-info=ID  Describe a pass and its optimization levels, then exit\n"
        "      --emit-ir       Emit IR instead of assembly\n"
        "      --dump-ast      Dump the C AST instead of compiling\n"
        "      --dump-cir      Dump the C IR instead of compiling\n"
        "      --ssa           Convert to SSA form\n"
        "  -x, --input-language=LANG\n"
        "                      Input language for all files: c, ir, or auto (default)\n"
        "      --              Treat remaining arguments as file names\n\n"
        "Available passes (execution order):\n",
        program
    );
    print_passes();
    printf(
        "\nRepeated --passes options add to the selection.\n"
        "--optimize and --passes cannot be combined.\n"
        "Without either option, no optimization passes are run.\n"
        "Auto detects .ir and .lily_ir as IR; other files are treated as C.\n"
    );
}

static bool select_passes(char const *list) {
    char *ids   = strdup(list);
    char *id    = ids;
    bool  valid = true;
    do {
        char *next = strchr(id, ',');
        if (next) {
            *next++ = '\0';
        }
        opt_pass_t const *pass = opt_pass_get(id);
        if (!pass) {
            fprintf(stderr, "Unknown optimization pass: '%s'\n", id);
            valid = false;
            break;
        }
        // Keep the registry's execution order and ignore repeated selections.
        size_t i = 0;
        while (i < selected_passes.len && strcmp(selected_passes.arr[i]->id, id) < 0) {
            i++;
        }
        if (i == selected_passes.len || selected_passes.arr[i] != pass) {
            vec_insert(&selected_passes, i, pass);
        }
        id = next;
    } while (id);
    free(ids);
    return valid;
}

static void compile_func(ir_func_t *ir, backend_profile_t *profile) {
    if (ssa || selected || (optimize && opt_level != OPT_LEVEL_0)) {
        ir_func_to_ssa(ir);
    }
    if (optimize) {
        opt_run_level(opt_level, ir);
    } else if (selected) {
        opt_run_passes(selected_passes.arr, selected_passes.len, ir);
    }
    printf("\n");
    if (emit_ir) {
        ir_func_serialize(ir, profile, stdout);
    } else {
        codegen(profile, ir);
        asm_print_func(ir, profile, stdout);
    }
    ir_func_delete(ir);
}

static void compile_c(cctx_t *cctx, srcfile_t *src, backend_profile_t *profile) {
    c_compiler_t *cc = c_compiler_create(
        cctx,
        (c_options_t){
            .c_std           = C_STD_def,
            .gnu_ext_enable  = true,
            .lily_ext_enable = true,
            .char_is_signed  = false,
            .short16         = true,
            .int32           = true,
            .long64          = true,
            .size_type       = C_PRIM_ULONG,
        }
    );
    tokenizer_t      *tctx = c_tokenizer_create(cc, src, true);
    c_parser_t       *pctx = c_parser_create(cc, tctx);
    // While not EOF, keep parsing and compiling stuff.
    c_ast_def_list_t *ast  = c_parse(pctx);
    if (dump_ast) {
        c_ast_def_list_dbg(ast, 0, stdout);
    }
    cir_trans_unit_t *tu = c_compile(cc, ast);
    if (dump_cir) {
        cir_trans_unit_dbg(cc, tu, 0, stdout);
    }

    if (cctx->n_err == 0 && !dump_ast && !dump_cir) {
        for (size_t i = 0; i < tu->units.len; i++) {
            if (tu->units.arr[i]->tag != CIR_UNIT_FUNC) {
                continue;
            }
            compile_func(c_lower_func(cc, tu->units.arr[i]->func), profile);
        }
    }

    c_ast_def_list_delete(ast);
    cir_trans_unit_delete(tu);
    c_parser_delete(pctx);
    c_compiler_delete(cc);
}

static void compile_ir(cctx_t *cctx, srcfile_t *src, backend_profile_t *profile) {
    tokenizer_t *tctx = ir_tkn_create(src);
    while (cctx->n_err == 0) {
        // Skip blank lines, including those left after trailing comments.
        while (tkn_peek(tctx).type == TOKENTYPE_EOL) {
            tkn_delete(tkn_next(tctx));
        }
        if (tkn_peek(tctx).type == TOKENTYPE_EOF || cctx->n_err) {
            break;
        }
        ir_func_t *ir = ir_func_deserialize(tctx, profile);
        if (!ir) {
            break;
        }
        if (cctx->n_err == 0) {
            compile_func(ir, profile);
        } else {
            ir_func_delete(ir);
        }
    }
    tkn_ctx_delete(tctx);
}

static bool compile_file(char const *path) {
    cctx_t    *cctx = cctx_create();
    srcfile_t *src  = srcfile_open(cctx, path);
    if (!src) {
        perror(path);
        cctx_delete(cctx);
        return false;
    }
    backend_t const   *backend = backend_default();
    backend_profile_t *profile = backend->create_profile();
    backend->init_codegen(profile);

    input_language_t language = input_language;
    if (language == INPUT_AUTO) {
        char const *ext = strrchr(path, '.');
        language        = ext && (!strcmp(ext, ".ir") || !strcmp(ext, ".lily_ir")) ? INPUT_IR : INPUT_C;
    }
    printf("// Compiling %s\n", path);
    if (language == INPUT_IR) {
        compile_ir(cctx, src, profile);
    } else {
        compile_c(cctx, src, profile);
    }

    // Print diagnostics.
    if (cctx->diagnostics.len) {
        diagnostic_t const *diag = (diagnostic_t const *)cctx->diagnostics.head;
        printf("\n");
        fflush(stdout);
        while (diag) {
            print_diagnostic(diag, stderr);
            diag = (diagnostic_t const *)diag->node.next;
        }
        fflush(stderr);
    }

    // Clean up.
    bool success = cctx->n_err == 0;
    backend->delete_profile(profile);
    cctx_delete(cctx);
    return success;
}

int main(int argc, char **argv) {
    static struct option const options[] = {
        {"help", no_argument, NULL, 'h'},
        {"optimize", optional_argument, NULL, 'O'},
        {"list-passes", no_argument, NULL, 'l'},
        {"pass-info", required_argument, NULL, 'P'},
        {"passes", required_argument, NULL, 'p'},
        {"emit-ir", no_argument, NULL, 'i'},
        {"dump-ast", no_argument, NULL, 'a'},
        {"dump-cir", no_argument, NULL, 'R'},
        {"ssa", no_argument, NULL, 's'},
        {"input-language", required_argument, NULL, 'x'},
        {NULL, 0, NULL, 0},
    };
    bool query = false;
    int  option;
    while ((option = getopt_long(argc, argv, "hO::p:isx:", options, NULL)) != -1) {
        switch (option) {
            case 'h':
                print_help(argv[0]);
                vec_clear(&selected_passes);
                return EXIT_SUCCESS;
            case 'l':
                print_passes();
                query = true;
                break;
            case 'P':
                if (!print_pass_info(optarg)) {
                    vec_clear(&selected_passes);
                    return EXIT_FAILURE;
                }
                query = true;
                break;
            case 'O':
                optimize  = true;
                opt_level = OPT_LEVEL_2;
                if (optarg) {
                    bool found = false;
                    for (size_t i = 0; i < sizeof(opt_levels) / sizeof(*opt_levels); i++) {
                        if (!strcmp(optarg, opt_levels[i].name)) {
                            opt_level = opt_levels[i].level;
                            found     = true;
                            break;
                        }
                    }
                    if (!found) {
                        fprintf(stderr, "Unknown optimization level: '%s'\n", optarg);
                        vec_clear(&selected_passes);
                        return EXIT_FAILURE;
                    }
                }
                break;
            case 'i': emit_ir = true; break;
            case 'a': dump_ast = true; break;
            case 'R': dump_cir = true; break;
            case 'p':
                if (!select_passes(optarg)) {
                    vec_clear(&selected_passes);
                    return EXIT_FAILURE;
                }
                selected = true;
                break;
            case 's': ssa = true; break;
            case 'x':
                if (!strcmp(optarg, "c")) {
                    input_language = INPUT_C;
                } else if (!strcmp(optarg, "ir")) {
                    input_language = INPUT_IR;
                } else if (!strcmp(optarg, "auto")) {
                    input_language = INPUT_AUTO;
                } else {
                    fprintf(stderr, "Unknown input language: '%s' (expected c, ir, or auto)\n", optarg);
                    vec_clear(&selected_passes);
                    return EXIT_FAILURE;
                }
                break;
            default: vec_clear(&selected_passes); return EXIT_FAILURE;
        }
    }
    if (query) {
        vec_clear(&selected_passes);
        return EXIT_SUCCESS;
    }
    if (optimize && selected) {
        fprintf(stderr, "--optimize and --passes cannot be combined\n");
        vec_clear(&selected_passes);
        return EXIT_FAILURE;
    }
    if (optind == argc) {
        fprintf(stderr, "No input files; use --help for usage\n");
        vec_clear(&selected_passes);
        return EXIT_FAILURE;
    }
    bool success = true;
    for (int i = optind; i < argc; i++) {
        success &= compile_file(argv[i]);
    }
    vec_clear(&selected_passes);
    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}

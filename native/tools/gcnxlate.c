// SPDX-License-Identifier: GPL-2.0-or-later
// gcnxlate: translate every shader in a d1native frame capture to SPIR-V and validate it.
//   gcnxlate <capture dir> [-o outdir] [-v] [-s shader.bin]
// Writes <outdir>/<name>.spv (default <capture>/spirv) and runs spirv-val on each.
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../src/gcn_translate.h"

static int g_flat, g_unflat, g_fdw, g_vsh;
static uint32_t* load(const char* path, size_t* nd) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint32_t* b = calloc(1, (size_t)n + 8);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    fclose(f);
    *nd = (size_t)n / 4;
    return b;
}

// VS address -> fetch shader address, from draws.txt
static struct { unsigned long long vs, fs; } fmap[512];
static int nfmap;
static void read_draws(const char* dir) {
    char p[4096], line[1024];
    snprintf(p, sizeof p, "%s/draws.txt", dir);
    FILE* f = fopen(p, "r");
    if (!f) return;
    unsigned long long vs = 0;
    while (fgets(line, sizeof line, f)) {
        char* v = strstr(line, " VS 0x");
        if (v && strstr(line, "PS ")) vs = strtoull(v + 6, NULL, 16);
        char* q = strstr(line, "VS fetch shader 0x");
        if (q && vs) {
            unsigned long long fs = strtoull(q + 18, NULL, 16);
            int dup = 0;
            for (int i = 0; i < nfmap; i++) if (fmap[i].vs == vs) dup = 1;
            if (!dup && nfmap < 512) { fmap[nfmap].vs = vs; fmap[nfmap].fs = fs; nfmap++; }
        }
    }
    fclose(f);
}

static int cmp(const void* a, const void* b) { return strcmp(*(char* const*)a, *(char* const*)b); }

int main(int argc, char** argv) {
    const char* dir = NULL;
    const char* outdir = NULL;
    const char* single = NULL;
    int verbose = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-o") && i + 1 < argc) outdir = argv[++i];
        else if (!strcmp(argv[i], "-s") && i + 1 < argc) single = argv[++i];
        else if (!strcmp(argv[i], "-v")) verbose = 1;
        else dir = argv[i];
    }
    if (!dir) {
        fprintf(stderr, "usage: gcnxlate <capture dir> [-o outdir] [-s shader name] [-v]\n");
        return 2;
    }
    read_draws(dir);
    char sdir[4096], odir[4096];
    snprintf(sdir, sizeof sdir, "%s/shaders", dir);
    snprintf(odir, sizeof odir, "%s", outdir ? outdir : "");
    if (!outdir) snprintf(odir, sizeof odir, "%s/spirv", dir);
    mkdir(odir, 0755);
    DIR* d = opendir(sdir);
    if (!d) { fprintf(stderr, "gcnxlate: %s: %s\n", sdir, strerror(errno)); return 1; }
    char* names[1024];
    int n = 0;
    struct dirent* e;
    while ((e = readdir(d)) && n < 1024)
        if ((!strncmp(e->d_name, "PS_", 3) || !strncmp(e->d_name, "VS_", 3)) && strstr(e->d_name, ".bin"))
            names[n++] = strdup(e->d_name);
    closedir(d);
    qsort(names, n, sizeof *names, cmp);
    int ok = 0, valid = 0, clean = 0, total = 0;
    char agg[4096] = "";
    for (int i = 0; i < n; i++) {
        if (single && !strstr(names[i], single)) continue;
        total++;
        char p[8192];
        snprintf(p, sizeof p, "%s/%s", sdir, names[i]);
        size_t nd = 0, fnd = 0;
        uint32_t* code = load(p, &nd);
        uint32_t* fetch = NULL;
        GcnShaderIn in = {0};
        in.stage = names[i][0] == 'P' ? GCN_STAGE_PS : GCN_STAGE_VS;
        in.code = code;
        in.code_dwords = nd;
        in.ps_input_ena = 0x302;  // persp center, pos x/y
        if (in.stage == GCN_STAGE_PS && getenv("GCNX_COLF"))
            in.ps_col_format = (uint32_t)strtoul(getenv("GCNX_COLF"), NULL, 0);
        in.flatten = getenv("GCNX_FLAT") != NULL;
        if (in.stage == GCN_STAGE_VS) {
            unsigned long long a = strtoull(names[i] + 3, NULL, 16);
            for (int k = 0; k < nfmap; k++)
                if (fmap[k].vs == a) {
                    snprintf(p, sizeof p, "%s/FS_%010llx.bin", sdir, fmap[k].fs);
                    fetch = load(p, &fnd);
                }
            in.fetch = fetch;
            in.fetch_dwords = fnd;
        }
        GcnShaderOut out;
        int rc = gcn_translate(&in, &out);
        char base[256];
        snprintf(base, sizeof base, "%.*s", (int)(strlen(names[i]) - 4), names[i]);
        if (rc) {
            printf("%-20s FAIL  %s\n", base, out.error);
        } else {
            ok++;
            snprintf(p, sizeof p, "%s/%s.spv", odir, base);
            FILE* f = fopen(p, "wb");
            fwrite(out.spirv, 4, out.spirv_words, f);
            fclose(f);
            char cmd[8400];
            snprintf(cmd, sizeof cmd, "spirv-val --target-env vulkan1.2 '%s' %s", p, verbose ? "" : ">/dev/null 2>&1");
            int v = system(cmd) == 0;
            valid += v;
            if (!out.unsupported) clean += v;
            if (getenv("GCNX_FLATDUMP")) {
                for (int q = 0; q < out.nflat; q++) {
                    printf("  flat[%d] at %u x%u user s%d levels %d offs", q, out.flat[q].at, out.flat[q].dwords, out.flat[q].ref.user, out.flat[q].ref.nlevels);
                    for (int l = 0; l < out.flat[q].ref.nlevels; l++) printf(" 0x%x", out.flat[q].ref.offs[l]);
                    printf("\n");
                }
                for (int q = 0; q < out.nflat_vsharp; q++) printf("  vsharp at %u\n", out.flat_vsharp[q]);
            }
            g_flat += out.nflat; g_unflat += out.unflat_loads; g_fdw += out.flat_dwords; g_vsh += out.nflat_vsharp;
            printf("%-20s %-5s %5zu words  img %d smp %d  %s%s%s\n", base, v ? "ok" : "INVALID", out.spirv_words,
                   out.nimages, out.nsamplers, in.stage == GCN_STAGE_VS ? (fetch ? "fetch " : "") : "",
                   out.unsupported ? "unsupported: " : "", out.unsupported_list);
            if (out.unsupported) {
                char* tok = strtok(out.unsupported_list, " ");
                while (tok) {
                    if (!strstr(agg, tok) && strlen(agg) + strlen(tok) + 2 < sizeof agg) { strcat(agg, " "); strcat(agg, tok); }
                    tok = strtok(NULL, " ");
                }
            }
            gcn_translate_free(&out);
        }
        free(code);
        free(fetch);
    }
    printf("flat: %d entries, %d dwords, %d V#s, %d loads left in memory\n", g_flat, g_fdw, g_vsh, g_unflat);
    printf("\n%d shaders: %d translated, %d pass spirv-val, %d fully supported and valid\n", total, ok, valid, clean);
    if (agg[0]) printf("not yet translated:%s\n", agg);
    return valid == total ? 0 : 1;
}

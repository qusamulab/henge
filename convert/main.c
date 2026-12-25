/* henge-convert CLI. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "henge/henge.h"

static _Noreturn void usage(void) {
    fprintf(stderr,
            "usage: henge-convert [--platform ios|iossim|macos] [--install-name NAME] [--libsystem]\n"
            "                     [--sign | --sign-identity NAME | --p12 FILE] [-m manifest.json] -o out.dylib in.so\n"
            "       --sign           ad hoc signature\n"
            "       --sign-identity  sign with the macOS keychain identity whose name contains NAME\n"
            "       --p12            sign with a PKCS#12 identity (password in $HENGE_P12_PASSWORD)\n"
            "       henge-convert --check in.so...   (compatibility report; writes nothing)\n");
    exit(2);
}

static uint8_t *read_file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *buf = NULL;
    size_t cap = 0, len = 0;
    for (;;) {
        if (len == cap) {
            cap = cap ? cap * 2 : 1 << 16;
            uint8_t *nb = realloc(buf, cap);
            if (!nb) { free(buf); fclose(f); return NULL; }
            buf = nb;
        }
        size_t available = cap - len;
        size_t n = fread(buf + len, 1, available, f);
        len += n;
        if (n < available) break;
    }
    int bad = ferror(f);
    fclose(f);
    if (bad) { free(buf); return NULL; }
    *size = len;
    return buf;
}

static int write_file(const char *path, const void *data, size_t size) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t n = fwrite(data, 1, size, f);
    int rc = (n == size && fclose(f) == 0) ? 0 : -1;
    if (n != size) fclose(f);
    return rc;
}

static const char *base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static void print_warnings(const char *path, const struct henge_convert_result *r) {
    if (r->x18_count)
        fprintf(stderr, "henge-convert: %s: warning: %u instruction(s) use x18, which Darwin may clobber%s\n",
                path, r->x18_count, r->shadow_call_stack ? " (Shadow Call Stack; unsupported)" : "");
}

static int has_export(const struct henge_convert_result *r, int n, const char *name) {
    for (int i = 0; i < n; i++)
        for (size_t k = 0; k < r[i].nexports; k++)
            if (!strcmp(r[i].exports[k].name, name)) return 1;
    return 0;
}

/* Whether the shim or one of the n results provides the import. */
static int is_resolved(const struct henge_convert_result *r, int n, const struct henge_symbol *import) {
    return henge_shim_provides(import->name) || has_export(r, n, import->name);
}

static void print_report(const char *path, const struct henge_convert_result *r, const struct henge_convert_result *all, int n) {
    size_t missing = 0;
    for (size_t k = 0; k < r->nimports; k++) missing += !is_resolved(all, n, &r->imports[k]);
    printf("%s: convertible; svc %u, tpidr_el0 %u, x18 %u%s, TLS %s; imports %zu, unresolved %zu\n", path,
           r->svc_count, r->tpidr_count, r->x18_count, r->shadow_call_stack ? " (SCS)" : "",
           r->has_tls ? "yes" : "no", r->nimports, missing);
    for (size_t k = 0; k < r->nimports; k++)
        if (!is_resolved(all, n, &r->imports[k]))
            printf("  unresolved %s%s\n", r->imports[k].name, r->imports[k].weak ? " (weak)" : "");
    print_warnings(path, r);
}

/* --check: convert every input in memory and report what blocks or limits running it.
 * Imports count as satisfied if the shim or any other input exports them. */
static int check(int n, char **paths) {
    struct henge_convert_result *r = calloc((size_t)n, sizeof *r);
    char (*errs)[512] = calloc((size_t)n, sizeof *errs);
    int *ok = calloc((size_t)n, sizeof *ok), rc = 0;
    if (!r || !errs || !ok) {
        fprintf(stderr, "henge-convert: out of memory\n");
        free(r);
        free(errs);
        free(ok);
        return 1;
    }
    for (int i = 0; i < n; i++) {
        size_t size;
        uint8_t *elf = read_file(paths[i], &size);
        if (!elf) { snprintf(errs[i], sizeof errs[i], "%s", strerror(errno)); continue; }
        struct henge_convert_opts opts = {.platform = HENGE_PLATFORM_IOS, .install_name = base_name(paths[i])};
        ok[i] = henge_convert(elf, size, &opts, &r[i], errs[i], sizeof errs[i]) == 0;
        free(elf);
    }
    for (int i = 0; i < n; i++) {
        if (!ok[i]) {
            printf("%s: NOT CONVERTIBLE: %s\n", paths[i], errs[i]);
            rc = 1;
            continue;
        }
        print_report(paths[i], &r[i], r, n);
    }
    for (int i = 0; i < n; i++) henge_convert_result_free(&r[i]);
    free(r);
    free(errs);
    free(ok);
    return rc;
}

/* ---- converting one library ---- */

struct options {
    struct henge_convert_opts convert;
    const char *in_path, *out_path, *manifest_path;
    int sign;
    const char *identity_name, *p12_path; /* at most one is used; neither = ad hoc */
};

static enum henge_platform parse_platform(const char *name) {
    if (!strcmp(name, "ios")) return HENGE_PLATFORM_IOS;
    if (!strcmp(name, "macos")) return HENGE_PLATFORM_MACOS;
    if (!strcmp(name, "iossim")) return HENGE_PLATFORM_IOSSIM;
    fprintf(stderr, "henge-convert: unknown platform '%s'\n", name);
    usage();
}

/* Exits with the usage text if the command line is wrong. */
static void parse_options(int argc, char **argv, struct options *o) {
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        int more = i + 1 < argc;
        if (!strcmp(a, "--platform") && more) {
            o->convert.platform = parse_platform(argv[++i]);
        } else if (!strcmp(a, "--install-name") && more) {
            o->convert.install_name = argv[++i];
        } else if (!strcmp(a, "--libsystem")) {
            o->convert.link_libsystem = 1;
        } else if (!strcmp(a, "--sign")) {
            o->sign = 1;
        } else if (!strcmp(a, "--sign-identity") && more) {
            o->identity_name = argv[++i];
            o->sign = 1;
        } else if (!strcmp(a, "--p12") && more) {
            o->p12_path = argv[++i];
            o->sign = 1;
        } else if (!strcmp(a, "-m") && more) {
            o->manifest_path = argv[++i];
        } else if (!strcmp(a, "-o") && more) {
            o->out_path = argv[++i];
        } else if (a[0] != '-' && !o->in_path) {
            o->in_path = a;
        } else {
            usage();
        }
    }
    if (!o->in_path || !o->out_path) usage();
}

/* "@rpath/<input without .so>.dylib" */
static int default_install_name(const char *in_path, char *out, size_t cap) {
    const char *base = base_name(in_path);
    size_t n = strlen(base);
    if (n > 3 && !strcmp(base + n - 3, ".so")) n -= 3;
    if (n > 900) return -1;
    snprintf(out, cap, "@rpath/%.*s.dylib", (int)n, base);
    return 0;
}

/* The identity the options name, or NULL with the reason printed. */
static struct henge_signer *open_signer(const struct options *o) {
    char err[512];
    struct henge_signer *signer;
    if (o->identity_name) {
        signer = henge_signer_from_keychain(o->identity_name, err, sizeof err);
    } else {
        size_t size;
        uint8_t *p12 = read_file(o->p12_path, &size);
        if (!p12) { perror(o->p12_path); return NULL; }
        signer = henge_signer_from_pkcs12(p12, size, getenv("HENGE_P12_PASSWORD"), err, sizeof err);
        free(p12);
    }
    if (!signer) fprintf(stderr, "henge-convert: %s\n", err);
    return signer;
}

/* Replaces the converted image with a signed one. */
static int sign_result(const struct options *o, struct henge_convert_result *res) {
    /* Identifier: install name basename without extension (e.g. "libadd"). */
    const char *base = base_name(o->convert.install_name);
    char identifier[256], err[512];
    snprintf(identifier, sizeof identifier, "%.*s", (int)strcspn(base, "."), base);

    struct henge_signer *signer = NULL;
    if (o->identity_name || o->p12_path) {
        signer = open_signer(o);
        if (!signer) return -1;
    }
    uint8_t *image;
    size_t size;
    int rc = signer ? henge_sign_identity(res->macho, res->macho_size, identifier, signer, &image, &size, err, sizeof err)
                    : henge_sign_adhoc(res->macho, res->macho_size, identifier, &image, &size, err, sizeof err);
    henge_signer_free(signer);
    if (rc != 0) {
        fprintf(stderr, "henge-convert: %s: signing failed: %s\n", o->in_path, err);
        return -1;
    }
    free(res->macho);
    res->macho = image;
    res->macho_size = size;
    return 0;
}

/* henge_convert doesn't know the file name; splice "input" in after the opening brace. */
static int write_manifest(const char *path, const char *input, const char *json) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fputs("{\n  \"input\": \"", f);
    for (const char *p = input; *p; p++) {
        if (*p == '"' || *p == '\\') fputc('\\', f);
        if ((unsigned char)*p < 0x20) fprintf(f, "\\u%04x", (unsigned char)*p);
        else fputc(*p, f);
    }
    fputs("\",", f);
    fputs(json + 1, f); /* skip '{' */
    return fclose(f);
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "--check")) {
        if (argc < 3) usage();
        return check(argc - 2, argv + 2);
    }

    struct options o = {.convert.platform = HENGE_PLATFORM_IOS};
    parse_options(argc, argv, &o);
    char default_name[1024];
    if (!o.convert.install_name) {
        if (default_install_name(o.in_path, default_name, sizeof default_name) != 0) {
            fprintf(stderr, "henge-convert: input name too long\n");
            return 1;
        }
        o.convert.install_name = default_name;
    }

    size_t size;
    uint8_t *elf = read_file(o.in_path, &size);
    if (!elf) { perror(o.in_path); return 1; }
    struct henge_convert_result res;
    char err[512];
    int rc = henge_convert(elf, size, &o.convert, &res, err, sizeof err);
    free(elf);
    if (rc != 0) {
        fprintf(stderr, "henge-convert: %s: %s\n", o.in_path, err);
        return 1;
    }
    if (o.sign && sign_result(&o, &res) != 0) {
        henge_convert_result_free(&res);
        return 1;
    }

    if (write_file(o.out_path, res.macho, res.macho_size) != 0) {
        perror(o.out_path);
        rc = 1;
    } else if (o.manifest_path && write_manifest(o.manifest_path, base_name(o.in_path), res.manifest_json) != 0) {
        perror(o.manifest_path);
        rc = 1;
    } else {
        printf("%s -> %s (%zu bytes): svc %u, tpidr_el0 %u patched\n", o.in_path, o.out_path, res.macho_size,
               res.svc_count, res.tpidr_count);
    }
    print_warnings(o.in_path, &res);
    henge_convert_result_free(&res);
    return rc;
}

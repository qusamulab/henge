/* The patch island (docs/m2-patching.md §3), in the header area before the ELF image:
 *
 *   henge_island_hdr
 *   svc thunk            calls *slot[SVC] (preserves everything but x0)
 *   tpidr thunk per Xn   xN = Darwin TSD[slot[TP_KEY]], allocating via *slot[TP_SLOW] if NULL
 *   trampoline per site  str x30, [sp,#-16]! ; bl thunk ; ldr x30, [sp],#16 ; b site+4
 *   stub table           {name, entry} per function import that may turn out to be missing
 *   stub code            passes the name to *slot[MISSING], which does not return
 *   stub names
 */
#include <string.h>

#include "a64.h"
#include "internal.h"

#define SVC_THUNK_INSNS 6
#define TP_THUNK_INSNS 13
#define TRAMP_INSNS 4
#define STUB_INSNS 5
#define REG_XZR 31

/* Only strong function imports can be left to a stub that aborts when called. */
static int needs_stub(const struct henge_symbol *import) { return !import->weak && import->type == STT_FUNC; }

int hc_island_needed(const struct scan_result *scan, const struct henge_symbol *imports, size_t nimports) {
    if (scan->npatches > 0) return 1;
    for (size_t i = 0; i < nimports; i++)
        if (needs_stub(&imports[i])) return 1;
    return 0;
}

uint64_t hc_island_plan(const struct scan_result *scan, const struct henge_symbol *imports, size_t nimports,
                        uint64_t start, struct hc_island *is) {
    memset(is, 0, sizeof *is);
    is->addr = start;
    uint64_t o = start + sizeof(struct henge_island_hdr);
    int have_svc = 0, regs[HC_TP_REGS] = {0};
    for (size_t i = 0; i < scan->npatches; i++) {
        if (scan->patches[i].kind == HC_PATCH_SVC) have_svc = 1;
        else if (scan->patches[i].reg != REG_XZR) regs[scan->patches[i].reg] = 1;
    }
    if (have_svc) { is->svc_thunk = o; o += 4 * SVC_THUNK_INSNS; }
    for (int r = 0; r < HC_TP_REGS; r++)
        if (regs[r]) { is->tp_thunk[r] = o; o += 4 * TP_THUNK_INSNS; }
    is->tramps = o;
    o += 4ull * TRAMP_INSNS * scan->npatches;

    size_t names_size = 0;
    for (size_t i = 0; i < nimports; i++) {
        if (!needs_stub(&imports[i])) continue;
        is->nstubs++;
        names_size += strlen(imports[i].name) + 1;
    }
    is->stub_table = hc_align_up(o, 8);
    is->stub_code = is->stub_table + sizeof(struct henge_function_stub) * is->nstubs;
    is->stub_names = is->stub_code + 4ull * STUB_INSNS * is->nstubs;
    o = is->stub_names + names_size;
    is->size = o - start;
    return o;
}

static void emit(uint8_t *mo, uint64_t *pc, uint32_t w) {
    memcpy(mo + *pc, &w, 4);
    *pc += 4;
}

/* ldr xD, <slot> */
static void emit_load_slot(uint8_t *mo, uint64_t *pc, unsigned d, uint64_t slot) {
    emit(mo, pc, a64_adrp(d, *pc, slot));
    emit(mo, pc, a64_ldr_lo12(d, d, slot));
}

static uint64_t slot_addr(const struct hc_island *is, enum henge_slot slot) { return is->slots + 8 * (uint64_t)slot; }

static void emit_svc_thunk(uint8_t *mo, const struct hc_island *is) {
    uint64_t pc = is->svc_thunk;
    emit(mo, &pc, a64_stp_pre16(16, 30));
    emit_load_slot(mo, &pc, 16, slot_addr(is, HENGE_SLOT_SVC));
    emit(mo, &pc, a64_blr(16));
    emit(mo, &pc, a64_ldp_post16(16, 30));
    emit(mo, &pc, A64_RET);
}

static void emit_tp_thunk(uint8_t *mo, const struct hc_island *is, unsigned n) {
    unsigned s = n == 16 ? 17 : 16; /* scratch */
    uint64_t pc = is->tp_thunk[n];
    emit(mo, &pc, a64_stp_pre16(s, 30));
    emit_load_slot(mo, &pc, s, slot_addr(is, HENGE_SLOT_TP_KEY));
    emit(mo, &pc, a64_mrs_tpidrro(n));
    emit(mo, &pc, a64_and_not7(n, n));
    emit(mo, &pc, a64_ldr_reg(n, n, s));
    emit(mo, &pc, a64_cbnz(n, 5));
    emit_load_slot(mo, &pc, s, slot_addr(is, HENGE_SLOT_TP_SLOW));
    emit(mo, &pc, a64_blr(s)); /* returns the thread pointer in x16 */
    emit(mo, &pc, n == 16 ? A64_NOP : a64_mov(n, 16));
    emit(mo, &pc, a64_ldp_post16(s, 30));
    emit(mo, &pc, A64_RET);
}

/* The trampoline at `tramp` calls the thunk in place of the instruction at `site`, which becomes a
 * branch to it. Returns -1 if a branch does not reach. */
static int emit_trampoline(uint8_t *mo, uint64_t tramp, uint64_t site, uint64_t thunk) {
    uint64_t pc = tramp;
    uint32_t w;
    emit(mo, &pc, A64_STR_LR_PRE);
    if (a64_branch(A64_BL, pc, thunk, &w)) return -1;
    emit(mo, &pc, w);
    emit(mo, &pc, A64_LDR_LR_POST);
    if (a64_branch(A64_B, pc, site + 4, &w)) return -1;
    emit(mo, &pc, w);
    if (a64_branch(A64_B, site, tramp, &w)) return -1;
    memcpy(mo + site, &w, 4);
    return 0;
}

static void emit_stubs(uint8_t *mo, const struct hc_island *is, const struct henge_symbol *imports, size_t nimports) {
    uint64_t code = is->stub_code, name = is->stub_names, table = is->stub_table;
    for (size_t i = 0; i < nimports; i++) {
        if (!needs_stub(&imports[i])) continue;
        struct henge_function_stub stub = {name, code};
        memcpy(mo + table, &stub, sizeof stub);
        table += sizeof stub;
        size_t name_size = strlen(imports[i].name) + 1;
        memcpy(mo + name, imports[i].name, name_size);
        emit(mo, &code, a64_adrp(0, code, name));
        emit(mo, &code, a64_add_lo12(0, 0, name));
        emit_load_slot(mo, &code, 16, slot_addr(is, HENGE_SLOT_MISSING));
        emit(mo, &code, a64_br(16)); /* never returns */
        name += name_size;
    }
}

int hc_island_emit(uint8_t *mo, uint64_t shift, const struct scan_result *scan, const struct hc_island *is,
                   const struct henge_symbol *imports, size_t nimports, char *err, size_t errlen) {
    struct henge_island_hdr hdr = {
        .magic = HENGE_ISLAND_MAGIC,
        .version = HENGE_ISLAND_VERSION,
        .slots_vmaddr = is->slots,
        .nstubs = is->nstubs,
        .stubs_offset = (uint32_t)(is->stub_table - is->addr),
    };
    if (is->svc_thunk) emit_svc_thunk(mo, is);
    for (unsigned r = 0; r < HC_TP_REGS; r++)
        if (is->tp_thunk[r]) emit_tp_thunk(mo, is, r);

    uint64_t tramp = is->tramps;
    for (size_t i = 0; i < scan->npatches; i++, tramp += 4 * TRAMP_INSNS) {
        const struct hc_patch *p = &scan->patches[i];
        uint64_t site = shift + p->vaddr, thunk;
        if (p->kind == HC_PATCH_SVC) {
            thunk = is->svc_thunk;
            hdr.svc_sites++;
        } else if (p->reg == REG_XZR) { /* mrs xzr: no effect */
            memcpy(mo + site, &(uint32_t){A64_NOP}, 4);
            continue;
        } else {
            thunk = is->tp_thunk[p->reg];
            hdr.tpidr_sites++;
        }
        if (emit_trampoline(mo, tramp, site, thunk) != 0)
            return hc_fail(err, errlen, "patch site 0x%llx is out of branch range of the island (code > 128 MiB?)",
                           (unsigned long long)p->vaddr);
    }
    emit_stubs(mo, is, imports, nimports);
    memcpy(mo + is->addr, &hdr, sizeof hdr);
    return 0;
}

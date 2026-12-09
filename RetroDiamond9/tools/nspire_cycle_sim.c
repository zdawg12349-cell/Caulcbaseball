/* RETRO DIAMOND 9 - cycle-approximate TI-Nspire CX II timing model
 *
 * Runs a bare-metal ARM926EJ-S program (tests/arm/device_frame.cpp, built with
 * the calculator's compiler settings) on the Unicorn CPU emulator and charges
 * cycles the way the CX II's CPU and memory would:
 *
 *  - ARM926EJ-S core at 396 MHz (TI's specification). Per-instruction issue
 *    cycles and result latencies from the ARM926EJ-S Technical Reference Manual
 *    (cycle timings chapter): 1-cycle ALU ops, +1 for register-specified
 *    shifts, 3 cycles for a taken branch or any write to the PC, loads with a
 *    1-cycle (word) or 2-cycle (byte/halfword) load-use interlock, 5 cycles for
 *    a load into the PC, LDM/STM at one cycle per register, MUL/MLA 2 cycles,
 *    long multiplies 3, the ARMv5TE 16-bit multiplies 1. Register dependencies
 *    are tracked with a scoreboard so interlocks cost what they cost.
 *  - 16 KB instruction cache and 8 KB data cache, 4-way set associative,
 *    32-byte lines, pseudo-random replacement (ARM926 default). The data cache
 *    is write-back and allocates on read misses only, as on the ARM926.
 *  - A 16-entry write buffer that drains to SDRAM at a set rate per word
 *    (faster for consecutive words of a burst), plus 8-word castouts of dirty
 *    lines. The CPU stalls when it is full, and a line fill waits for it to
 *    drain (no read may overtake a buffered write).
 *  - SDRAM read latency charged on every cache line fill.
 *
 * The memory numbers (line-fill stall, write cost) depend on the CX II's bus
 * clock and SDRAM timings, which are not documented; they are command-line
 * parameters and the report is produced for a range of them.
 *
 * Not modelled: TLB misses (the OS maps SDRAM with 1 MB sections; 64-entry
 * TLB), interrupts, the LCD controller's own DMA reads competing for SDRAM
 * (about 9 MB/s at 60 Hz, a few percent of the bus), MMIO wait states.
 *
 * Semihosting (newlib rdimon: SVC 0x123456) is handled for console output,
 * heap info, the command line and exit.
 *
 * build: cc -O2 nspire_cycle_sim.c -I<unicorn>/include -L<unicorn>/lib -lunicorn
 * usage: nspire_cycle_sim <elf> <line-fill stall> <write cycles> <burst write cycles> [write-through 0/1]
 */
#include <elf.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unicorn/unicorn.h>

#define MEM_SIZE (256u << 20)
static uint8_t *s_mem;
static uc_engine *s_uc;

/* ------------------------------------------------------------ parameters */
static int P_FILL = 36;    /* CPU stall cycles for a cache line fill (critical word + streaming) */
static int P_WRITE = 12;   /* cycles for the write buffer to retire a lone word */
static int P_BURST = 4;    /* cycles per word for consecutive words / castouts */
static int P_WT = 0;       /* 1: data cache write-through (every store goes to the write buffer) */

/* ------------------------------------------------------------ caches */
typedef struct {
    int sets, ways;
    uint32_t *tag;   /* sets*ways, line address (addr >> 5), 0xFFFFFFFF = invalid */
    uint8_t *dirty;
    uint32_t lfsr;
    uint64_t hits, misses;
} Cache;

static void cache_init(Cache *c, int bytes) {
    c->ways = 4;
    c->sets = bytes / 32 / 4;
    c->tag = malloc(sizeof(uint32_t) * c->sets * c->ways);
    c->dirty = calloc(c->sets * c->ways, 1);
    memset(c->tag, 0xFF, sizeof(uint32_t) * c->sets * c->ways);
    c->lfsr = 0xACE1u;
    c->hits = c->misses = 0;
}

/* returns way index or -1 */
static inline int cache_find(Cache *c, uint32_t line) {
    uint32_t *t = c->tag + (line % c->sets) * c->ways;
    for (int w = 0; w < c->ways; w++)
        if (t[w] == line) return w;
    return -1;
}

static inline int cache_victim(Cache *c) {
    c->lfsr = (c->lfsr >> 1) ^ (-(c->lfsr & 1u) & 0xB400u);
    return c->lfsr & 3;
}

static Cache s_ic, s_dc;

/* ------------------------------------------------------------ timing state */
static uint64_t s_cycle;          /* current cycle */
static uint64_t s_ready[16];      /* cycle at which each register can be read */
static uint64_t s_wbEmpty;        /* cycle at which the write buffer will be empty */
static uint32_t s_wbLastAddr = 0xFFFFFFFF;
static uint64_t s_stallMem, s_stallIlock, s_stallFetch, s_stallWb;
static uint64_t s_instr;

static inline void wb_push(int words, int cost) {
    /* entries in the buffer ~ (time left to drain) / burst cost */
    if (s_wbEmpty < s_cycle) s_wbEmpty = s_cycle;
    uint64_t depth = (s_wbEmpty - s_cycle) / (uint64_t)P_BURST;
    if (depth + words > 16) {
        uint64_t need = (depth + words - 16) * (uint64_t)P_BURST;
        s_cycle += need;
        s_stallWb += need;
    }
    s_wbEmpty += (uint64_t)cost;
}

static inline void dc_fill_wait(void) {
    if (s_wbEmpty > s_cycle) {
        s_stallWb += s_wbEmpty - s_cycle;
        s_cycle = s_wbEmpty;
    }
    s_cycle += P_FILL;
    s_stallMem += P_FILL;
}

static void data_access(uint32_t addr, int write) {
    uint32_t line = addr >> 5;
    int w = cache_find(&s_dc, line);
    if (w >= 0) {
        s_dc.hits++;
        if (!write) return;
        if (!P_WT) {
            s_dc.dirty[(line % s_dc.sets) * s_dc.ways + w] = 1;
            return;
        }
        int cost = ((addr & ~3u) == s_wbLastAddr + 4 || (addr & ~3u) == s_wbLastAddr) ? P_BURST : P_WRITE;
        s_wbLastAddr = addr & ~3u;
        wb_push(1, cost);
        return;
    }
    s_dc.misses++;
    if (write) {
        /* no write-allocate: the store goes to the write buffer */
        int cost = ((addr & ~3u) == s_wbLastAddr + 4 || (addr & ~3u) == s_wbLastAddr) ? P_BURST : P_WRITE;
        s_wbLastAddr = addr & ~3u;
        wb_push(1, cost);
        return;
    }
    /* read miss: line fill, possibly evicting a dirty line */
    int set = line % s_dc.sets;
    int v = cache_victim(&s_dc);
    int idx = set * s_dc.ways + v;
    dc_fill_wait();
    if (s_dc.tag[idx] != 0xFFFFFFFF && s_dc.dirty[idx]) wb_push(8, 8 * P_BURST);
    s_dc.tag[idx] = line;
    s_dc.dirty[idx] = 0;
}

static uint32_t s_lastILine = 0xFFFFFFFF;
static void fetch(uint32_t addr) {
    uint32_t line = addr >> 5;
    if (line == s_lastILine) return;
    s_lastILine = line;
    if (cache_find(&s_ic, line) >= 0) {
        s_ic.hits++;
        return;
    }
    s_ic.misses++;
    int idx = (line % s_ic.sets) * s_ic.ways + cache_victim(&s_ic);
    s_ic.tag[idx] = line;
    if (s_wbEmpty > s_cycle) {   /* the bus is busy with buffered writes */
        s_stallWb += s_wbEmpty - s_cycle;
        s_cycle = s_wbEmpty;
    }
    s_cycle += P_FILL;
    s_stallFetch += P_FILL;
}

/* ------------------------------------------------------------ decode */
enum { K_ALU, K_MUL, K_LOAD, K_STORE, K_LDM, K_STM, K_BRANCH, K_OTHER };
typedef struct {
    uint8_t kind;
    uint8_t cycles;     /* issue cycles when executed */
    uint8_t lat;        /* extra cycles before the result can be used */
    uint8_t loadByte;   /* byte/halfword load: longer latency */
    uint16_t src, dst;  /* register masks */
    uint8_t writesPc;
    uint8_t cond;       /* conditional (cond != AL) */
} Dec;

static Dec decode(uint32_t i) {
    Dec d;
    memset(&d, 0, sizeof d);
    uint32_t cond = i >> 28;
    d.cond = cond != 0xE;
    int rn = (i >> 16) & 15, rd = (i >> 12) & 15, rs = (i >> 8) & 15, rm = i & 15;
    d.cycles = 1;
    if (cond == 0xF) {   /* BLX imm, PLD */
        if (((i >> 25) & 7) == 5) {
            d.kind = K_BRANCH;
            d.cycles = 3;
            d.dst = 1 << 14;
            d.writesPc = 1;
        } else d.kind = K_OTHER;
        return d;
    }
    switch ((i >> 25) & 7) {
    case 0:
        if ((i & 0x0FC000F0) == 0x00000090) {   /* MUL / MLA */
            d.kind = K_MUL;
            d.src = (1 << rm) | (1 << rs) | ((i & (1 << 21)) ? (1 << rd) : 0);
            d.dst = 1 << rn;
            d.cycles = (i & (1 << 20)) ? 4 : 2;
            d.lat = 1;
        } else if ((i & 0x0F8000F0) == 0x00800090) {   /* long multiply */
            d.kind = K_MUL;
            d.src = (1 << rm) | (1 << rs) | ((i & (1 << 21)) ? ((1 << rd) | (1 << rn)) : 0);
            d.dst = (1 << rd) | (1 << rn);
            d.cycles = (i & (1 << 20)) ? 5 : 3;
            d.lat = 1;
        } else if ((i & 0x0FB00FF0) == 0x01000090) {   /* SWP */
            d.kind = K_LOAD;
            d.src = (1 << rn) | (1 << rm);
            d.dst = 1 << rd;
            d.cycles = 2;
            d.lat = 1;
        } else if ((i & 0x0FFFFFD0) == 0x012FFF10) {   /* BX / BLX reg */
            d.kind = K_BRANCH;
            d.src = 1 << rm;
            d.cycles = 3;
            d.writesPc = 1;
            if (i & 0x20) d.dst = 1 << 14;
        } else if ((i & 0x0FFF0FF0) == 0x016F0F10) {   /* CLZ */
            d.kind = K_ALU;
            d.src = 1 << rm;
            d.dst = 1 << rd;
        } else if ((i & 0x0F900090) == 0x01000080) {   /* SMLAxy, SMULWy, SMLALxy, SMULxy */
            d.kind = K_MUL;
            int op = (i >> 21) & 3;
            d.src = (1 << rm) | (1 << rs);
            if (op == 2) {
                d.src |= (1 << rd) | (1 << rn);
                d.dst = (1 << rd) | (1 << rn);
                d.cycles = 2;
            } else {
                if (op == 0 || (op == 1 && !(i & 0x20))) d.src |= 1 << rd;
                d.dst = 1 << rn;
            }
            d.lat = 1;
        } else if ((i & 0x0F9000F0) == 0x01000050) {   /* QADD etc */
            d.kind = K_ALU;
            d.src = (1 << rm) | (1 << rn);
            d.dst = 1 << rd;
            d.lat = 1;
        } else if ((i & 0x0FB000F0) == 0x01000000 || (i & 0x0FB000F0) == 0x01200000) {   /* MRS / MSR */
            d.kind = K_OTHER;
            d.src = 1 << rm;
            d.dst = (i & (1 << 21)) ? 0 : (1 << rd);
            d.cycles = (i & (1 << 21)) ? 3 : 2;
        } else if ((i & 0x90) == 0x90 && (i & 0x60)) {   /* halfword / doubleword transfers */
            int L = (i >> 20) & 1, sh = (i >> 5) & 3;
            d.src = 1 << rn;
            if (!(i & (1 << 22))) d.src |= 1 << rm;
            if (!(i & (1 << 24)) || (i & (1 << 21))) d.dst |= 1 << rn;   /* base writeback */
            if (!L && sh >= 2) {   /* LDRD (sh 2) / STRD (sh 3) */
                d.cycles = 2;
                if (sh == 2) {
                    d.kind = K_LOAD;
                    d.dst |= (1 << rd) | (1 << ((rd + 1) & 15));
                    d.lat = 1;
                } else {
                    d.kind = K_STORE;
                    d.src |= (1 << rd) | (1 << ((rd + 1) & 15));
                }
            } else if (L) {
                d.kind = K_LOAD;
                d.dst |= 1 << rd;
                d.loadByte = 1;
                d.lat = 2;
            } else {
                d.kind = K_STORE;
                d.src |= 1 << rd;
            }
        } else {   /* data processing, register operand */
            int op = (i >> 21) & 15;
            d.kind = K_ALU;
            d.src = 1 << rm;
            if (op != 13 && op != 15) d.src |= 1 << rn;
            if (op < 8 || op > 11) d.dst = 1 << rd;
            if (i & 0x10) {
                d.src |= 1 << rs;
                d.cycles = 2;
            }
            if ((d.dst >> 15) & 1) d.writesPc = 1;
        }
        break;
    case 1: {   /* data processing immediate / MSR imm */
        int op = (i >> 21) & 15;
        d.kind = K_ALU;
        if (op != 13 && op != 15) d.src |= 1 << rn;
        if (op < 8 || op > 11) d.dst = 1 << rd;
        if ((d.dst >> 15) & 1) d.writesPc = 1;
        break;
    }
    case 2:
    case 3: {   /* LDR / STR / LDRB / STRB */
        if (((i >> 25) & 7) == 3 && (i & 0x10)) {
            d.kind = K_OTHER;
            break;
        }
        int L = (i >> 20) & 1, B = (i >> 22) & 1;
        d.src = 1 << rn;
        if ((i >> 25) & 1) d.src |= 1 << rm;
        if (!(i & (1 << 24)) || (i & (1 << 21))) d.dst |= 1 << rn;
        if (L) {
            d.kind = K_LOAD;
            d.dst |= 1 << rd;
            d.loadByte = B;
            d.lat = B ? 2 : 1;
            if (rd == 15) {
                d.writesPc = 1;
                d.cycles = 5;
            }
        } else {
            d.kind = K_STORE;
            d.src |= 1 << rd;
        }
        break;
    }
    case 4: {   /* LDM / STM */
        int n = __builtin_popcount(i & 0xFFFF);
        int L = (i >> 20) & 1;
        d.src = 1 << rn;
        if (i & (1 << 21)) d.dst |= 1 << rn;
        if (L) {
            d.kind = K_LDM;
            d.dst |= i & 0xFFFF;
            d.cycles = n < 2 ? 2 : n;
            d.lat = 1;
            if (i & 0x8000) {
                d.writesPc = 1;
                d.cycles += 4;
            }
        } else {
            d.kind = K_STM;
            d.src |= i & 0xFFFF;
            d.cycles = n < 2 ? 2 : n;
        }
        break;
    }
    case 5:   /* B / BL */
        d.kind = K_BRANCH;
        d.cycles = 3;
        d.writesPc = 1;
        if (i & (1 << 24)) d.dst = 1 << 14;
        break;
    default:
        d.kind = K_OTHER;
        d.cycles = 3;
        break;
    }
    return d;
}

/* decoded instructions, cached by address (code does not change) */
#define DEC_BASE 0x8000u
#define DEC_WORDS (8u << 20) / 4u
static Dec *s_dec;
static uint8_t *s_decOk;

static inline const Dec *get_dec(uint32_t pc) {
    uint32_t k = (pc - DEC_BASE) >> 2;
    if (k >= DEC_WORDS) {
        static Dec tmp;
        uint32_t w;
        memcpy(&w, s_mem + pc, 4);
        tmp = decode(w);
        return &tmp;
    }
    if (!s_decOk[k]) {
        uint32_t w;
        memcpy(&w, s_mem + pc, 4);
        s_dec[k] = decode(w);
        s_decOk[k] = 1;
    }
    return &s_dec[k];
}

/* ------------------------------------------------------------ per-instruction accounting */
#define MAXACC 20
static uint32_t s_accAddr[MAXACC];
static uint8_t s_accWrite[MAXACC];
static int s_accN;
static uint32_t s_prevPc = 0xFFFFFFFF;
static int s_detail;

/* account for the previous instruction now that the next pc is known */
static void retire(uint32_t pc, uint32_t nextPc) {
    const Dec *d = get_dec(pc);
    s_instr++;
    fetch(pc);
    /* was it executed? branches: next pc; memory ops: any access; else assume yes */
    int executed = 1;
    int taken = nextPc != pc + 4;
    if (d->cond) {
        if (d->kind == K_BRANCH) executed = taken;
        else if (d->kind >= K_LOAD && d->kind <= K_STM) executed = s_accN > 0;
        else if (d->writesPc) executed = taken;
    }
    if (!executed) {
        s_cycle += 1;
        s_accN = 0;
        return;
    }
    /* interlock on source registers */
    uint64_t need = 0;
    for (uint16_t m = d->src & 0x7FFF; m; m &= m - 1) {
        int r = __builtin_ctz(m);
        if (s_ready[r] > need) need = s_ready[r];
    }
    if (need > s_cycle) {
        s_stallIlock += need - s_cycle;
        s_cycle = need;
    }
    uint64_t start = s_cycle;
    s_cycle += d->cycles;
    if (d->writesPc && d->kind != K_BRANCH && d->kind != K_LDM && !(d->kind == K_LOAD)) s_cycle += 2;
    for (int k = 0; k < s_accN; k++) data_access(s_accAddr[k], s_accWrite[k]);
    s_accN = 0;
    /* results */
    uint64_t done = s_cycle + d->lat;
    (void)start;
    for (uint16_t m = d->dst & 0x7FFF; m; m &= m - 1) s_ready[__builtin_ctz(m)] = done;
}

/* ------------------------------------------------------------ marks / regions */
#define MAX_SCENES 32
static uint32_t s_markAddr;
static int s_scene = -1;   /* scene being measured, -1 = warm-up / none */
static int s_region;
static uint64_t s_regionStart;
static uint64_t s_regCycles[MAX_SCENES][4], s_regInstr[MAX_SCENES][4];
static uint64_t s_regInstrStart;
static int s_frames[MAX_SCENES];
static uint64_t s_sceneStall[MAX_SCENES][4];   /* mem, fetch, wb, interlock */
static uint64_t s_sceneStallStart[4];
static int s_nScenes;

static void region_switch(int to) {
    if (s_scene >= 0) {
        s_regCycles[s_scene][s_region] += s_cycle - s_regionStart;
        s_regInstr[s_scene][s_region] += s_instr - s_regInstrStart;
    }
    s_region = to;
    s_regionStart = s_cycle;
    s_regInstrStart = s_instr;
}

static void on_mark(uint32_t kind, uint32_t arg) {
    switch (kind) {
    case 1: s_detail = arg; s_prevPc = 0xFFFFFFFF; s_accN = 0; break;
    case 2:
        region_switch(s_region);
        if (arg == 255) {
            if (s_scene >= 0) {
                s_sceneStall[s_scene][0] = s_stallMem - s_sceneStallStart[0];
                s_sceneStall[s_scene][1] = s_stallFetch - s_sceneStallStart[1];
                s_sceneStall[s_scene][2] = s_stallWb - s_sceneStallStart[2];
                s_sceneStall[s_scene][3] = s_stallIlock - s_sceneStallStart[3];
            }
            s_scene = -1;
        } else {
            s_scene = arg;
            if (arg + 1 > (uint32_t)s_nScenes) s_nScenes = arg + 1;
            s_sceneStallStart[0] = s_stallMem;
            s_sceneStallStart[1] = s_stallFetch;
            s_sceneStallStart[2] = s_stallWb;
            s_sceneStallStart[3] = s_stallIlock;
        }
        break;
    case 3: region_switch(arg); break;
    case 4: if (s_scene >= 0) s_frames[s_scene]++; break;
    default: break;
    }
}

/* ------------------------------------------------------------ hooks */
static void hook_code(uc_engine *uc, uint64_t addr, uint32_t size, void *ud) {
    (void)uc; (void)size; (void)ud;
    uint32_t pc = (uint32_t)addr;
    if (pc == s_markAddr) {
        uint32_t r0, r1;
        uc_reg_read(s_uc, UC_ARM_REG_R0, &r0);
        uc_reg_read(s_uc, UC_ARM_REG_R1, &r1);
        if (s_detail && s_prevPc != 0xFFFFFFFF) retire(s_prevPc, pc);
        on_mark(r0, r1);
        s_prevPc = s_detail ? pc : 0xFFFFFFFF;
        return;
    }
    if (!s_detail) return;
    if (s_prevPc != 0xFFFFFFFF) retire(s_prevPc, pc);
    s_prevPc = pc;
}

static void hook_mem(uc_engine *uc, uc_mem_type type, uint64_t addr, int size, int64_t value, void *ud) {
    (void)uc; (void)value; (void)ud;
    if (!s_detail) return;
    if (s_accN < MAXACC) {
        s_accAddr[s_accN] = (uint32_t)addr;
        s_accWrite[s_accN] = type == UC_MEM_WRITE;
        s_accN++;
    }
    (void)size;
}

/* ------------------------------------------------------------ semihosting */
static uint32_t s_heapBase;
static int s_exit = -1;

static uint32_t rd32(uint32_t a) { uint32_t v; memcpy(&v, s_mem + a, 4); return v; }
static void wr32(uint32_t a, uint32_t v) { memcpy(s_mem + a, &v, 4); }

static void hook_intr(uc_engine *uc, uint32_t intno, void *ud) {
    (void)ud;
    uint32_t pc, r0, r1, ret = 0;
    uc_reg_read(uc, UC_ARM_REG_PC, &pc);
    uc_reg_read(uc, UC_ARM_REG_R0, &r0);
    uc_reg_read(uc, UC_ARM_REG_R1, &r1);
    if (intno != 2) {
        fprintf(stderr, "unexpected exception %u at %08x\n", intno, pc);
        s_exit = 3;
        uc_emu_stop(uc);
        return;
    }
    switch (r0) {
    case 0x01: ret = (rd32(r1 + 8) >= 8) ? 2 : 1; break;   /* OPEN: :tt for stdout/stdin */
    case 0x02: ret = 0; break;                              /* CLOSE */
    case 0x03: fputc(s_mem[r1], stdout); break;             /* WRITEC */
    case 0x04: fputs((char *)s_mem + r1, stdout); break;    /* WRITE0 */
    case 0x05: {                                            /* WRITE fd, buf, len */
        uint32_t buf = rd32(r1 + 4), len = rd32(r1 + 8);
        fwrite(s_mem + buf, 1, len, stdout);
        ret = 0;
        break;
    }
    case 0x06: ret = rd32(r1 + 8); break;                   /* READ: nothing read */
    case 0x09: ret = 1; break;                              /* ISTTY */
    case 0x0A: ret = 0; break;                              /* SEEK */
    case 0x0C: ret = 0; break;                              /* FLEN */
    case 0x10: ret = (uint32_t)(s_cycle / 3960000u); break; /* CLOCK (centiseconds) */
    case 0x11: ret = 0; break;                              /* TIME */
    case 0x13: ret = 0; break;                              /* ERRNO */
    case 0x15: {                                            /* GET_CMDLINE */
        uint32_t buf = rd32(r1);
        strcpy((char *)s_mem + buf, "sim");
        wr32(r1 + 4, 3);
        ret = 0;
        break;
    }
    case 0x16: {                                            /* HEAPINFO */
        uint32_t blk = rd32(r1);
        wr32(blk + 0, s_heapBase);
        wr32(blk + 4, 0x0E000000);
        wr32(blk + 8, 0x0FFF0000);
        wr32(blk + 12, 0x0F000000);
        ret = 0;
        break;
    }
    case 0x18:                                              /* EXIT */
    case 0x20:
        s_exit = (r1 == 0x20026) ? 0 : 1;
        if (r0 == 0x20) s_exit = (int)rd32(r1 + 4);
        uc_emu_stop(uc);
        break;
    default:
        fprintf(stderr, "semihosting op %#x not handled\n", r0);
        ret = (uint32_t)-1;
        break;
    }
    uc_reg_write(uc, UC_ARM_REG_R0, &ret);
}

/* ------------------------------------------------------------ main */
static uint32_t find_symbol(FILE *f, const Elf32_Ehdr *eh, const char *name) {
    Elf32_Shdr sh[128];
    if (eh->e_shnum > 128) return 0;
    fseek(f, eh->e_shoff, SEEK_SET);
    if (fread(sh, sizeof(Elf32_Shdr), eh->e_shnum, f) != eh->e_shnum) return 0;
    for (int i = 0; i < eh->e_shnum; i++) {
        if (sh[i].sh_type != SHT_SYMTAB) continue;
        Elf32_Shdr *strh = &sh[sh[i].sh_link];
        char *str = malloc(strh->sh_size);
        fseek(f, strh->sh_offset, SEEK_SET);
        if (fread(str, 1, strh->sh_size, f) != strh->sh_size) return 0;
        int n = sh[i].sh_size / sizeof(Elf32_Sym);
        Elf32_Sym *syms = malloc(sh[i].sh_size);
        fseek(f, sh[i].sh_offset, SEEK_SET);
        if (fread(syms, sizeof(Elf32_Sym), n, f) != (size_t)n) return 0;
        for (int k = 0; k < n; k++)
            if (strcmp(str + syms[k].st_name, name) == 0) return syms[k].st_value & ~1u;
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <elf> [fill write burst]\n", argv[0]);
        return 2;
    }
    if (argc >= 5) {
        P_FILL = atoi(argv[2]);
        P_WRITE = atoi(argv[3]);
        P_BURST = atoi(argv[4]);
    }
    if (argc >= 6) P_WT = atoi(argv[5]);
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    Elf32_Ehdr eh;
    if (fread(&eh, sizeof eh, 1, f) != 1) return 2;
    s_mem = calloc(MEM_SIZE, 1);
    uint32_t top = 0;
    for (int i = 0; i < eh.e_phnum; i++) {
        Elf32_Phdr ph;
        fseek(f, eh.e_phoff + i * eh.e_phentsize, SEEK_SET);
        if (fread(&ph, sizeof ph, 1, f) != 1) return 2;
        if (ph.p_type != PT_LOAD) continue;
        fseek(f, ph.p_offset, SEEK_SET);
        if (fread(s_mem + ph.p_paddr, 1, ph.p_filesz, f) != ph.p_filesz) return 2;
        if (ph.p_vaddr + ph.p_memsz > top) top = ph.p_vaddr + ph.p_memsz;
    }
    s_heapBase = (top + 0xFFF) & ~0xFFFu;
    s_markAddr = find_symbol(f, &eh, "sim_mark");
    if (!s_markAddr) { fprintf(stderr, "sim_mark not found\n"); return 2; }

    cache_init(&s_ic, 16 * 1024);
    cache_init(&s_dc, 8 * 1024);
    s_dec = calloc(DEC_WORDS, sizeof(Dec));
    s_decOk = calloc(DEC_WORDS, 1);

    if (uc_open(UC_ARCH_ARM, UC_MODE_ARM, &s_uc) != UC_ERR_OK) return 2;
    uc_ctl_set_cpu_model(s_uc, UC_CPU_ARM_926);
    uc_mem_map_ptr(s_uc, 0, MEM_SIZE, UC_PROT_ALL, s_mem);
    uc_hook h1, h2, h3;
    uc_hook_add(s_uc, &h1, UC_HOOK_CODE, hook_code, NULL, 1, 0);
    uc_hook_add(s_uc, &h2, UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, hook_mem, NULL, 1, 0);
    uc_hook_add(s_uc, &h3, UC_HOOK_INTR, hook_intr, NULL, 1, 0);
    uint32_t sp = 0x0FFF0000;
    uc_reg_write(s_uc, UC_ARM_REG_SP, &sp);
    uint32_t pc = eh.e_entry;
    while (s_exit < 0) {
        uc_err e = uc_emu_start(s_uc, pc, 0xFFFFFFFF, 0, 0);
        if (e != UC_ERR_OK) {
            uc_reg_read(s_uc, UC_ARM_REG_PC, &pc);
            fprintf(stderr, "emulation error %s at %08x\n", uc_strerror(e), pc);
            return 3;
        }
        if (s_exit >= 0) break;
        uc_reg_read(s_uc, UC_ARM_REG_PC, &pc);
    }
    fflush(stdout);
    /* results: one line per scene */
    for (int s = 0; s < s_nScenes; s++) {
        int fr = s_frames[s] ? s_frames[s] : 1;
        printf("result %d|%d|%llu|%llu|%llu|%llu|%llu|%llu|%llu|%llu|%llu|%llu|%llu|%llu\n", s, fr,
               (unsigned long long)s_regCycles[s][1], (unsigned long long)s_regCycles[s][2],
               (unsigned long long)s_regCycles[s][3], (unsigned long long)s_regCycles[s][0],
               (unsigned long long)s_regInstr[s][1], (unsigned long long)s_regInstr[s][2],
               (unsigned long long)s_regInstr[s][3], (unsigned long long)s_sceneStall[s][0],
               (unsigned long long)s_sceneStall[s][1], (unsigned long long)s_sceneStall[s][2],
               (unsigned long long)s_sceneStall[s][3], (unsigned long long)s_instr);
    }
    printf("cache I %.2f%% miss, D %.2f%% miss\n", 100.0 * s_ic.misses / (double)(s_ic.hits + s_ic.misses + 1),
           100.0 * s_dc.misses / (double)(s_dc.hits + s_dc.misses + 1));
    return s_exit;
}

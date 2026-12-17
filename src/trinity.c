/* Trinity marks with the 4th party member.
 *
 * Every Trinity mark runs the same room-script check before it offers the
 * Trinity reaction command (83): "is party slot 1 Donald or Goofy, and is
 * slot 2 Donald or Goofy?" (script native 281 = character in party slot n).
 * It never looks at slot 3, so with Donald or Goofy as the 4th member the
 * command never appears.
 *
 * Native 281 is wrapped, and only when it is called from that exact check
 * (recognised by the script code around the call: push n; native 281;
 * popv X; pushv X; push 1; eq; pushv X; push 2; eq; or; ... and later in the
 * same segment push 83; native 454) does it answer differently: if the 4th
 * member is Donald or Goofy and the other one is in slot 1 or 2, slot 1 reads
 * as Donald and slot 2 as Goofy. Every other use of native 281 (about 1200
 * call sites, mostly cutscenes) is untouched.
 *
 * The Trinity move itself (script program 50, started with native 126) finds
 * Sora, Donald and Goofy by character, so it picks up the 4th member's body.
 * While it runs, the scene code must not hide or freeze the 4th member
 * (scene.c asks trinity_scene_override()). */
#include <windows.h>
#include "kh1party.h"

#define NATIVES       0x4fa870u            /* script native table (8-byte pointers) */
#define N281_FN       0x1acce0u            /* native 281: party slot -> character */
#define N126_FN       0x1a9d90u            /* native 126: start a script program */
#define RVA_SUBPROG   0x2382524u           /* number of the running sub-program, 0 = none */

#define TH_CODE   0x80                     /* thread: u32 *code */
#define TH_PC     0x190                    /* thread: index of the instruction being run */
#define TH_SP     0x194                    /* thread: stack top index */
#define TH_STACK  0x198                    /* thread: s32 stack[] */

#define OP_ARITH  1
#define OP_END    5
#define OP_PUSH   9
#define OP_PUSHV  10
#define OP_POPV   11
#define OP_NATIVE 24
#define AR_EQ     6
#define AR_OR     13
#define W(arg, op) (((u32)(arg) & 0xffffffu) | ((u32)(op) << 24))
#define WOP(w)     ((w) >> 24)
#define WARG(w)    ((w) & 0xffffffu)

#define SCAN_MAX  600                      /* instructions searched for the segment's end */

typedef u64 (*NativeFn)(u8 *thread);
static NativeFn o_n281, o_n126;

static int g_tri_state;                    /* 0 off, 1 starting, 2 running */
static int g_tri_frames;

/* code[k] is "native 281" and the Trinity check pattern surrounds it. */
static int is_trinity_check(const u32 *code, int k)
{
    u32 x;
    int j;
    if (k < 1 || code[k] != W(281, OP_NATIVE))
        return 0;
    if (code[k - 1] != W(1, OP_PUSH) && code[k - 1] != W(2, OP_PUSH))
        return 0;
    if (WOP(code[k + 1]) != OP_POPV)
        return 0;
    x = WARG(code[k + 1]);
    if (code[k + 2] != W(x, OP_PUSHV) || code[k + 3] != W(1, OP_PUSH) ||
        code[k + 4] != W(AR_EQ, OP_ARITH) || code[k + 5] != W(x, OP_PUSHV) ||
        code[k + 6] != W(2, OP_PUSH) || code[k + 7] != W(AR_EQ, OP_ARITH) ||
        code[k + 8] != W(AR_OR, OP_ARITH))
        return 0;
    /* same segment: push 83 then native 454 (enable reaction command 83) */
    for (j = k + 9; j < k + SCAN_MAX && WOP(code[j]) != OP_END; j++)
        if (code[j] == W(83, OP_PUSH) &&
            (code[j + 1] == W(454, OP_NATIVE) || code[j + 2] == W(454, OP_NATIVE) ||
             code[j + 3] == W(454, OP_NATIVE)))
            return 1;
    return 0;
}

/* Is the running instruction of this thread inside a Trinity mark's check
 * segment? Searches back to the start of the segment for the check. */
static int in_trinity_segment(u8 *t)
{
    const u32 *code = *(const u32 **)(t + TH_CODE);
    int pc = *(s32 *)(t + TH_PC), k;
    if (!code || pc < 1)
        return 0;
    for (k = pc - 1; k >= 1 && pc - k < SCAN_MAX && WOP(code[k]) != OP_END; k--)
        if (is_trinity_check(code, k))
            return 1;
    return 0;
}

/* The 4th member is Donald or Goofy and the other one is a regular friend. */
static int reserve_completes_trinity(void)
{
    u8 r, a, b;
    if (!SAVE())
        return 0;
    r = PARTY_LIST(3); a = PARTY_LIST(1); b = PARTY_LIST(2);
    if (r != 1 && r != 2)
        return 0;
    return a == 3 - r || b == 3 - r;
}

static u64 n281_hook(u8 *t)
{
    s32 *top = (s32 *)(t + TH_STACK) + *(s32 *)(t + TH_SP);
    s32 n = *top;
    u64 r = o_n281(t);
    if ((n == 1 || n == 2) && reserve_completes_trinity()) {
        const u32 *code = *(const u32 **)(t + TH_CODE);
        if (code && is_trinity_check(code, *(s32 *)(t + TH_PC))) {
            if (g_debug && *top != n)
                logf_("trinity: slot %d reads as %s (4th member)", n, n == 1 ? "Donald" : "Goofy");
            *top = n;           /* 1 = Donald, 2 = Goofy */
        }
    }
    return r;
}

static u64 n126_hook(u8 *t)
{
    s32 prog = ((s32 *)(t + TH_STACK))[*(s32 *)(t + TH_SP)];
    int tri = prog == 50 && reserve_completes_trinity() && in_trinity_segment(t);
    u64 r;
    if (tri) {
        scene_release_extra();          /* show the 4th member before the move starts */
        g_tri_state = 1;
        g_tri_frames = 0;
        if (g_debug)
            logf_("trinity: move started with the 4th member");
    }
    r = o_n126(t);
    return r;
}

/* Called every frame by the scene code: 1 while the Trinity move runs.
 * State 1: started, waiting to see the program run (sub-program number set);
 * state 2: running, ends when the sub-program number is back to 0. */
int trinity_scene_override(void)
{
    int running;
    if (!g_tri_state)
        return 0;
    running = G32(RVA_SUBPROG) != 0;
    g_tri_frames++;
    if (g_tri_state == 1 && running)
        g_tri_state = 2;
    if ((g_tri_state == 1 && g_tri_frames > 30) || (g_tri_state == 2 && !running) ||
        g_tri_frames > 60 * 60) {
        g_tri_state = 0;
        if (g_debug)
            logf_("trinity: move over");
        return 0;
    }
    return 1;
}

/* Swap the two native-table entries for the wrappers. */
static int hook_native(u32 index, u32 fn_rva, void *wrapper, NativeFn *orig, const char *name)
{
    u64 old = (u64)A(fn_rva), nw = (u64)wrapper;
    *orig = (NativeFn)A(fn_rva);
    return patch_bytes(NATIVES + index * 8, &old, &nw, 8, name);
}

int install_trinity(void)
{
    return hook_native(281, N281_FN, (void *)n281_hook, &o_n281, "native 281 (trinity)") &&
           hook_native(126, N126_FN, (void *)n126_hook, &o_n126, "native 126 (trinity)");
}

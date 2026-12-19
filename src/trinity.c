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
 * (scene.c asks trinity_scene_override()).
 *
 * The same room-script slot check also decides which script threads attach
 * to the party characters; see "scripted heals" below. */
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

/* ---------------------------------------------------------- helper gates
 *
 * A few rooms have a spot that needs a particular friend (Aladdin in the
 * Cave of Wonders, Beast in Hollow Bastion). Their script keeps a "helper is
 * here" flag up to date with
 *
 *   push 1; native 281; pop A; push 2; native 281; pop B;
 *   push A; push X; eq; push B; push X; eq; or; jz;    (or X before A)
 *   push 1; pop F; jmp; push 0; pop F
 *
 * and the spot's reaction command plays the helper's event only when F is
 * set. In those rooms only, when X is the 4th member, slot 1 reads as X in
 * that block. The event attaches a script thread to the helper by
 * character, which finds the 4th member; from the moment the spot is used
 * until the event ends the scene code leaves the 4th member to the event. */

#define RVA_WORLD    0x233fe84u           /* current world (8 Agrabah, 15 Hollow Bastion) */
#define RVA_ROOM     0x233fe8cu           /* current room, file number - 1 */
#define N455_FN      0x1af640u            /* native 455: reaction command just used */
#define HELPER_CMD   100                  /* the helper spots' reaction command */

static NativeFn o_n455;

/* Helper character of the gate in the current room, or -1. */
static int helper_char(void)
{
    u32 w = G32(RVA_WORLD), r = G32(RVA_ROOM);
    if (w == 8 && r >= 11 && r <= 13)       /* al12-al14: Cave of Wonders */
        return 5;                            /* Aladdin */
    if (w == 15 && r >= 8 && r <= 10)       /* pc09-pc11 */
        return 9;                            /* Beast */
    return -1;
}

static u32 push_of_pop(u32 op)
{
    switch (op) {
    case 11: return 10;                      /* local */
    case 13: return 12;                      /* byte */
    case 15: return 14;                      /* word */
    case 17: return 16;                      /* dword */
    default: return 0;
    }
}

/* code[k] starts the helper-flag block: returns X, or -1. */
static int helper_flag_char(const u32 *code, int k)
{
    u32 a, b, pA, pB, x, f;
    if (k < 0 || code[k] != W(1, OP_PUSH) || code[k + 1] != W(281, OP_NATIVE) ||
        code[k + 3] != W(2, OP_PUSH) || code[k + 4] != W(281, OP_NATIVE))
        return -1;
    a = code[k + 2]; b = code[k + 5];
    if (!push_of_pop(WOP(a)) || WOP(b) != WOP(a))
        return -1;
    pA = W(WARG(a), push_of_pop(WOP(a)));
    pB = W(WARG(b), push_of_pop(WOP(b)));
    if (code[k + 6] == pA && code[k + 9] == pB && code[k + 10] == code[k + 7])
        x = code[k + 7];
    else if (code[k + 7] == pA && code[k + 10] == pB && code[k + 9] == code[k + 6])
        x = code[k + 6];
    else
        return -1;
    if (WOP(x) != OP_PUSH || code[k + 8] != W(AR_EQ, OP_ARITH) || code[k + 11] != W(AR_EQ, OP_ARITH) ||
        code[k + 12] != W(AR_OR, OP_ARITH) || WOP(code[k + 13]) != 3 || code[k + 14] != W(1, OP_PUSH))
        return -1;
    f = code[k + 15];
    if (!push_of_pop(WOP(f)) || WOP(code[k + 16]) != 2 || code[k + 17] != W(0, OP_PUSH) || code[k + 18] != f)
        return -1;
    return (int)WARG(x);
}

/* Are the regular friends in a scene (steered or hidden by the event)? */
static int friends_in_scene(void)
{
    for (int i = 1; i <= 2; i++) {
        u8 *o = PARTY(i);
        if (o && ent_active(o) && ((F32(o, ENT_EVFLAGS) & 1) || !(F32(o, ENT_FLAGS) & 1)))
            return 1;
    }
    return 0;
}

/* The helper's event starts when the spot's reaction command is used
 * (native 455 reports it to the script). From then until the friends leave
 * the event, the scene code leaves the 4th member to the event script, so
 * the event can attach, show and steer it. State 1: command used, waiting
 * for the event; 2: event running. */
static int g_help_state, g_help_frames;

static int helper_scene_override(void)
{
    if (!g_help_state)
        return 0;
    g_help_frames++;
    if (g_help_state == 1 && friends_in_scene())
        g_help_state = 2;
    if ((g_help_state == 1 && g_help_frames > 300) || (g_help_state == 2 && !friends_in_scene()) ||
        g_help_frames > 60 * 120) {
        g_help_state = 0;
        if (g_debug)
            logf_("helper gate: event over");
        return 0;
    }
    return 1;
}

static u64 n455_hook(u8 *t)
{
    u64 r = o_n455(t);
    s32 cmd = ((s32 *)(t + TH_STACK))[*(s32 *)(t + TH_SP)];
    int hc;
    if (cmd == HELPER_CMD && !g_help_state && SAVE() && (hc = helper_char()) > 0 && PARTY_LIST(3) == hc &&
        SLOT3() && ent_active(SLOT3())) {
        scene_release_extra();
        g_help_state = 1;
        g_help_frames = 0;
        if (g_debug)
            logf_("helper gate: spot used with the helper (char %d) as 4th member", hc);
    }
    return r;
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
    if (n == 1 && SAVE()) {
        int hc = helper_char();
        const u32 *code = *(const u32 **)(t + TH_CODE);
        if (hc > 0 && PARTY_LIST(3) == hc && code && helper_flag_char(code, *(s32 *)(t + TH_PC) - 1) == hc) {
            if (g_debug && *top != hc)
                logf_("helper gate: slot 1 reads as char %d (4th member)", hc);
            *top = hc;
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
    if (helper_scene_override())
        return 1;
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

/* ---------------------------------------------------------- scripted heals
 *
 * Room scripts give each party character its own script thread, and that
 * thread attaches to its character only if the character is a regular
 * friend. The block, at the start of the thread (segment 1):
 *
 *   push 1; native 281; pop A; push 2; native 281; pop B;
 *   push X; push A; eq; push X; push B; eq; or; jz +3;   (or A before X)
 *   push <party id>; native 10            (attach)
 *
 * With X as the 4th member the thread stays unattached, so when the room
 * later fully heals that thread's character (native 571, e.g. after the
 * Unknown in the Chapel) nothing happens; often the heal of the character
 * who "sits out" (party list slot 3) is skipped outright, and its thread is
 * attached to a stand-in model for the room's scenes instead. The attach itself is left alone
 * (attaching would let the room's scenes move the 4th member); native 571
 * is wrapped instead: when a heal sequence runs and one of its targets is
 * a thread whose attach block names the 4th member's character,
 * the 4th member is healed. */

#define N571_FN      0x1b12d0u            /* native 571: full heal of thread n's character */
#define THREAD_REC   0x1c2ee0u            /* (bank flag, n) -> thread record of the running program */
#define FULL_HEAL    0x2a56f0u            /* full heal of an entity */
#define TH_ENTITY    0x08                 /* thread: attached entity */
#define TH_FLAGS     0x33c                /* thread: bit 5 = which thread bank native 571 uses */
#define OP_PUSHV_    10
#define OP_POPV_     11
#define OP_PUSHB     12
#define OP_POPB      13
#define OP_JZ        3
#define OP_PUSH2     21

static NativeFn o_n571;

/* Character named by the "attach if regular friend" block in the first two
 * segments of this thread's code, or -1. */
static int attach_block_char(const u32 *code)
{
    int ends = 0;
    for (int k = 0; k < 400 && ends < 2; k++) {
        u32 w = code[k];
        if (WOP(w) == OP_END) {
            ends++;
            continue;
        }
        if (w != W(1, OP_PUSH) || code[k + 1] != W(281, OP_NATIVE) || code[k + 3] != W(2, OP_PUSH) ||
            code[k + 4] != W(281, OP_NATIVE))
            continue;
        u32 popA = code[k + 2], popB = code[k + 5];
        u32 pushop = WOP(popA) == OP_POPB ? OP_PUSHB : WOP(popA) == OP_POPV_ ? OP_PUSHV_ : 0;
        if (!pushop || WOP(popB) != WOP(popA))
            continue;
        /* each comparison either "push X; push A" or "push A; push X" */
        u32 pA = W(WARG(popA), pushop), pB = W(WARG(popB), pushop), x;
        if (code[k + 7] == pA && code[k + 9] == code[k + 6] && code[k + 10] == pB)
            x = code[k + 6];
        else if (code[k + 6] == pA && code[k + 9] == pB && code[k + 10] == code[k + 7])
            x = code[k + 7];
        else
            continue;
        if (WOP(x) != OP_PUSH || code[k + 8] != W(AR_EQ, OP_ARITH) || code[k + 11] != W(AR_EQ, OP_ARITH) ||
            code[k + 12] != W(AR_OR, OP_ARITH) || WOP(code[k + 13]) != OP_JZ ||
            WOP(code[k + 14]) != OP_PUSH || (WARG(code[k + 14]) >> 16) != 3 || code[k + 15] != W(10, OP_NATIVE))
            continue;
        return (int)WARG(x);
    }
    return -1;
}

/* Is thread n of the running program a party thread meant for character c? */
static int thread_is_for(u8 *caller, s32 n, int c)
{
    u8 *rec = FN(THREAD_REC, u8 *, int, int)((*(u32 *)(caller + TH_FLAGS) >> 5) & 1, n);
    const u32 *code;
    if (!rec)
        return 0;
    /* Attachment is not checked: with the 4th member sitting out, its
     * thread is unattached or attached to a stand-in model for scenes. */
    code = *(const u32 **)(rec + TH_CODE);
    return code && attach_block_char(code) == c;
}

/* A heal sequence heals each party thread in turn, often skipping the
 * character who "sits out" (push X; push <sitting-out byte>; ne; jz; push n;
 * native 571). The scripts read "sits out" from party list slot 3
 * (native 281(3)), i.e. the 4th member. When any heal of
 * the sequence runs, every heal target in the current segment is checked,
 * skipped ones included. */
static u64 n571_hook(u8 *t)
{
    u8 *e = SLOT3();
    if (e && ent_active(e) && SAVE() && PARTY_LIST(3) != 0xff) {
        const u32 *code = *(const u32 **)(t + TH_CODE);
        int pc = *(s32 *)(t + TH_PC), c = PARTY_LIST(3), lo = pc, hi = pc;
        while (lo > 0 && pc - lo < SCAN_MAX && WOP(code[lo - 1]) != OP_END)
            lo--;
        while (hi - pc < SCAN_MAX && WOP(code[hi]) != OP_END)
            hi++;
        for (int k = lo + 1; k < hi; k++) {
            if (code[k] != W(571, OP_NATIVE) || (WOP(code[k - 1]) != OP_PUSH && WOP(code[k - 1]) != OP_PUSH2))
                continue;
            s32 n = (s32)WARG(code[k - 1]);
            if (thread_is_for(t, n, c)) {
                FN(FULL_HEAL, void, u8 *)(e);
                if (g_debug)
                    logf_("scripted heal: thread %d is the 4th member's (char %d), healed", n, c);
                break;
            }
        }
    }
    return o_n571(t);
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
           hook_native(126, N126_FN, (void *)n126_hook, &o_n126, "native 126 (trinity)") &&
           hook_native(571, N571_FN, (void *)n571_hook, &o_n571, "native 571 (scripted heal)") &&
           hook_native(455, N455_FN, (void *)n455_hook, &o_n455, "native 455 (helper gate)");
}

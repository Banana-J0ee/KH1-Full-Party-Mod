/* Offline test of the Trinity-check recognition in src/trinity.c against the
 * scripts of every room. Vectors: tools from the investigation dump, for each
 * script thread its code words and the indices of its native 281/126 calls.
 * Build: gcc -O1 -w -I shim -include shim/windows.h -o trinity_test trinity_test.c
 * Run:   ./trinity_test vectors.bin */
#include <stdio.h>
#include <stdlib.h>
#include "../src/trinity.c"
u8 *g_base; int g_debug; int g_patch_errors;
void logf_(const char *f, ...) { (void)f; }
int patch_bytes(u32 a, const void *b, const void *c, size_t n, const char *m) { return 1; }
void scene_release_extra(void) {}
u8 *game_addr(u32 r) { return g_base + r; }
int g_unmapped;
int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    unsigned hdr[2], calls281 = 0, hit281 = 0, calls126 = 0, hit126 = 0;
    static u8 thread[0x400];
    while (fread(hdr, 4, 2, f) == 2) {
        u32 *code = malloc((hdr[0] + 16) * 4);
        fread(code, 4, hdr[0], f);
        for (unsigned i = 0; i < 16; i++) code[hdr[0] + i] = W(0, OP_END);
        for (unsigned c = 0; c < hdr[1]; c++) {
            unsigned kv[2];
            fread(kv, 4, 2, f);
            *(const u32 **)(thread + TH_CODE) = code;
            *(s32 *)(thread + TH_PC) = kv[0];
            if (kv[1] == 281) { calls281++; hit281 += is_trinity_check(code, kv[0]); }
            else              { calls126++; hit126 += in_trinity_segment(thread); }
        }
        free(code);
    }
    printf("native 281 calls %u, recognised as the Trinity check %u\n", calls281, hit281);
    printf("native 126 calls %u, inside a Trinity mark's check segment %u\n", calls126, hit126);
    return 0;
}

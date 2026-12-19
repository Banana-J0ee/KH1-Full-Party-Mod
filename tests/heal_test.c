/* Offline test of the scripted-heal attach-block recognition (src/trinity.c)
 * against every script thread of every room: threads.bin holds, per thread,
 * u32 count + code words.  Build like trinity_test.c. */
#include <stdio.h>
#include <stdlib.h>
#include "../src/trinity.c"
u8 *g_base; int g_debug; int g_patch_errors;
void logf_(const char *f, ...) { (void)f; }
int patch_bytes(u32 a, const void *b, const void *c, size_t n, const char *m) { return 1; }
void scene_release_extra(void) {}
s64 g_code_delta, g_data_delta;
int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    unsigned n, threads = 0, hits = 0, bychar[64] = {0};
    while (fread(&n, 4, 1, f) == 1) {
        u32 *code = calloc(n + 420, 4);
        fread(code, 4, n, f);
        for (unsigned i = n; i < n + 420; i++) code[i] = W(16, OP_END);
        int c = attach_block_char(code);
        threads++;
        if (c >= 0) { hits++; if (c < 64) bychar[c]++; }
        free(code);
    }
    printf("threads %u, attach blocks %u\n", threads, hits);
    for (int c = 0; c < 64; c++) if (bychar[c]) printf("  char %d: %u\n", c, bychar[c]);
    return 0;
}

// Source of push-counter/assets/scripts/pushes.wasm (kept outside the mod folder: --make-mod accepts only assets/ and mod.info). Build:
//   clang --target=wasm32 -nostdlib -O2 -Wl,--no-entry -Wl,--allow-undefined -Wl,-z,stack-size=4096 -fuse-ld=lld -I<engine>/modules/script/sdk -o ../push-counter/assets/scripts/pushes.wasm pushes.c
// Counts "Push" events (the game's EventKind) and shows "Pushes: N" in the HUD's script line (the value named "hud").
#include "mk.h"

static int pushes;

MK_EXPORT("mk_init") void init(void) { mk_log(MK_STR("push counter ready")); }

MK_EXPORT("mk_on_feedback") void on_feedback(const char* kind, int length, int player) {
    (void)player;
    if (length != 4 || kind[0] != 'P' || kind[1] != 'u' || kind[2] != 's' || kind[3] != 'h') return;
    ++pushes;
    char text[24] = {'P', 'u', 's', 'h', 'e', 's', ':', ' '};
    int n = 8;
    char digits[12];
    int d = 0, v = pushes;
    do { digits[d++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (d) text[n++] = digits[--d];
    mk_set_value(MK_STR("hud"), text, n);
}

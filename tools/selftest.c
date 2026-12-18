// Self-check under Wine: a fake runtime object shaped like Vodka's speech table, then load the mod and call it.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
static long stub(void) { return 0; }
static long addref(void) { return 1; }
static long closef(void) { return 0; }
static long dummy8(void) { return 0; }
static long dummy9(void) { return 0; }
static int created;
static long create(void *s, void *y, const char *w, void **o) { (void)s; (void)y; (void)w; *o = 0; created++; return 0; }
typedef long (*fn)();
static const void *table[22] = {stub, addref, addref, stub, stub, stub, stub, stub, dummy8, dummy9, closef,
                                stub, stub, create, closef, stub, stub, stub, stub, stub, stub, create};
static const char name[] = "accessibility";
static const struct { const char *p; UINT64 len; const void *const *vt; } object = {name, 13, table};
static int voices;
static BOOL CALLBACK cb(const void *info, void *ctx) { (void)ctx; voices++; return strcmp(((const char *const *)info)[1], "Piper") == 0; }
int main(int argc, char **argv) {
    (void)argc;
    printf("object at %p\n", (void *)&object);
    assert(LoadLibraryA(argv[1]));
    const void *const *t = object.vt;
    void *out;
    ((long (*)(const void *, void *, BOOL (CALLBACK *)(const void *, void *)))t[8])(&object, 0, cb);
    assert(voices == 1);
    ((long (*)(const void *, void *, const char *, void **))t[13])(&object, 0, "Hello\nthere", &out);
    ((long (*)(const void *, void *, const char *, void **))t[13])(&object, 0, "B, Back", &out);
    ((long (*)(const void *, void *, const char *, void **))t[21])(&object, 0, "<speak version='1.0'>New <b>message</b> from Lucia &amp; Jason</speak>", &out);
    assert(created == 3);
    // Bubble fix: a stand-in picker with the game's prologue that returns the owner (+0x28) only when
    // invisible narration is allowed (+0x34), like the game for a bubble's hidden text.
    static const unsigned char code[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0x79, 0x28, 0x48, 0x85, 0xFF,
        0x74, 0x0D, 0x0F, 0xB6, 0x41, 0x34, 0x85, 0xC0, 0x74, 0x05, 0x48, 0x89, 0xF8, 0xEB, 0x02, 0x31, 0xC0,
        0x48, 0x83, 0xC4, 0x40, 0x5B, 0x5F, 0x5E, 0xC3};
    unsigned char *fn = VirtualAlloc(NULL, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memcpy(fn, code, sizeof code);
    unsigned char src[0x40] = {0};
    const char *bubble = "STACK_MessageContentHost.STACK_MessageContentHost_Kid0", *other = "PAN_Header.TXT_Title";
    // A bubble like the game's: bubble -> [other, STACK_MessageContentHost -> [text]].
    static unsigned char bub[0x200], stack[0x200], text[0x200], other_kid[0x200];
    unsigned char *bkids[2] = {other_kid, stack}, *skids[1] = {text}, **pb = bkids, **ps = skids;
    unsigned int two = 2, one = 1, stack_hash = 0xca1a5ef4u;  // joaat("STACK_MessageContentHost"), as in the game
    memcpy(bub + 0x168, &two, 4); memcpy(bub + 0x170, &pb, 8);
    memcpy(stack + 0x134, &stack_hash, 4); memcpy(stack + 0x168, &one, 4); memcpy(stack + 0x170, &ps, 8);
    text[0x155] = 1;
    void *owner = bub;
    memcpy(src + 0x28, &owner, 8);
    void *(*pick)(unsigned char *) = (void *(*)(unsigned char *))fn;
    memcpy(src + 0x18, &bubble, 8);
    assert(pick(src) == NULL);  // the game's behaviour before the fix
    int (*hookf)(unsigned char *) = (int (*)(unsigned char *))GetProcAddress(GetModuleHandleA("gta6-narrator.asi"), "narrator_selftest_hook");
    assert(hookf && hookf(fn));
    assert(pick(src) == text && src[0x34] == 0);  // the bubble's text box is picked, flag restored
    text[0x155] = 0;
    assert(pick(src) == owner);  // a hidden text box is not
    memcpy(src + 0x18, &other, 8);
    assert(pick(src) == NULL);  // other sources unchanged
    puts("selftest ok");
    return 0;
}

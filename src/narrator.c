// GTA 6 Narrator: a Vodka/LARP native mod (.asi).
// The game's own Screen Narration hands its text to the runtime's speech
// synthesizer, which Vodka keeps silent (larp-hle modules/speech.rs). This
// mod finds that method table in vodka.exe, reports one installed voice, and
// writes every narration line to speech.txt beside this file
// ("I|text"), where the Piper daemon speaks it. The game still gets
// Vodka's silent audio, so nothing changes on its side.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <psapi.h>

typedef long (*create_stream_fn)(void *, void *, const char *, void **);
typedef BOOL (*voice_cb)(const void *info, void *context);

static create_stream_fn orig_from_text, orig_from_ssml;
static wchar_t speech_path[MAX_PATH], debug_path[MAX_PATH];
static CRITICAL_SECTION lock;

static void append(const wchar_t *path, const char *s, size_t n) {
    HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w;
    WriteFile(h, s, (DWORD)n, &w, NULL);
    CloseHandle(h);
}

static void debug(const char *msg) {
    append(debug_path, msg, strlen(msg));
    append(debug_path, "\n", 1);
}

// Button prompts the game reads after every screen ("B, Back"); skipped so the real text is heard.
static int is_button_hint(const char *t) {
    static const char *const hints[] = {"A, ", "B, ", "X, ", "Y, ", "A (Hold), ", "B (Hold), ", "X (Hold), ",
        "Y (Hold), ", "Left Bumper", "Right Bumper", "Left Stick", "Right Stick", "Left Trigger", "Right Trigger",
        "D-Pad", "View, ", "Menu, "};
    for (size_t i = 0; i < sizeof hints / sizeof *hints; i++)
        if (!strncmp(t, hints[i], strlen(hints[i]))) return 1;
    return 0;
}

// Writes "I|<text>\n" for the first line of a burst and "Q|<text>\n" for lines that follow within
// 400 ms (the game sends a screen as several lines; each I would cut off the one before). SSML tags dropped, a few entities decoded, line breaks and runs of spaces squeezed.
static void say(const char *text) {
    if (!text) return;
    size_t len = strlen(text);
    char *out = malloc(len + 5);
    if (!out) return;
    size_t n = 0;
    out[n++] = 'I';
    out[n++] = '|';
    int in_tag = 0;
    for (const char *p = text; *p; p++) {
        char c = *p;
        if (c == '<') { in_tag = 1; c = ' '; }
        else if (in_tag) { if (c == '>') in_tag = 0; continue; }
        else if (c == '&') {
            static const struct { const char *e; char c; } ent[] = {
                {"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
            for (int i = 0; i < 5; i++)
                if (!strncmp(p, ent[i].e, strlen(ent[i].e))) { c = ent[i].c; p += strlen(ent[i].e) - 1; break; }
        }
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';
        if (c == ' ' && (n == 2 || out[n - 1] == ' ')) continue;
        out[n++] = c;
    }
    while (n > 2 && out[n - 1] == ' ') n--;
    if (n > 2) {
        out[n++] = '\n';
        out[n] = 0;
        static ULONGLONG last;
        EnterCriticalSection(&lock);
        ULONGLONG now = GetTickCount64();
        out[0] = now - last > 400 ? 'I' : 'Q';
        last = now;
        if (!is_button_hint(out + 2)) append(speech_path, out, n);
        LeaveCriticalSection(&lock);
    }
    free(out);
}

// With a file "debug-calls" beside the mod: every call the game makes into the speech table, raw, in debug.txt.
static int log_calls;

static void log_call(const char *what, const char *text) {
    if (!log_calls) return;
    char head[64];
    snprintf(head, sizeof head, "%llu %s: ", (unsigned long long)GetTickCount64(), what);
    EnterCriticalSection(&lock);
    append(debug_path, head, strlen(head));
    if (text) append(debug_path, text, strlen(text));
    append(debug_path, "\n", 1);
    LeaveCriticalSection(&lock);
}

// Slots Vodka leaves unimplemented: logged, then passed on (they only log and return E_NOTIMPL).
typedef long (*any_fn)(void *, void *, void *, void *);
static any_fn orig_slot[22];
#define SLOT(n) static long slot##n(void *a, void *b, void *c, void *d) { \
    log_call("slot " #n, NULL); return orig_slot[n](a, b, c, d); }
SLOT(3) SLOT(4) SLOT(5) SLOT(6) SLOT(7) SLOT(9) SLOT(10) SLOT(11) SLOT(12) SLOT(14) SLOT(15) SLOT(16) SLOT(17) SLOT(18) SLOT(19) SLOT(20)
static const struct { int n; any_fn fn; } logged_slots[] = {{3, slot3}, {4, slot4}, {5, slot5}, {6, slot6}, {7, slot7},
    {9, slot9}, {10, slot10}, {11, slot11}, {12, slot12}, {14, slot14}, {15, slot15}, {16, slot16}, {17, slot17},
    {18, slot18}, {19, slot19}, {20, slot20}};

static long from_text(void *self, void *synth, const char *words, void **out) {
    log_call("text", words);
    say(words);
    return orig_from_text(self, synth, words, out);
}

static long from_ssml(void *self, void *synth, const char *ssml, void **out) {
    log_call("ssml", ssml);
    say(ssml);
    return orig_from_ssml(self, synth, ssml, out);
}


// ---- Bubble fix: the game's narration-target picker ------------------------------------------
// GTA VI 1.0.2.1 (Xbox, PE timestamp 0x6AF783D4): rage::fwuiNarrationSourceUIObject's target picker
// (RVA 0x2A455F0) resolves the source's path from its owner (+0x28), then drops the object unless it is
// visible (+0x155) with opacity above the source's threshold (+0x30) or the source allows invisible
// narration (+0x34). Message bubbles' text fails that check, so a highlighted bubble reads only the
// button hints. For the bubble sources (path at +0x18) we ask again with invisible narration allowed.
#define TITLE_STAMP 0x6AF783D4u
#define TITLE_SIZE 0xB06D000u
#define PICK_RVA 0x2A455F0u
static const BYTE pick_prologue[14] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0x79, 0x28, 0x48, 0x85, 0xFF};
typedef void *(*pick_fn)(BYTE *source);
static pick_fn pick_orig;  // trampoline

static int bubble_path(const char *path) {
    // The bubble's sender name comes first and is hidden in a one-to-one chat; the rest are its text.
    return path && (strstr(path, "STACK_MessageContentHost_Kid") || strstr(path, "TXT_Response_Message") ||
                    strstr(path, "GRD_Contact_Header.TXT_Sender_Name") || strstr(path, "GRD_Contact_Header.TXT_Group_Member"));
}

// fwuiObject (containers): child count +0x168 (u32), child array +0x170, name hash +0x134 (case-sensitive joaat).
// The bubble paths name created children "<stack>_Kid<N>", which the game's lookup does not find (their names
// hash to something else), so it falls back to the bubble itself, which has no text. We walk the path ourselves:
// a "_Kid<N>" segment is child N, any other segment the child of that name.
static UINT32 joaat_cs(const char *s, size_t n) {
    UINT32 h = 0;
    for (size_t i = 0; i < n; i++) { h += (BYTE)s[i]; h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}

static BYTE *child_at(BYTE *o, UINT32 i) {
    UINT32 count = *(UINT32 *)(o + 0x168);
    BYTE **kids = *(BYTE ***)(o + 0x170);
    if (count > 64 || i >= count || (UINT64)kids < 0x10000) return NULL;
    BYTE *k = kids[i];
    return (UINT64)k < 0x10000 ? NULL : k;
}

static BYTE *walk(BYTE *o, const char *path) {
    while (o && *path) {
        const char *dot = strchr(path, '.');
        size_t n = dot ? (size_t)(dot - path) : strlen(path);
        const char *kid = NULL;
        for (const char *p = path; p + 4 <= path + n; p++) if (!strncmp(p, "_Kid", 4)) kid = p + 4;
        if (kid && kid < path + n) {
            o = child_at(o, (UINT32)atoi(kid));
        } else {
            UINT32 want = joaat_cs(path, n), count = *(UINT32 *)(o + 0x168);
            BYTE *next = NULL;
            for (UINT32 i = 0; i < count && i < 64 && !next; i++) {
                BYTE *k = child_at(o, i);
                if (k && *(UINT32 *)(k + 0x134) == want) next = k;
            }
            o = next;
        }
        path += n + (dot ? 1 : 0);
    }
    return o;
}

static void *pick_hook(BYTE *source) {
    void *target = pick_orig(source);
    const char *path = *(const char **)(source + 0x18);
    BYTE *owner = *(BYTE **)(source + 0x28);
    void *first = target;
    if (!target && bubble_path(path)) {
        BYTE allow = source[0x34];
        source[0x34] = 1;
        target = pick_orig(source);
        source[0x34] = allow;
    }
    if (owner && target == owner && path && strstr(path, "_Kid")) {
        BYTE *found = walk(owner, path);
        if (found && found[0x155] == 1) target = found;  // only a visible part, as the game itself requires
    }
    if (log_calls) {
        char msg[240];
        snprintf(msg, sizeof msg, "%.150s owner %p -> %p%s", path ? path : "(none)", (void *)owner, target,
                 first != target ? " (fixed)" : "");
        log_call("pick", msg);
    }
    return target;
}

static BYTE *find_title(void) {
    HMODULE mods[1024];
    DWORD need = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) return NULL;
    for (DWORD i = 0; i < need / sizeof *mods && i < 1024; i++) {
        BYTE *b = (BYTE *)mods[i];
        IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew);
        if (nt->FileHeader.TimeDateStamp == TITLE_STAMP && nt->OptionalHeader.SizeOfImage == TITLE_SIZE) return b;
    }
    return NULL;
}

static int hook_at(BYTE *fn) {
    if (memcmp(fn, pick_prologue, sizeof pick_prologue)) { debug("bubble fix: unexpected code, not installed"); return 0; }
    // Trampoline: the 14 moved bytes (no relative addressing in them), then jmp back to fn + 14.
    BYTE *tramp = VirtualAlloc(NULL, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return 0;
    static const BYTE jmp_abs[6] = {0xFF, 0x25, 0, 0, 0, 0};  // jmp [rip+0]; then the 8-byte address
    memcpy(tramp, fn, 14);
    memcpy(tramp + 14, jmp_abs, 6);
    UINT64 back = (UINT64)(fn + 14);
    memcpy(tramp + 20, &back, 8);
    pick_orig = (pick_fn)tramp;
    BYTE patch[14];
    memcpy(patch, jmp_abs, 6);
    UINT64 to = (UINT64)pick_hook;
    memcpy(patch + 6, &to, 8);
    DWORD old;
    if (!VirtualProtect(fn, 14, PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(fn, patch, 14);
    VirtualProtect(fn, 14, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 14);
    debug("bubble fix installed");
    return 1;
}

// For tools/selftest.c only: hooks a stand-in function with the same prologue.
__declspec(dllexport) int narrator_selftest_hook(BYTE *fn) { return hook_at(fn); }

// The title image is mapped after the mods load: look for it for up to 10 minutes.
static DWORD WINAPI wait_for_title(void *unused) {
    (void)unused;
    for (int i = 0; i < 1200; i++) {
        BYTE *title = find_title();
        if (title) { hook_at(title + PICK_RVA); return 0; }
        Sleep(500);
    }
    debug("bubble fix: game code not found");
    return 0;
}

// XSpeechSynthesizerVoiceInformation: description, display name, gender, voice id, language.
static const struct { const char *description, *name; int gender; const char *id, *language; } voice = {
    "Piper (GTA 6 Narrator mod)", "Piper", 1, "gta6-narrator-piper", "en-US"};

static long enumerate_voices(void *self, void *context, voice_cb callback) {
    (void)self;
    if (callback) callback(&voice, context);
    return 0;
}

// Vodka's runtime object is { method table, &'static str area }; Rust may put the fields in either order.
// The speech table is recognised by its shape: slots 1 and 2 share AddRef, 0x50/0x70 share close and
// 0x68/0xa8 share create_stream (larp-hle modules/speech.rs).
static int data_section(const IMAGE_SECTION_HEADER *s) {
    return (s->Characteristics & IMAGE_SCN_MEM_READ) && !(s->Characteristics & IMAGE_SCN_MEM_EXECUTE);
}

static void **find_table(void) {
    BYTE *base = (BYTE *)GetModuleHandleW(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    int nsec = nt->FileHeader.NumberOfSections;
    BYTE *end = base + nt->OptionalHeader.SizeOfImage;
    void **found = NULL;
    int count = 0;
    for (int s = 0; s < nsec; s++) {
        if (!data_section(&sec[s])) continue;
        BYTE *lo = base + sec[s].VirtualAddress, *hi = lo + sec[s].Misc.VirtualSize;
        for (BYTE *a = lo; a + 13 <= hi; a++) {  // every copy of the name
            if (memcmp(a, "accessibility", 13)) continue;
            for (int r = 0; r < nsec; r++) {  // every { name, 13 } pair pointing at it
                if (!data_section(&sec[r]) || sec[r].Misc.VirtualSize < 32) continue;
                UINT64 *p = (UINT64 *)(base + sec[r].VirtualAddress) + 1;
                UINT64 *q = (UINT64 *)(base + sec[r].VirtualAddress + (sec[r].Misc.VirtualSize & ~7u)) - 2;
                for (; p < q; p++) {
                    if (p[0] != (UINT64)a || p[1] != 13) continue;
                    UINT64 cand[2] = {p[-1], p[2]};
                    for (int k = 0; k < 2; k++) {
                        void **t = (void **)cand[k];
                        if ((BYTE *)t < base || (BYTE *)(t + 22) > end) continue;
                        if (t[1] == t[2] && t[13] == t[21] && t[10] == t[14] && t[8] != t[9] && t != found) {
                            count++;
                            found = t;
                        }
                    }
                }
            }
        }
    }
    return count == 1 ? found : NULL;  // none or ambiguous: leave Vodka alone
}

static void install(void) {
    void **t = find_table();
    if (!t) { debug("speech table not found: this Vodka build is not supported, narration stays silent"); return; }
    DWORD old;
    if (!VirtualProtect(t, 22 * sizeof(void *), PAGE_READWRITE, &old)) { debug("could not unprotect the speech table"); return; }
    orig_from_text = (create_stream_fn)t[13];
    orig_from_ssml = (create_stream_fn)t[21];
    t[8] = (void *)enumerate_voices;
    t[13] = (void *)from_text;
    t[21] = (void *)from_ssml;
    if (log_calls)
        for (size_t i = 0; i < sizeof logged_slots / sizeof *logged_slots; i++) {
            orig_slot[logged_slots[i].n] = (any_fn)t[logged_slots[i].n];
            t[logged_slots[i].n] = (void *)logged_slots[i].fn;
        }
    VirtualProtect(t, 22 * sizeof(void *), old, &old);
    char msg[96];
    snprintf(msg, sizeof msg, "hooked speech table at %p", (void *)t);
    debug(msg);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    InitializeCriticalSection(&lock);
    // speech.txt and debug.txt go beside this file (Wine hides the Linux HOME).
    DWORD n = GetModuleFileNameW(inst, speech_path, MAX_PATH);
    if (!n || n >= MAX_PATH - 16) return TRUE;
    wchar_t *slash = wcsrchr(speech_path, L'\\');
    if (!slash) return TRUE;
    slash[1] = 0;
    wcscpy(debug_path, speech_path);
    wcscat(speech_path, L"speech.txt");
    wcscat(debug_path, L"debug.txt");
    wchar_t flag[MAX_PATH];
    wcscpy(flag, debug_path);
    wcscpy(wcsrchr(flag, L'\\') + 1, L"debug-calls");
    log_calls = GetFileAttributesW(flag) != INVALID_FILE_ATTRIBUTES;
    // Start each game with an empty speech file (the daemon rereads from the top when it shrinks).
    CloseHandle(CreateFileW(speech_path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, NULL));
    // A file "no-speech" beside the mod leaves the runtime's own voice alone (a build that can speak by itself).
    wcscpy(wcsrchr(flag, L'\\') + 1, L"no-speech");
    if (GetFileAttributesW(flag) == INVALID_FILE_ATTRIBUTES) install();
    // A file "no-bubble-fix" turns the message bubble fix off.
    wcscpy(wcsrchr(flag, L'\\') + 1, L"no-bubble-fix");
    if (GetFileAttributesW(flag) == INVALID_FILE_ATTRIBUTES) CloseHandle(CreateThread(NULL, 0, wait_for_title, NULL, 0, NULL));
    return TRUE;
}

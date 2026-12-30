/* kbprobe: what Apple's TIS / UCKeyTranslate answer for a keyboard layout.
 *   kbprobe list                      every keyboard layout input source (id, name, uchr size)
 *   kbprobe register FILE             TISRegisterInputSource of a .keylayout file (then dump / list see it in the same process only after this call)
 *   kbprobe uchr FILE [KBDTYPE]       transcript of a uchr file (tools/uchr.py) through Apple's UCKeyTranslate
 *   kbprobe dump ID [KBDTYPE]         transcript of ID: one line per (state, modifiers, key) that produces text or a dead key
 * The transcript is the evidence our .keylayout files are compared with (tools/kl_eval.py).  Build on a Mac:
 *   clang -O1 -Wall kbprobe.c -framework Carbon -framework CoreFoundation -o kbprobe */
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void cstr(CFStringRef s, char *b, size_t n) { if (!s || !CFStringGetCString(s, b, n, kCFStringEncodingUTF8)) b[0] = 0; }

static void esc(const UniChar *u, UniCharCount n)
{
	/* U+hhhh list: unambiguous, no terminal or encoding trouble */
	for (UniCharCount i = 0; i < n; i++) printf("%sU+%04X", i ? " " : "", u[i]);
}

static TISInputSourceRef find(const char *id)
{
	CFStringRef k = CFStringCreateWithCString(NULL, id, kCFStringEncodingUTF8);
	const void *keys[1] = { kTISPropertyInputSourceID }, *vals[1] = { k };
	CFDictionaryRef f = CFDictionaryCreate(NULL, keys, vals, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	CFArrayRef l = TISCreateInputSourceList(f, true);
	TISInputSourceRef r = NULL;
	if (l && CFArrayGetCount(l)) r = (TISInputSourceRef)CFRetain(CFArrayGetValueAtIndex(l, 0));
	return r;
}

static int do_list(void)
{
	CFArrayRef l = TISCreateInputSourceList(NULL, true);
	for (CFIndex i = 0; l && i < CFArrayGetCount(l); i++) {
		TISInputSourceRef s = (TISInputSourceRef)CFArrayGetValueAtIndex(l, i);
		CFStringRef cat = TISGetInputSourceProperty(s, kTISPropertyInputSourceCategory);
		if (!cat || CFStringCompare(cat, kTISCategoryKeyboardInputSource, 0) != kCFCompareEqualTo) continue;
		char id[256], nm[256], ty[128]; CFDataRef d = TISGetInputSourceProperty(s, kTISPropertyUnicodeKeyLayoutData);
		cstr(TISGetInputSourceProperty(s, kTISPropertyInputSourceID), id, sizeof id);
		cstr(TISGetInputSourceProperty(s, kTISPropertyLocalizedName), nm, sizeof nm);
		cstr(TISGetInputSourceProperty(s, kTISPropertyInputSourceType), ty, sizeof ty);
		printf("%s\t%s\t%s\tuchr=%ld\n", id, nm, ty, d ? (long)CFDataGetLength(d) : -1L);
	}
	return 0;
}

static int dump_data(const char *id, CFDataRef d, int kbd);

static int do_dump(const char *id, int kbd)
{
	TISInputSourceRef s = find(id);
	if (!s) { fprintf(stderr, "no input source %s\n", id); return 1; }
	CFDataRef d = TISGetInputSourceProperty(s, kTISPropertyUnicodeKeyLayoutData);
	if (!d) { fprintf(stderr, "%s has no uchr\n", id); return 1; }
	return dump_data(id, d, kbd);
}

static int do_uchr(const char *path, int kbd)
{
	FILE *f = fopen(path, "rb");
	if (!f) { perror(path); return 1; }
	CFMutableDataRef d = CFDataCreateMutable(NULL, 0);
	UInt8 b[4096];
	for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) CFDataAppendBytes(d, b, n);
	fclose(f);
	return dump_data(path, d, kbd);
}

static int dump_data(const char *id, CFDataRef d, int kbd)
{
	const UCKeyboardLayout *kl = (const UCKeyboardLayout *)CFDataGetBytePtr(d);
	printf("# layout %s kbdtype %d uchr %ld bytes\n", id, kbd, (long)CFDataGetLength(d));
	/* states: 0 = no dead key; a dead state number is whatever Apple returns (stable inside one run) */
	static UInt32 seen[16384]; int nseen = 0; seen[nseen++] = 0;
	for (int si = 0; si < nseen; si++) {
		UInt32 st = seen[si];
		/* modifier states of the Carbon modifier byte: shift 2, caps 4, option 8, control 16, command 1 */
		for (int mod = 0; mod < 32; mod++) {
			if (si > 0 && (mod & ~2)) continue;   /* the follow-up of a dead key: plain and shift only */
			for (int key = 0; key < 128; key++) {
				UInt32 ds = st; UniChar out[8]; UniCharCount n = 0;
				OSStatus e = UCKeyTranslate(kl, key, kUCKeyActionDown, mod, kbd, 0, &ds, 8, &n, out);
				if (e) { printf("S%u M%02d K%03d error %d\n", (unsigned)st, mod, key, (int)e); continue; }
				if (n == 0 && ds != 0 && ds != st) {
					int k; for (k = 0; k < nseen; k++) if (seen[k] == ds) break;
					if (k == nseen && nseen < 16384) seen[nseen++] = ds;
					printf("S%u M%02d K%03d dead %u\n", (unsigned)st, mod, key, (unsigned)ds);
				} else if (n) {
					printf("S%u M%02d K%03d text ", (unsigned)st, mod, key); esc(out, n);
					if (ds) printf(" ds=%u", (unsigned)ds);   /* Apple leaves a non-zero state after some completed combinations: recorded as measured */
					printf("\n");
				}
			}
		}
	}
	return 0;
}

/* register a .keylayout file (or bundle) the way an installer does, so that the dump of it can be taken */
static int do_register(const char *path)
{
	CFStringRef p = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
	CFURLRef u = CFURLCreateWithFileSystemPath(NULL, p, kCFURLPOSIXPathStyle, false);
	OSStatus e = TISRegisterInputSource(u);
	printf("TISRegisterInputSource %s -> %d\n", path, (int)e);
	return e ? 1 : 0;
}

int main(int argc, char **argv)
{
	if (argc >= 3 && !strcmp(argv[1], "register")) return do_register(argv[2]);
	if (argc >= 2 && !strcmp(argv[1], "list")) return do_list();
	if (argc >= 3 && !strcmp(argv[1], "uchr")) return do_uchr(argv[2], argc > 3 ? atoi(argv[3]) : 40);
	if (argc >= 3 && !strcmp(argv[1], "dump")) return do_dump(argv[2], argc > 3 ? atoi(argv[3]) : 40);
	fprintf(stderr, "usage: kbprobe list | dump ID [KBDTYPE]\n");
	return 2;
}

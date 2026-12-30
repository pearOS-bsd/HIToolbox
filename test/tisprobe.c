// SPDX-License-Identifier: BSD-2-Clause
// tisprobe: what the Text Input Sources API answers.  The same source is built against Apple's Carbon (on a Mac) and against
// our HIToolbox; the two transcripts are compared (test/compare.sh).
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void str(CFTypeRef v, char *b, size_t n)
{
	b[0] = 0;
	if (!v) { snprintf(b, n, "(null)"); return; }
	CFTypeID t = CFGetTypeID(v);
	if (t == CFStringGetTypeID()) CFStringGetCString(v, b, n, kCFStringEncodingUTF8);
	else if (t == CFBooleanGetTypeID()) snprintf(b, n, "%s", CFBooleanGetValue(v) ? "true" : "false");
	else if (t == CFArrayGetTypeID()) {
		size_t o = 0;
		for (CFIndex i = 0; i < CFArrayGetCount(v) && o + 1 < n; i++) {
			char e[128]; str(CFArrayGetValueAtIndex(v, i), e, sizeof e);
			o += snprintf(b + o, n - o, "%s%s", i ? "," : "", e);
		}
	} else snprintf(b, n, "(other)");
}

// used by Apple's AppKit, not in the headers
extern const CFStringRef kTISPropertyKeyLayoutName, kTISPropertyKeyLayoutNumber, kTISPropertyInputSourceIsFromSystem, kTISPropertyScriptCode,
	kTISPropertyLocale, kTISPropertyIntendedLanguage;
extern TISInputSourceRef TISCopyInputSourceRefForInputSourceID(CFStringRef);

static void num(const char *n, CFTypeRef v)
{
	long x = 0;
	if (v && CFGetTypeID(v) == CFNumberGetTypeID()) { CFNumberGetValue(v, kCFNumberLongType, &x); printf(" %s=%ld", n, x); }
	else { char b[256]; str(v, b, sizeof b); printf(" %s=%s", n, b); }
}

static void show(const char *label, TISInputSourceRef s)
{
	if (!s) { printf("%s: (null)\n", label); return; }
	const struct { const char *n; CFStringRef k; } p[] = {
		{ "id", kTISPropertyInputSourceID }, { "category", kTISPropertyInputSourceCategory }, { "type", kTISPropertyInputSourceType },
		{ "bundle", kTISPropertyBundleID }, { "mode", kTISPropertyInputModeID }, { "name", kTISPropertyLocalizedName },
		{ "ascii", kTISPropertyInputSourceIsASCIICapable }, { "enableCapable", kTISPropertyInputSourceIsEnableCapable },
		{ "selectCapable", kTISPropertyInputSourceIsSelectCapable }, { "enabled", kTISPropertyInputSourceIsEnabled },
		{ "selected", kTISPropertyInputSourceIsSelected },
	};
	printf("%s:", label);
	for (size_t i = 0; i < sizeof p / sizeof p[0]; i++) {
		char b[1024]; str(TISGetInputSourceProperty(s, p[i].k), b, sizeof b);
		printf(" %s=%s", p[i].n, b);
	}
	CFArrayRef l = TISGetInputSourceProperty(s, kTISPropertyInputSourceLanguages);
	char b[2048] = "(null)";
	if (l) str(l, b, sizeof b);
	printf(" langs=%s", b);
	CFDataRef d = TISGetInputSourceProperty(s, kTISPropertyUnicodeKeyLayoutData);
	printf(" uchr=%s", d ? "data" : "(null)");
	num("layoutName", TISGetInputSourceProperty(s, kTISPropertyKeyLayoutName));
	num("layoutNumber", TISGetInputSourceProperty(s, kTISPropertyKeyLayoutNumber));
	num("fromSystem", TISGetInputSourceProperty(s, kTISPropertyInputSourceIsFromSystem));
	num("script", TISGetInputSourceProperty(s, kTISPropertyScriptCode));
	num("locale", TISGetInputSourceProperty(s, kTISPropertyLocale));
	num("intended", TISGetInputSourceProperty(s, kTISPropertyIntendedLanguage));
	printf("\n");
}

static TISInputSourceRef byID(const char *ident, Boolean all)
{
	CFStringRef v = CFStringCreateWithCString(NULL, ident, kCFStringEncodingUTF8);
	const void *k[] = { kTISPropertyInputSourceID }, *vals[] = { v };
	CFDictionaryRef f = CFDictionaryCreate(NULL, k, vals, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	CFArrayRef a = TISCreateInputSourceList(f, all);
	TISInputSourceRef s = a && CFArrayGetCount(a) ? (TISInputSourceRef)CFRetain(CFArrayGetValueAtIndex(a, 0)) : NULL;
	if (!a || !CFArrayGetCount(a)) printf("  list(%s,%d): %s\n", ident, all, a ? "empty" : "NULL");
	CFRelease(f); CFRelease(v); if (a) CFRelease(a);
	return s;
}

static const char *const ids[] = { "com.apple.keylayout.ABC", "com.apple.keylayout.US", "com.apple.keylayout.Romanian", "com.apple.keylayout.German" };
#define NIDS (sizeof ids / sizeof ids[0])
#define NIDS_ NIDS

// the preference file both sides keep (com.apple.HIToolbox), keyboard layout entries only
static void prefs(void)
{
	const CFStringRef keys[] = { CFSTR("AppleEnabledInputSources"), CFSTR("AppleSelectedInputSources"), CFSTR("AppleInputSourceHistory") };
	CFPreferencesAppSynchronize(CFSTR("com.apple.HIToolbox"));
	for (size_t i = 0; i < 3; i++) {
		char b[256]; str(keys[i], b, sizeof b); printf("  pref %s:", b);
		CFArrayRef a = CFPreferencesCopyAppValue(keys[i], CFSTR("com.apple.HIToolbox"));
		for (CFIndex j = 0; a && j < CFArrayGetCount(a); j++) {
			CFDictionaryRef d = CFArrayGetValueAtIndex(a, j);
			CFStringRef kind = CFDictionaryGetValue(d, CFSTR("InputSourceKind")), nm = CFDictionaryGetValue(d, CFSTR("KeyboardLayout Name"));
			CFNumberRef n = CFDictionaryGetValue(d, CFSTR("KeyboardLayout ID"));
			if (!kind || !CFEqual(kind, CFSTR("Keyboard Layout"))) continue;
			long v = 0; if (n) CFNumberGetValue(n, kCFNumberLongType, &v);
			str(nm, b, sizeof b); printf(" [%s %ld]", b, v);
		}
		printf("\n");
		if (a) CFRelease(a);
	}
	CFStringRef c = CFPreferencesCopyAppValue(CFSTR("AppleCurrentKeyboardLayoutInputSourceID"), CFSTR("com.apple.HIToolbox"));
	char b[256]; str(c, b, sizeof b); printf("  pref current: %s\n", b); if (c) CFRelease(c);
}

static void ids_of(const char *label, CFArrayRef a)
{
	printf("%s:", label);
	for (CFIndex i = 0; a && i < CFArrayGetCount(a); i++) {
		TISInputSourceRef s = (TISInputSourceRef)CFArrayGetValueAtIndex(a, i);
		char b[256]; str(TISGetInputSourceProperty(s, kTISPropertyInputSourceID), b, sizeof b);
		for (size_t j = 0; j < NIDS_; j++) if (!strcmp(b, ids[j])) printf(" %s", b + strlen("com.apple.keylayout."));
	}
	printf("%s\n", a ? "" : " (NULL)");
	if (a) CFRelease(a);
}

static CFArrayRef one(CFStringRef key, CFTypeRef val, Boolean all)
{
	const void *k[] = { key }, *v[] = { val };
	CFDictionaryRef f = CFDictionaryCreate(NULL, k, v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	CFArrayRef a = TISCreateInputSourceList(f, all);
	CFRelease(f);
	return a;
}

static void lists(void)
{
	ids_of("  all", TISCreateInputSourceList(NULL, true));
	ids_of("  enabled", TISCreateInputSourceList(NULL, false));
	ids_of("  ascii", TISCreateASCIICapableInputSourceList());
	ids_of("  byLang ro", one(kTISPropertyInputSourceLanguages, CFSTR("ro"), true));
	ids_of("  byName German", one(kTISPropertyLocalizedName, CFSTR("German"), true));
	ids_of("  selectedTrue", one(kTISPropertyInputSourceIsSelected, kCFBooleanTrue, false));
	ids_of("  categoryKeyboard", one(kTISPropertyInputSourceCategory, kTISCategoryKeyboardInputSource, false));
	TISInputSourceRef s = TISCopyInputSourceForLanguage(CFSTR("ro")); show("  forLanguage ro", s); if (s) CFRelease(s);
	s = TISCopyInputSourceForLanguage(CFSTR("de")); show("  forLanguage de", s); if (s) CFRelease(s);
}

static void states(const char *when)
{
	printf("== %s\n", when);
	for (size_t i = 0; i < NIDS; i++) {
		TISInputSourceRef s = byID(ids[i], true);
		if (s) show("  src", s), CFRelease(s);
	}
	TISInputSourceRef c = TISCopyCurrentKeyboardInputSource(); show("  currentKeyboard", c); if (c) CFRelease(c);
	c = TISCopyCurrentKeyboardLayoutInputSource(); show("  currentLayout", c); if (c) CFRelease(c);
	c = TISCopyCurrentASCIICapableKeyboardLayoutInputSource(); show("  currentASCIILayout", c); if (c) CFRelease(c);
	prefs();
}

static void constants(void)
{
#define C(x) do { char b[256]; str(x, b, sizeof b); printf("const " #x "=%s\n", b); } while (0)
	C(kTISPropertyInputSourceCategory); C(kTISPropertyInputSourceType); C(kTISPropertyInputSourceIsASCIICapable);
	C(kTISPropertyInputSourceIsEnableCapable); C(kTISPropertyInputSourceIsSelectCapable); C(kTISPropertyInputSourceIsEnabled);
	C(kTISPropertyInputSourceIsSelected); C(kTISPropertyInputSourceID); C(kTISPropertyBundleID); C(kTISPropertyInputModeID);
	C(kTISPropertyLocalizedName); C(kTISPropertyInputSourceLanguages); C(kTISPropertyUnicodeKeyLayoutData); C(kTISPropertyIconRef);
	C(kTISPropertyIconImageURL); C(kTISCategoryKeyboardInputSource); C(kTISCategoryPaletteInputSource); C(kTISCategoryInkInputSource);
	C(kTISTypeKeyboardLayout); C(kTISTypeKeyboardInputMethodWithoutModes); C(kTISTypeKeyboardInputMethodModeEnabled);
	C(kTISTypeKeyboardInputMode); C(kTISTypeCharacterPalette); C(kTISTypeKeyboardViewer); C(kTISTypeInk);
	C(kTISNotifySelectedKeyboardInputSourceChanged); C(kTISNotifyEnabledKeyboardInputSourcesChanged);
#define X(x) do { extern const CFStringRef x; C(x); } while (0)
	X(kTISAppleCharacterPaletteInputSourceID);
	X(kTISAppleChineseHandwritingInputSourceID);
	X(kTISAppleEmojiDFRPaletteInputSourceID);
	X(kTISApplePressAndHoldInputSourceID);
	X(kTISNotifyEnabledNonKeyboardInputSourcesChanged);
	X(kTISNotifyHandwritingInputSourceChanged);
	X(kTISPropertyDataFileProperties);
	X(kTISPropertyDataFileWordList);
	X(kTISPropertyHandwritingLanguages);
	X(kTISPropertyHandwritingLocalizedNames);
	X(kTISPropertyIconImage);
	X(kTISPropertyInputSourceDoubleSpaceSubstitution);
	X(kTISPropertyInputSourceIsFromSystem);
	X(kTISPropertyInputSourceIsInvisible);
	X(kTISPropertyInputSourceParticipatesInTouchBar);
	X(kTISPropertyIntendedLanguage);
	X(kTISPropertyKeyLayoutName);
	X(kTISPropertyKeyLayoutNumber);
	X(kTISPropertyLocale);
	X(kTISPropertyScriptCode);
#undef X
#undef C
}

static int notes;
static void noted(CFNotificationCenterRef c, void *o, CFNotificationName n, const void *obj, CFDictionaryRef i)
{
	char b[256]; CFStringGetCString(n, b, sizeof b, kCFStringEncodingUTF8);
	printf("  notification %s\n", b); notes++;
}

static void pump(void) { CFRunLoopRunInMode(kCFRunLoopDefaultMode, 1.5, false); }

static void act(const char *what, OSStatus (*f)(TISInputSourceRef), const char *ident)
{
	TISInputSourceRef s = byID(ident, true);
	if (!s) return;
	OSStatus e = f(s);
	pump();
	printf("%s %s -> %d\n", what, ident, (int)e);
	CFRelease(s);
}

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	constants();
	// the type name is Apple's CF class name
	CFStringRef tn = CFCopyTypeIDDescription(TISInputSourceGetTypeID());
	char b[128]; str(tn, b, sizeof b); printf("typeName=%s\n", b); CFRelease(tn);
	CFNotificationCenterRef nc = CFNotificationCenterGetDistributedCenter();
	CFNotificationCenterAddObserver(nc, &notes, noted, kTISNotifySelectedKeyboardInputSourceChanged, NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
	CFNotificationCenterAddObserver(nc, &notes, noted, kTISNotifyEnabledKeyboardInputSourcesChanged, NULL, CFNotificationSuspensionBehaviorDeliverImmediately);

	states("start");
	printf("== filters\n");
	TISInputSourceRef s = byID("org.pearos.nothing", true); if (s) show("  unexpected", s), CFRelease(s);
	s = byID("com.apple.keylayout.German", false); if (s) show("  German not enabled", s), CFRelease(s);
	const void *k[] = { kTISPropertyInputSourceType }, *v[] = { kTISTypeKeyboardLayout };
	CFDictionaryRef f = CFDictionaryCreate(NULL, k, v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	CFArrayRef a = TISCreateInputSourceList(f, false);
	for (CFIndex i = 0; a && i < CFArrayGetCount(a); i++) show("  enabledLayout", (TISInputSourceRef)CFArrayGetValueAtIndex(a, i));
	if (a) CFRelease(a);
	s = TISCopyInputSourceForLanguage(CFSTR("ro")); show("  forLanguage ro", s); if (s) CFRelease(s);
	s = TISCopyInputSourceForLanguage(CFSTR("en")); show("  forLanguage en", s); if (s) CFRelease(s);
	s = TISCopyInputSourceForLanguage(CFSTR("zz")); show("  forLanguage zz", s); if (s) CFRelease(s);

	for (size_t i = 0; i < NIDS; i++) {
		CFStringRef v = CFStringCreateWithCString(NULL, ids[i], kCFStringEncodingUTF8);
		s = TISCopyInputSourceRefForInputSourceID(v); show("  forID", s); if (s) CFRelease(s); CFRelease(v);
	}
	printf("  forID nothing: %s\n", TISCopyInputSourceRefForInputSourceID(CFSTR("org.pearos.nothing")) ? "found" : "(null)");
	printf("== changes\n");
	act("select(not enabled)", TISSelectInputSource, ids[2]);
	states("after select of a disabled source");
	act("disable(not enabled)", TISDisableInputSource, ids[2]);
	act("enable", TISEnableInputSource, ids[2]);
	states("after enable");
	act("enable again", TISEnableInputSource, ids[2]);
	act("deselect(not selected)", TISDeselectInputSource, ids[2]);
	act("select", TISSelectInputSource, ids[2]);
	states("after select");
	act("select again", TISSelectInputSource, ids[2]);
	act("deselect(selected)", TISDeselectInputSource, ids[2]);
	states("after deselect");
	act("disable(selected)", TISDisableInputSource, ids[2]);
	states("after disable");
	printf("== several layouts\n");
	act("enable", TISEnableInputSource, ids[3]);
	act("enable", TISEnableInputSource, ids[0]);
	act("enable", TISEnableInputSource, ids[2]);
	states("four enabled");
	lists();
	act("select", TISSelectInputSource, ids[3]);
	states("German selected");
	act("select", TISSelectInputSource, ids[2]);
	states("Romanian selected");
	act("select", TISSelectInputSource, ids[3]);
	states("German again");
	act("disable", TISDisableInputSource, ids[3]);
	states("selected one disabled");
	act("disable", TISDisableInputSource, ids[0]);
	act("disable", TISDisableInputSource, ids[2]);
	act("disable(last layout)", TISDisableInputSource, ids[1]);
	states("end");
	return 0;
}

// SPDX-License-Identifier: BSD-2-Clause
// Text Input Sources (TIS) of HIToolbox: keyboard layouts only.
//
// Behaviour measured on macOS 26.7.2 (test/apple/tisprobe-vm.txt, recorded by test/tisprobe.c) and read from the decompiled
// TISCreateInputSourceList / TISCopyInputSourceForLanguage (docs/TIS.md).  The same preference file as the Mac's
// (com.apple.HIToolbox) with the same entries, and the same distributed notifications.
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include "TISInternal.h"

#define PREFS CFSTR("com.apple.HIToolbox")

// ---- the constants, with the values of Apple's ----
#define K(name, value) const CFStringRef name = CFSTR(value)
K(kTISPropertyInputSourceCategory, "TISPropertyInputSourceCategory");
K(kTISPropertyInputSourceType, "TISPropertyInputSourceType");
K(kTISPropertyInputSourceIsASCIICapable, "TISPropertyInputSourceIsASCIICapable");
K(kTISPropertyInputSourceIsEnableCapable, "TISPropertyInputSourceIsEnableCapable");
K(kTISPropertyInputSourceIsSelectCapable, "TISPropertyInputSourceIsSelectCapable");
K(kTISPropertyInputSourceIsEnabled, "TSMInputSourcePropertyIsEnabled");
K(kTISPropertyInputSourceIsSelected, "TSMInputSourcePropertyIsSelected");
K(kTISPropertyInputSourceIsFromSystem, "TISPropertyInputSourceIsFromSystem");
K(kTISPropertyInputSourceIsInvisible, "TSMInputSourcePropertyIsInvisible");
K(kTISPropertyInputSourceID, "TISPropertyInputSourceID");
K(kTISPropertyBundleID, "TSMInputSourcePropertyBundleID");
K(kTISPropertyInputModeID, "TSMInputSourcePropertyInputMode");
K(kTISPropertyLocalizedName, "TSMInputSourcePropertyLocalizedName");
K(kTISPropertyInputSourceLanguages, "TISPropertyInputSourceLanguages");
K(kTISPropertyUnicodeKeyLayoutData, "TISPropertyUnicodeKeyLayoutData");
K(kTISPropertyIconRef, "TISPropertyIconRef");
K(kTISPropertyIconImageURL, "TISPropertyIconImageURL");
K(kTISPropertyIconImage, "TSMInputSourcePropertyIconImage");
K(kTISPropertyKeyLayoutName, "TISPropertyKeyLayoutName");
K(kTISPropertyKeyLayoutNumber, "TISPropertyKeyLayoutNumber");
K(kTISPropertyScriptCode, "TSMInputSourcePropertyScriptCode");
K(kTISPropertyLocale, "TSMInputSourcePropertyISOLanguage");
K(kTISPropertyIntendedLanguage, "TISPropertyIntendedLanguage");
K(kTISPropertyDataFileProperties, "TISPropertyDataFileProperties");
K(kTISPropertyDataFileWordList, "TISPropertyDataFileWordList");
K(kTISPropertyHandwritingLanguages, "TISPropertyHandwritingLanguages");
K(kTISPropertyHandwritingLocalizedNames, "TISPropertyHandwritingLocalizedNames");
K(kTISPropertyInputSourceDoubleSpaceSubstitution, "TISPropertyInputSourceDoubleSpaceSubstitution");
K(kTISPropertyInputSourceParticipatesInTouchBar, "TISPropertyInputSourceParticipatesInTouchBar");
K(kTISCategoryKeyboardInputSource, "TISCategoryKeyboardInputSource");
K(kTISCategoryPaletteInputSource, "TISCategoryPaletteInputSource");
K(kTISCategoryInkInputSource, "TISCategoryInkInputSource");
K(kTISTypeKeyboardLayout, "TISTypeKeyboardLayout");
K(kTISTypeKeyboardInputMethodWithoutModes, "TISTypeKeyboardInputMethodWithoutModes");
K(kTISTypeKeyboardInputMethodModeEnabled, "TISTypeKeyboardInputMethodModeEnabled");
K(kTISTypeKeyboardInputMode, "TISTypeKeyboardInputMode");
K(kTISTypeCharacterPalette, "TISTypeCharacterPalette");
K(kTISTypeKeyboardViewer, "TISTypeKeyboardViewer");
K(kTISTypeInk, "TISTypeInk");
K(kTISAppleCharacterPaletteInputSourceID, "com.apple.CharacterPaletteIM");
K(kTISAppleChineseHandwritingInputSourceID, "com.apple.inputmethod.ChineseHandwriting");
K(kTISAppleEmojiDFRPaletteInputSourceID, "com.apple.inputmethod.EmojiFunctionRowItem");
K(kTISApplePressAndHoldInputSourceID, "com.apple.PressAndHold");
K(kTISNotifySelectedKeyboardInputSourceChanged, "com.apple.Carbon.TISNotifySelectedKeyboardInputSourceChanged");
K(kTISNotifyEnabledKeyboardInputSourcesChanged, "com.apple.Carbon.TISNotifyEnabledKeyboardInputSourcesChanged");
K(kTISNotifyEnabledNonKeyboardInputSourcesChanged, "com.apple.Carbon.TISNotifyEnabledNonKeyboardInputSourcesChanged");
K(kTISNotifyHandwritingInputSourceChanged, "com.apple.Carbon.TISNotifyHandwritingInputSourceChanged");

// ---- the CF class (the name is Apple's) ----
struct __TISInputSource {
	uintptr_t isa;
	uint64_t info;
	CFDictionaryRef layout;		// the entry of Layouts.plist
	CFDataRef uchr;			// read on first use
};

static CFTypeID typeID;
static CFArrayRef layouts;	// Layouts.plist, in the order TIS lists them
static char resources[PATH_MAX];

static void finalize(CFTypeRef cf)
{
	TISInputSourceRef s = (TISInputSourceRef)cf;
	if (s->layout) CFRelease(s->layout);
	if (s->uchr) CFRelease(s->uchr);
}

static Boolean equal(CFTypeRef a, CFTypeRef b)
{
	return CFEqual(((TISInputSourceRef)a)->layout, ((TISInputSourceRef)b)->layout);
}

static CFHashCode hash(CFTypeRef cf)
{
	return CFHash(CFDictionaryGetValue(((TISInputSourceRef)cf)->layout, CFSTR("ID")));
}

static const CFRuntimeClass sourceClass = { .className = "TSMInputSource", .finalize = finalize, .equal = equal, .hash = hash };

static CFDataRef readFile(const char *name)
{
	char path[PATH_MAX];
	snprintf(path, sizeof path, "%s/%s", resources, name);
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	CFMutableDataRef d = CFDataCreateMutable(NULL, 0);
	UInt8 b[4096];
	for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) CFDataAppendBytes(d, b, n);
	fclose(f);
	return d;
}

static void setup(void)
{
	typeID = _CFRuntimeRegisterClass(&sourceClass);
	Dl_info di;
	if (dladdr((const void *)setup, &di) && di.dli_fname) {
		strlcpy(resources, di.dli_fname, sizeof resources);
		char *slash = strrchr(resources, '/');
		if (slash) *slash = 0;
		strlcat(resources, "/Resources", sizeof resources);
	}
	CFDataRef d = readFile("Layouts.plist");
	if (d) {
		CFPropertyListRef p = CFPropertyListCreateWithData(NULL, d, kCFPropertyListImmutable, NULL, NULL);
		if (p && CFGetTypeID(p) == CFArrayGetTypeID()) layouts = p;
		else if (p) CFRelease(p);
		CFRelease(d);
	}
	if (!layouts) layouts = CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
}

static void init(void)
{
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	pthread_once(&once, setup);
}

CFTypeID TISInputSourceGetTypeID(void) { init(); return typeID; }

static TISInputSourceRef create(CFDictionaryRef layout)
{
	TISInputSourceRef s = (TISInputSourceRef)_CFRuntimeCreateInstance(NULL, typeID,
		sizeof(struct __TISInputSource) - 2 * sizeof(uint64_t), NULL);
	if (!s) return NULL;
	s->layout = CFRetain(layout);
	s->uchr = NULL;
	return s;
}

static CFTypeRef value(CFDictionaryRef layout, CFStringRef key) { return CFDictionaryGetValue(layout, key); }

// ---- the preference file ----
static CFArrayRef copyEntries(CFStringRef key)
{
	CFPropertyListRef v = CFPreferencesCopyAppValue(key, PREFS);
	if (v && CFGetTypeID(v) != CFArrayGetTypeID()) { CFRelease(v); v = NULL; }
	return v;
}

// does the preference entry name this layout?
static Boolean entryIs(CFTypeRef e, CFDictionaryRef layout)
{
	if (CFGetTypeID(e) != CFDictionaryGetTypeID()) return false;
	CFTypeRef kind = CFDictionaryGetValue(e, CFSTR("InputSourceKind"));
	CFTypeRef n = CFDictionaryGetValue(e, CFSTR("KeyboardLayout ID"));
	CFTypeRef name = CFDictionaryGetValue(e, CFSTR("KeyboardLayout Name"));
	if (!kind || !CFEqual(kind, CFSTR("Keyboard Layout"))) return false;
	if (name) return CFEqual(name, value(layout, CFSTR("LayoutName")));
	return n && CFEqual(n, value(layout, CFSTR("LayoutNumber")));
}

static CFDictionaryRef layoutOfEntry(CFTypeRef e)
{
	for (CFIndex i = 0; i < CFArrayGetCount(layouts); i++) {
		CFDictionaryRef l = CFArrayGetValueAtIndex(layouts, i);
		if (entryIs(e, l)) return l;
	}
	return NULL;
}

static CFDictionaryRef layoutWithID(CFStringRef ident)
{
	for (CFIndex i = 0; i < CFArrayGetCount(layouts); i++) {
		CFDictionaryRef l = CFArrayGetValueAtIndex(layouts, i);
		if (CFEqual(value(l, CFSTR("ID")), ident)) return l;
	}
	return NULL;
}

static CFIndex indexOfEntry(CFArrayRef a, CFDictionaryRef layout)
{
	for (CFIndex i = 0; a && i < CFArrayGetCount(a); i++)
		if (entryIs(CFArrayGetValueAtIndex(a, i), layout)) return i;
	return kCFNotFound;
}

static CFDictionaryRef makeEntry(CFDictionaryRef layout)
{
	const void *k[] = { CFSTR("InputSourceKind"), CFSTR("KeyboardLayout ID"), CFSTR("KeyboardLayout Name") };
	const void *v[] = { CFSTR("Keyboard Layout"), value(layout, CFSTR("LayoutNumber")), value(layout, CFSTR("LayoutName")) };
	return CFDictionaryCreate(NULL, k, v, 3, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
}

// the enabled list; a user without one has U.S. (the first layout)
static CFMutableArrayRef copyEnabled(void)
{
	CFArrayRef a = copyEntries(CFSTR("AppleEnabledInputSources"));
	CFMutableArrayRef m = a ? CFArrayCreateMutableCopy(NULL, 0, a) : CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	if (a) CFRelease(a);
	for (CFIndex i = 0; i < CFArrayGetCount(m); i++)
		if (layoutOfEntry(CFArrayGetValueAtIndex(m, i))) return m;
	if (CFArrayGetCount(layouts)) {
		CFDictionaryRef e = makeEntry(CFArrayGetValueAtIndex(layouts, 0));
		CFArrayAppendValue(m, e);
		CFRelease(e);
	}
	return m;
}

static Boolean isEnabled(CFDictionaryRef layout)
{
	CFMutableArrayRef a = copyEnabled();
	Boolean r = indexOfEntry(a, layout) != kCFNotFound;
	CFRelease(a);
	return r;
}

static CFDictionaryRef currentLayout(void)
{
	CFDictionaryRef found = NULL;
	CFArrayRef sel = copyEntries(CFSTR("AppleSelectedInputSources"));
	for (CFIndex i = 0; sel && !found && i < CFArrayGetCount(sel); i++) {
		CFDictionaryRef l = layoutOfEntry(CFArrayGetValueAtIndex(sel, i));
		if (l && isEnabled(l)) found = l;
	}
	if (sel) CFRelease(sel);
	if (!found) {
		CFMutableArrayRef en = copyEnabled();
		for (CFIndex i = 0; !found && i < CFArrayGetCount(en); i++) found = layoutOfEntry(CFArrayGetValueAtIndex(en, i));
		CFRelease(en);
	}
	return found;
}

static void synchronize(void) { init(); CFPreferencesAppSynchronize(PREFS); }

static void save(CFStringRef key, CFPropertyListRef v) { CFPreferencesSetAppValue(key, v, PREFS); }

static void changed(CFStringRef notification)
{
	CFDateRef now = CFDateCreate(NULL, CFAbsoluteTimeGetCurrent());
	save(CFSTR("AppleInputSourceUpdateTime"), now);
	CFRelease(now);
	CFPreferencesAppSynchronize(PREFS);
	CFNotificationCenterPostNotification(CFNotificationCenterGetDistributedCenter(), notification, NULL, NULL, true);
}

// ---- properties ----
void *TISGetInputSourceProperty(TISInputSourceRef s, CFStringRef key)
{
	if (!s || !key) return NULL;
	synchronize();
	CFDictionaryRef l = s->layout;
	CFTypeRef r = NULL;
	if (CFEqual(key, kTISPropertyInputSourceID)) r = value(l, CFSTR("ID"));
	else if (CFEqual(key, kTISPropertyLocalizedName)) r = value(l, CFSTR("Name"));
	else if (CFEqual(key, kTISPropertyInputSourceCategory)) r = kTISCategoryKeyboardInputSource;
	else if (CFEqual(key, kTISPropertyInputSourceType)) r = kTISTypeKeyboardLayout;
	else if (CFEqual(key, kTISPropertyBundleID)) r = CFSTR("com.apple.keyboardlayout.all");
	else if (CFEqual(key, kTISPropertyKeyLayoutName)) r = value(l, CFSTR("LayoutName"));
	else if (CFEqual(key, kTISPropertyKeyLayoutNumber)) r = value(l, CFSTR("LayoutNumber"));
	else if (CFEqual(key, kTISPropertyScriptCode)) r = value(l, CFSTR("Script"));
	else if (CFEqual(key, kTISPropertyLocale)) r = value(l, CFSTR("Locale"));
	else if (CFEqual(key, kTISPropertyIntendedLanguage)) r = value(l, CFSTR("Intended"));
	else if (CFEqual(key, kTISPropertyInputSourceLanguages)) r = value(l, CFSTR("Languages"));
	else if (CFEqual(key, kTISPropertyInputSourceIsASCIICapable)) r = value(l, CFSTR("ASCII"));
	else if (CFEqual(key, kTISPropertyInputSourceIsEnableCapable)) r = kCFBooleanTrue;
	else if (CFEqual(key, kTISPropertyInputSourceIsSelectCapable)) r = kCFBooleanTrue;
	else if (CFEqual(key, kTISPropertyInputSourceIsFromSystem)) r = kCFBooleanTrue;
	else if (CFEqual(key, kTISPropertyInputSourceIsEnabled)) r = isEnabled(l) ? kCFBooleanTrue : kCFBooleanFalse;
	else if (CFEqual(key, kTISPropertyInputSourceIsSelected)) {
		CFDictionaryRef c = currentLayout();
		r = c && CFEqual(c, l) ? kCFBooleanTrue : kCFBooleanFalse;
	} else if (CFEqual(key, kTISPropertyUnicodeKeyLayoutData)) {
		if (!s->uchr) {
			char name[256];
			if (CFStringGetCString(value(l, CFSTR("File")), name, sizeof name, kCFStringEncodingUTF8)) s->uchr = readFile(name);
		}
		r = s->uchr;
	}
	return (void *)r;
}

// ---- lists ----
// keys Apple's TISCreateInputSourceList takes out of the filter before comparing
static Boolean ignoredInFilter(CFStringRef k)
{
	const CFStringRef ignored[] = { kTISPropertyInputSourceLanguages, kTISPropertyUnicodeKeyLayoutData, kTISPropertyIconRef,
		kTISPropertyIconImageURL, CFSTR("TISPropertyIconFamilyOrURL"), kTISPropertyDataFileProperties, kTISPropertyDataFileWordList,
		CFSTR("TISIterationPropertyPreferredInputSourceLocalePart"), CFSTR("TSMInputSourcePropertyLocalePartsForPreferred"),
		kTISPropertyHandwritingLanguages, CFSTR("TISPropertyHandwritingLocalizedNames") };
	for (size_t i = 0; i < sizeof ignored / sizeof ignored[0]; i++)
		if (CFEqual(k, ignored[i])) return true;
	return false;
}

static Boolean matches(TISInputSourceRef s, CFDictionaryRef filter)
{
	if (!filter) return true;
	CFIndex n = CFDictionaryGetCount(filter);
	const void *keys[n ? n : 1], *vals[n ? n : 1];
	CFDictionaryGetKeysAndValues(filter, keys, vals);
	for (CFIndex i = 0; i < n; i++) {
		if (ignoredInFilter(keys[i])) continue;
		CFTypeRef v = TISGetInputSourceProperty(s, keys[i]);
		if (!v || !CFEqual(v, vals[i])) return false;
	}
	return true;
}

static CFMutableArrayRef createSources(CFDictionaryRef filter, Boolean all)
{
	synchronize();
	CFMutableArrayRef r = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	for (CFIndex i = 0; i < CFArrayGetCount(layouts); i++) {
		CFDictionaryRef l = CFArrayGetValueAtIndex(layouts, i);
		if (!all && !isEnabled(l)) continue;
		TISInputSourceRef s = create(l);
		if (s && matches(s, filter)) CFArrayAppendValue(r, s);
		if (s) CFRelease(s);
	}
	return r;
}

CFArrayRef TISCreateInputSourceList(CFDictionaryRef properties, Boolean includeAllInstalled)
{
	CFMutableArrayRef r = createSources(properties, includeAllInstalled);
	if (CFArrayGetCount(r)) return r;
	CFRelease(r);
	return NULL;
}

CFArrayRef TISCreateASCIICapableInputSourceList(void)
{
	const void *k[] = { kTISPropertyInputSourceIsASCIICapable }, *v[] = { kCFBooleanTrue };
	CFDictionaryRef f = CFDictionaryCreate(NULL, k, v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	CFMutableArrayRef r = createSources(f, false);
	CFRelease(f);
	return r;
}

TISInputSourceRef TISCopyInputSourceRefForInputSourceID(CFStringRef ident)
{
	init();
	CFDictionaryRef l = ident ? layoutWithID(ident) : NULL;
	return l ? create(l) : NULL;
}

TISInputSourceRef TISCopyCurrentKeyboardInputSource(void)
{
	synchronize();
	CFDictionaryRef l = currentLayout();
	return l ? create(l) : NULL;
}

TISInputSourceRef TISCopyCurrentKeyboardLayoutInputSource(void) { return TISCopyCurrentKeyboardInputSource(); }

// the current source if it types ASCII, else the most recently used one that does
static TISInputSourceRef copyCurrentASCII(void)
{
	synchronize();
	CFDictionaryRef l = currentLayout();
	if (l && value(l, CFSTR("ASCII")) == kCFBooleanTrue) return create(l);
	CFArrayRef h = copyEntries(CFSTR("AppleInputSourceHistory"));
	for (CFIndex i = 0; h && i < CFArrayGetCount(h); i++) {
		l = layoutOfEntry(CFArrayGetValueAtIndex(h, i));
		if (l && isEnabled(l) && value(l, CFSTR("ASCII")) == kCFBooleanTrue) { CFRelease(h); return create(l); }
	}
	if (h) CFRelease(h);
	CFArrayRef a = TISCreateASCIICapableInputSourceList();
	TISInputSourceRef r = CFArrayGetCount(a) ? (TISInputSourceRef)CFRetain(CFArrayGetValueAtIndex(a, 0)) : NULL;
	CFRelease(a);
	return r;
}

TISInputSourceRef TISCopyCurrentASCIICapableKeyboardInputSource(void) { return copyCurrentASCII(); }
TISInputSourceRef TISCopyCurrentASCIICapableKeyboardLayoutInputSource(void) { return copyCurrentASCII(); }

// Apple asks ICU whether a layout's exemplar characters cover the language's; here a layout covers the languages it lists.
// A code that is no language covers nothing to check (Apple: the first enabled layout); Japanese, Korean and Chinese get the
// first enabled keyboard source (Apple filters by the language key, which TISCreateInputSourceList ignores).
TISInputSourceRef TISCopyInputSourceForLanguage(CFStringRef language)
{
	synchronize();
	if (!language) return NULL;
	CFStringRef canon = CFLocaleCreateCanonicalLanguageIdentifierFromString(NULL, language);
	if (!canon) return NULL;
	CFArrayRef parts = CFStringCreateArrayBySeparatingStrings(NULL, canon, CFSTR("-"));
	CFStringRef code = CFArrayGetValueAtIndex(parts, 0);
	Boolean any = CFEqual(code, CFSTR("ja")) || CFEqual(code, CFSTR("ko")) || CFEqual(code, CFSTR("zh"));
	if (!any) {
		CFArrayRef iso = CFLocaleCopyISOLanguageCodes();
		any = !CFArrayContainsValue(iso, CFRangeMake(0, CFArrayGetCount(iso)), code);
		CFRelease(iso);
	}
	TISInputSourceRef r = NULL;
	CFArrayRef a = createSources(NULL, false);
	for (CFIndex i = 0; !r && i < CFArrayGetCount(a); i++) {
		TISInputSourceRef s = (TISInputSourceRef)CFArrayGetValueAtIndex(a, i);
		CFArrayRef langs = value(s->layout, CFSTR("Languages"));
		if (any || CFArrayContainsValue(langs, CFRangeMake(0, CFArrayGetCount(langs)), code)) r = (TISInputSourceRef)CFRetain(s);
	}
	CFRelease(a); CFRelease(parts); CFRelease(canon);
	return r;
}

// ---- changes ----
static void select_(CFDictionaryRef l)
{
	CFDictionaryRef entry = makeEntry(l);
	// selected: what is not a keyboard layout stays
	CFArrayRef old = copyEntries(CFSTR("AppleSelectedInputSources"));
	CFMutableArrayRef sel = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	for (CFIndex i = 0; old && i < CFArrayGetCount(old); i++) {
		CFTypeRef e = CFArrayGetValueAtIndex(old, i);
		if (!layoutOfEntry(e)) CFArrayAppendValue(sel, e);
	}
	CFArrayAppendValue(sel, entry);
	if (old) CFRelease(old);
	// history: the new one, then the older ones; disabled layouts drop out here
	CFArrayRef hist = copyEntries(CFSTR("AppleInputSourceHistory"));
	CFMutableArrayRef h = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	CFArrayAppendValue(h, entry);
	for (CFIndex i = 0; hist && i < CFArrayGetCount(hist); i++) {
		CFDictionaryRef o = layoutOfEntry(CFArrayGetValueAtIndex(hist, i));
		if (o && isEnabled(o) && indexOfEntry(h, o) == kCFNotFound) CFArrayAppendValue(h, CFArrayGetValueAtIndex(hist, i));
	}
	if (hist) CFRelease(hist);
	CFMutableArrayRef en = copyEnabled();
	save(CFSTR("AppleEnabledInputSources"), en);
	save(CFSTR("AppleSelectedInputSources"), sel);
	save(CFSTR("AppleInputSourceHistory"), h);
	save(CFSTR("AppleCurrentKeyboardLayoutInputSourceID"), value(l, CFSTR("ID")));
	CFRelease(en); CFRelease(sel); CFRelease(h); CFRelease(entry);
	changed(kTISNotifySelectedKeyboardInputSourceChanged);
}

OSStatus TISSelectInputSource(TISInputSourceRef s)
{
	if (!s) return paramErr;
	synchronize();
	if (!isEnabled(s->layout)) return paramErr;
	CFDictionaryRef c = currentLayout();
	if (!c || !CFEqual(c, s->layout)) select_(s->layout);
	return noErr;
}

// a keyboard layout cannot be deselected (another one is selected instead)
OSStatus TISDeselectInputSource(TISInputSourceRef s) { (void)s; return paramErr; }

OSStatus TISEnableInputSource(TISInputSourceRef s)
{
	if (!s) return paramErr;
	synchronize();
	if (isEnabled(s->layout)) return noErr;
	CFMutableArrayRef en = copyEnabled();
	CFDictionaryRef e = makeEntry(s->layout);
	CFArrayAppendValue(en, e);
	save(CFSTR("AppleEnabledInputSources"), en);
	CFRelease(e); CFRelease(en);
	changed(kTISNotifyEnabledKeyboardInputSourcesChanged);
	return noErr;
}

OSStatus TISDisableInputSource(TISInputSourceRef s)
{
	if (!s) return paramErr;
	synchronize();
	CFDictionaryRef l = s->layout;
	CFMutableArrayRef en = copyEnabled();
	CFIndex at = indexOfEntry(en, l), count = 0;
	for (CFIndex i = 0; i < CFArrayGetCount(en); i++)
		if (layoutOfEntry(CFArrayGetValueAtIndex(en, i))) count++;
	// the last layout stays
	if (at == kCFNotFound || count < 2) { CFRelease(en); return noErr; }
	CFDictionaryRef c = currentLayout();
	if (c && CFEqual(c, l)) {
		CFDictionaryRef next = NULL;
		CFArrayRef h = copyEntries(CFSTR("AppleInputSourceHistory"));
		for (CFIndex i = 0; h && !next && i < CFArrayGetCount(h); i++) {
			CFDictionaryRef o = layoutOfEntry(CFArrayGetValueAtIndex(h, i));
			if (o && !CFEqual(o, l) && isEnabled(o)) next = o;
		}
		if (h) CFRelease(h);
		for (CFIndex i = 0; !next && i < CFArrayGetCount(en); i++) {
			CFDictionaryRef o = layoutOfEntry(CFArrayGetValueAtIndex(en, i));
			if (o && !CFEqual(o, l)) next = o;
		}
		select_(next);
	}
	CFArrayRemoveValueAtIndex(en, at);
	save(CFSTR("AppleEnabledInputSources"), en);
	CFRelease(en);
	changed(kTISNotifyEnabledKeyboardInputSourcesChanged);
	return noErr;
}

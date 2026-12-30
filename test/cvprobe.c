// SPDX-License-Identifier: BSD-2-Clause
// cvprobe: CGEvent <-> EventRef conversion and menu key equivalents.  Built against Apple's Carbon on a Mac and against our
// HIToolbox; the two transcripts are compared (test/run.sh).  "cvprobe -" posts nothing and needs no permissions.
#include <Carbon/Carbon.h>
#include <ApplicationServices/ApplicationServices.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "../src/menus/menudecls.h"
#include "params.h"

extern UInt32 GetEventAttributes(EventRef);
extern Boolean _HIMenuIsCarbonMenuKeyEvent(EventRef);
extern Boolean ConvertEventRefToEventRecord(EventRef, EventRecord *);

#define P(...) printf(__VA_ARGS__)
#define ST(x) P("  %s -> %d\n", #x, (int)(x))

static void four(unsigned v, char *out)
{
	for (int i = 0; i < 4; i++) { unsigned char c = v >> (24 - 8 * i); out[i] = c >= 32 && c < 127 ? c : '?'; }
	out[4] = 0;
}

static void event(EventRef e)
{
	char a[5], b[5];
	four(GetEventClass(e), a);
	P("  event class '%s' kind %u attributes %#x time %.3f\n", a, (unsigned)GetEventKind(e), (unsigned)GetEventAttributes(e), GetEventTime(e));
	for (unsigned i = 0; i < sizeof paramNames / sizeof *paramNames; i++) {
		unsigned char buf[256];
		EventParamType type = 0;
		ByteCount size = 0;
		memset(buf, 0, sizeof buf);
		if (GetEventParameter(e, paramNames[i], typeWildCard, &type, 0, &size, NULL) != noErr)
			continue;
		if (size && GetEventParameter(e, paramNames[i], type, NULL, size < sizeof buf ? size : sizeof buf, NULL, buf) != noErr)
			continue;
		four(paramNames[i], a); four(type, b);
		P("    '%s' type '%s' size %lu", a, b, (unsigned long)size);
		/* references and pointers differ from run to run */
		if (type == 'wind' || type == 'evrf' || type == 'menu' || type == 'cntl' || type == 'cgev' || type == 'cgrf') {
			void *p = *(void **)buf;
			P(" %s\n", p ? "(pointer)" : "(null)");
			continue;
		}
		P(" =");
		for (ByteCount k = 0; k < size && k < 32; k++)
			P(" %02x", buf[k]);
		P("\n");
	}
}

static void record(EventRef e)
{
	EventRecord r;
	memset(&r, 0x5a, sizeof r);
	Boolean ok = ConvertEventRefToEventRecord(e, &r);
	/* "where" of a key event is the pointer position at this moment */
	P("  record %d what %d message %#lx when %u", ok, r.what, (unsigned long)r.message, (unsigned)r.when);
	if (r.what >= mouseDown && r.what <= mouseUp)
		P(" where %d,%d", r.where.h, r.where.v);
	P(" modifiers %#x\n", r.modifiers);
}

static void convert(const char *what, CGEventRef cg, EventAttributes attrs)
{
	EventRef e = NULL;
	OSStatus s = CreateEventWithCGEvent(NULL, cg, attrs, &e);
	P("%s\n  CreateEventWithCGEvent -> %d %s\n", what, (int)s, e ? "event" : "NULL");
	if (!e) return;
	event(e);
	record(e);
	CGEventRef back = CopyEventCGEvent(e);
	P("  CopyEventCGEvent %s", back ? (back == cg ? "the same event" : "another event") : "NULL");
	if (back) {
		P(" type %u flags %#llx retain %ld", (unsigned)CGEventGetType(back), (unsigned long long)CGEventGetFlags(back), CFGetRetainCount(back));
		CFRelease(back);
	}
	P("\n");
	EventRef copy = CopyEvent(e);
	if (copy) {
		back = CopyEventCGEvent(copy);
		P("  copy has CGEvent: %s\n", back ? (back == cg ? "the same event" : "another event") : "NULL");
		if (back) CFRelease(back);
		ReleaseEvent(copy);
	}
	ReleaseEvent(e);
}

static CGEventRef stamped(CGEventRef cg, CGEventFlags flags)
{
	CGEventSetFlags(cg, flags);
	CGEventSetTimestamp(cg, 5000000000ULL);
	CGEventSetIntegerValueField(cg, kCGKeyboardEventKeyboardType, 40);
	return cg;
}

static CGEventRef keyEvent(CGKeyCode code, bool down, CGEventFlags flags)
{
	CGEventRef cg = stamped(CGEventCreateKeyboardEvent(NULL, code, down), flags);
	CGEventSetLocation(cg, CGPointMake(100, 200));
	return cg;
}

static void keys(void)
{
	static const struct { const char *name; CGKeyCode code; bool down; CGEventFlags flags; } k[] = {
		{ "key a down", 0, true, 0 },
		{ "key a up", 0, false, 0 },
		{ "shift", 0, true, kCGEventFlagMaskShift | 0x2 },
		{ "right shift", 0, true, kCGEventFlagMaskShift | 0x4 },
		{ "control", 0, true, kCGEventFlagMaskControl | 0x1 },
		{ "right control", 0, true, kCGEventFlagMaskControl | 0x2000 },
		{ "option", 0, true, kCGEventFlagMaskAlternate | 0x20 },
		{ "right option", 0, true, kCGEventFlagMaskAlternate | 0x40 },
		{ "command", 0, true, kCGEventFlagMaskCommand | 0x8 },
		{ "right command", 0, true, kCGEventFlagMaskCommand | 0x10 },
		{ "caps lock", 0, true, kCGEventFlagMaskAlphaShift },
		{ "fn", 0, true, kCGEventFlagMaskSecondaryFn },
		{ "keypad", 0x53, true, kCGEventFlagMaskNumericPad },
		{ "help", 0x72, true, kCGEventFlagMaskHelp },
		{ "non coalesced", 0, true, 0x100 },
		{ "return", 0x24, true, 0 },
		{ "left arrow", 0x7b, true, kCGEventFlagMaskSecondaryFn | kCGEventFlagMaskNumericPad },
		{ "F5", 0x60, true, kCGEventFlagMaskSecondaryFn },
	};
	for (unsigned i = 0; i < sizeof k / sizeof *k; i++) {
		CGEventRef cg = keyEvent(k[i].code, k[i].down, k[i].flags);
		convert(k[i].name, cg, kEventAttributeNone);
		CFRelease(cg);
	}
	CGEventRef cg = keyEvent(0, true, 0);
	CGEventSetIntegerValueField(cg, kCGKeyboardEventAutorepeat, 1);
	convert("key repeat", cg, kEventAttributeUserEvent);
	UniChar u[3] = { 'x', 0x103, 0x219 };
	CGEventSetIntegerValueField(cg, kCGKeyboardEventAutorepeat, 0);
	CGEventKeyboardSetUnicodeString(cg, 3, u);
	convert("key with a string", cg, kEventAttributeNone);
	CGEventSetType(cg, kCGEventFlagsChanged);
	CGEventSetIntegerValueField(cg, kCGKeyboardEventKeycode, 0x38);
	CGEventSetFlags(cg, kCGEventFlagMaskShift);
	convert("flags changed", cg, kEventAttributeNone);
	CFRelease(cg);
}

static void mouse(void)
{
	static const struct { const char *name; CGEventType type; CGMouseButton button; } m[] = {
		{ "left down", kCGEventLeftMouseDown, kCGMouseButtonLeft },
		{ "left up", kCGEventLeftMouseUp, kCGMouseButtonLeft },
		{ "right down", kCGEventRightMouseDown, kCGMouseButtonRight },
		{ "other down", kCGEventOtherMouseDown, 2 },
		{ "moved", kCGEventMouseMoved, kCGMouseButtonLeft },
		{ "left dragged", kCGEventLeftMouseDragged, kCGMouseButtonLeft },
	};
	for (unsigned i = 0; i < sizeof m / sizeof *m; i++) {
		CGEventRef cg = stamped(CGEventCreateMouseEvent(NULL, m[i].type, CGPointMake(120.5, 240.25), m[i].button), kCGEventFlagMaskCommand);
		CGEventSetIntegerValueField(cg, kCGMouseEventClickState, 2);
		CGEventSetIntegerValueField(cg, kCGMouseEventDeltaX, 3);
		CGEventSetIntegerValueField(cg, kCGMouseEventDeltaY, -4);
		convert(m[i].name, cg, kEventAttributeNone);
		CFRelease(cg);
	}
	for (int unit = 0; unit < 2; unit++) {
		CGEventRef cg = stamped(CGEventCreateScrollWheelEvent(NULL, unit ? kCGScrollEventUnitLine : kCGScrollEventUnitPixel, 2, -3, 5), 0);
		CGEventSetLocation(cg, CGPointMake(120, 240));
		convert(unit ? "scroll by lines" : "scroll by pixels", cg, kEventAttributeNone);
		CFRelease(cg);
	}
}

static void others(void)
{
	CGEventRef cg = stamped(CGEventCreate(NULL), 0);
	CGEventSetLocation(cg, CGPointZero);
	convert("null event", cg, kEventAttributeNone);
	CFRelease(cg);
	EventRef e = NULL;
	ST(CreateEventWithCGEvent(NULL, NULL, 0, &e));
	P("  CopyEventCGEvent(NULL) %s\n", CopyEventCGEvent(NULL) ? "event" : "NULL");
	/* events made with CreateEvent */
	static const struct { const char *name; UInt32 cls, kind; } made[] = {
		{ "made key event", kEventClassKeyboard, kEventRawKeyDown },
		{ "made mouse event", kEventClassMouse, kEventMouseDown },
		{ "made command", kEventClassCommand, kEventCommandProcess },
		{ "made application event", kEventClassApplication, kEventAppActivated },
		{ "made other class", 'pear', 1 },
	};
	for (unsigned i = 0; i < sizeof made / sizeof *made; i++) {
		CreateEvent(NULL, made[i].cls, made[i].kind, 7.0, 0, &e);
		CGEventRef back = CopyEventCGEvent(e);
		P("%s\n  CopyEventCGEvent %s", made[i].name, back ? "event" : "NULL");
		if (back) {
			P(" type %u flags %#llx timestamp %llu", (unsigned)CGEventGetType(back), (unsigned long long)CGEventGetFlags(back), (unsigned long long)CGEventGetTimestamp(back));
			CFRelease(back);
		}
		P("\n");
		record(e);
		ReleaseEvent(e);
	}
}

/* ---- menu key equivalents ---- */

static void match(const char *what, MenuRef menu, EventRef e, UInt32 options)
{
	MenuRef found = NULL;
	MenuItemIndex item = 0;
	Boolean yes = IsMenuKeyEvent(menu, e, options, &found, &item);
	P("  %s options %u -> %d menu %d item %d\n", what, (unsigned)options, yes, found ? GetMenuID(found) : 0, item);
}

static EventRef typed(CGKeyCode code, CGEventFlags flags, int down)
{
	CGEventRef cg = keyEvent(code, down, flags);
	EventRef e = NULL;
	CreateEventWithCGEvent(NULL, cg, 0, &e);
	CFRelease(cg);
	return e;
}

static MenuRef menu(MenuID id, const char *const *titles, int n)
{
	MenuRef m = NULL;
	CreateNewMenu(id, 0, &m);
	for (int i = 0; i < n; i++) {
		CFStringRef s = CFStringCreateWithCString(NULL, titles[i], kCFStringEncodingUTF8);
		AppendMenuItemTextWithCFString(m, s, 0, 0, NULL);
		CFRelease(s);
	}
	return m;
}

static void menuKeys(void)
{
	static const char *const t[] = { "Open", "Save As", "Option", "Control", "Bare", "Return", "Disabled", "Sub", "Shifted", "Upper", "Digit", "Plus", "Arrow" };
	static const char *const u[] = { "Deep" };
	MenuRef m = menu(500, t, 13), sub = menu(501, u, 1);
	SetMenuItemCommandKey(m, 1, false, 'O');
	SetMenuItemCommandKey(m, 2, false, 'S'); SetMenuItemModifiers(m, 2, kMenuShiftModifier);
	SetMenuItemCommandKey(m, 3, false, 'P'); SetMenuItemModifiers(m, 3, kMenuOptionModifier);
	SetMenuItemCommandKey(m, 4, false, 'K'); SetMenuItemModifiers(m, 4, kMenuControlModifier | kMenuNoCommandModifier);
	SetMenuItemCommandKey(m, 5, false, 'b'); SetMenuItemModifiers(m, 5, kMenuNoCommandModifier);
	SetMenuItemCommandKey(m, 6, true, 0x24);
	SetMenuItemCommandKey(m, 7, false, 'D'); DisableMenuItem(m, 7);
	SetMenuItemHierarchicalMenu(m, 8, sub);
	SetMenuItemCommandKey(sub, 1, false, 'J');
	SetMenuItemCommandKey(m, 9, false, '{');
	SetMenuItemCommandKey(m, 10, false, 'e');
	SetMenuItemCommandKey(m, 11, false, '1');
	SetMenuItemCommandKey(m, 12, false, '+');
	SetMenuItemCommandKey(m, 13, true, 0x7b); SetMenuItemModifiers(m, 13, kMenuNoModifiers);
	const CGEventFlags cmd = kCGEventFlagMaskCommand | 0x8, shift = kCGEventFlagMaskShift | 0x2, opt = kCGEventFlagMaskAlternate | 0x20,
		ctl = kCGEventFlagMaskControl | 0x1, caps = kCGEventFlagMaskAlphaShift;
	static const struct { const char *name; CGKeyCode code; int which; } codes[] = {
		{ "o", 31, 0 }, { "s", 1, 0 }, { "p", 35, 0 }, { "k", 40, 0 }, { "b", 11, 0 }, { "return", 0x24, 0 }, { "d", 2, 0 }, { "j", 38, 0 },
		{ "[", 33, 0 }, { "e", 14, 0 }, { "1", 18, 0 }, { "=", 24, 0 }, { "left", 0x7b, 0 }, { "keypad enter", 0x4c, 0 }, { "q", 12, 0 },
	};
	const struct { const char *name; CGEventFlags flags; } mods[] = {
		{ "none", 0 }, { "cmd", cmd }, { "cmd shift", cmd | shift }, { "cmd opt", cmd | opt }, { "cmd ctl", cmd | ctl },
		{ "ctl", ctl }, { "shift", shift }, { "opt", opt }, { "cmd caps", cmd | caps },
	};
	P("menu keys, the menu given\n");
	for (unsigned c = 0; c < sizeof codes / sizeof *codes; c++) {
		for (unsigned f = 0; f < sizeof mods / sizeof *mods; f++) {
			EventRef e = typed(codes[c].code, mods[f].flags, 1);
			MenuRef found = NULL;
			MenuItemIndex item = 0;
			Boolean yes = IsMenuKeyEvent(m, e, 0, &found, &item);
			if (yes || item)
				P("  %s + %s -> %d menu %d item %d\n", codes[c].name, mods[f].name, yes, found ? GetMenuID(found) : 0, item);
			ReleaseEvent(e);
		}
	}
	EventRef d = typed(2, cmd, 1), j = typed(38, cmd, 1), o = typed(31, cmd, 1), up = typed(31, cmd, 0), x = typed(7, cmd, 1);
	for (UInt32 opts = 0; opts < 8; opts++) {
		match("disabled", m, d, opts);
		match("submenu", m, j, opts);
	}
	match("key up", m, up, 0);
	match("no such key", m, x, 0);
	match("no menu, not in the bar", NULL, o, 0);
	ST(IsMenuKeyEvent(m, o, 0, NULL, NULL));
	InsertMenu(m, 0);
	match("no menu, in the bar", NULL, o, 0);
	match("no menu, submenu of the bar", NULL, j, 0);
	ST(_HIMenuIsCarbonMenuKeyEvent(o));
	ST(_HIMenuIsCarbonMenuKeyEvent(x));
	DeleteMenu(500);
	/* more: what a real keyboard adds, and letters stored in either case */
	const CGEventFlags fn = kCGEventFlagMaskSecondaryFn, pad = kCGEventFlagMaskNumericPad;
	SetMenuItemCommandKey(sub, 1, false, 'j');
	SetMenuItemCommandKey(m, 1, false, 'o');
	static const struct { const char *name; CGKeyCode code; int extra; } more[] = {
		{ "o fn", 31, 1 }, { "left fn pad", 0x7b, 3 }, { "keypad 1", 0x53, 2 }, { "j", 38, 0 }, { "o", 31, 0 }, { "return", 0x24, 0 }, { "F5", 0x60, 1 },
	};
	SetMenuItemCommandKey(m, 10, true, 0x60);
	for (unsigned i = 0; i < sizeof more / sizeof *more; i++) {
		CGEventFlags f = cmd | (more[i].extra & 1 ? fn : 0) | (more[i].extra & 2 ? pad : 0);
		EventRef k = typed(more[i].code, f, 1);
		match(more[i].name, m, k, 0);
		ReleaseEvent(k);
	}
	EventRef only = typed(0x60, fn, 1);
	match("F5 fn alone", m, only, 0);
	SetMenuItemModifiers(m, 10, kMenuNoCommandModifier);
	match("F5 fn alone, item without command", m, only, 0);
	ReleaseEvent(only);
	/* a key with a typed string */
	CGEventRef cg = keyEvent(31, 1, cmd);
	UniChar q = 'q';
	CGEventKeyboardSetUnicodeString(cg, 1, &q);
	EventRef text = NULL;
	CreateEventWithCGEvent(NULL, cg, 0, &text);
	match("typed string event", m, text, 0);
	ReleaseEvent(text);
	CFRelease(cg);
	/* one axis only, and an application event */
	cg = stamped(CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 2, 0, 5), 0);
	CGEventSetLocation(cg, CGPointMake(120, 240));
	convert("scroll sideways", cg, kEventAttributeNone);
	CFRelease(cg);
	EventRef app = NULL;
	CreateEvent(NULL, kEventClassApplication, kEventAppDeactivated, 7.0, 0, &app);
	record(app);
	ReleaseEvent(app);
	DisableMenuItem(m, 0);
	match("disabled menu", m, o, 0);
	match("disabled menu", m, o, kMenuEventIncludeDisabledItems);
	EnableMenuItem(m, 0);
	/* a raw key event without a CGEvent */
	EventRef e = NULL;
	CreateEvent(NULL, kEventClassKeyboard, kEventRawKeyDown, 0, 0, &e);
	match("empty made event", m, e, 0);
	UInt32 code = 31, mod = cmdKey;
	char ch = 'o';
	SetEventParameter(e, kEventParamKeyCode, typeUInt32, sizeof code, &code);
	SetEventParameter(e, kEventParamKeyModifiers, typeUInt32, sizeof mod, &mod);
	match("made event: code and modifiers", m, e, 0);
	SetEventParameter(e, kEventParamKeyMacCharCodes, typeChar, 1, &ch);
	match("made event: with its character", m, e, 0);
	P("carbon menu key event\n");
	ST(_HIMenuIsCarbonMenuKeyEvent(e));
	ST(_HIMenuIsCarbonMenuKeyEvent(o));
	ST(_HIMenuIsCarbonMenuKeyEvent(x));
}

int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	alarm(60);
	keys();
	mouse();
	others();
	menuKeys();
	return 0;
}

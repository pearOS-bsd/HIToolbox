// SPDX-License-Identifier: BSD-2-Clause
// menuprobe: what the Menu Manager keeps and answers (no menu is shown).  Built against Apple's Carbon on a Mac and against our
// HIToolbox; the two transcripts are compared (test/run.sh).
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <unistd.h>
#include "../src/menus/menudecls.h"

#define P(...) printf(__VA_ARGS__)
#define ST(x) P("  %s -> %d\n", #x, (int)(x))

static const char *str(CFStringRef s)
{
	static char b[4][256]; static int n; char *r = b[n++ & 3];
	if (!s) return "(null)";
	if (!CFStringGetCString(s, r, 256, kCFStringEncodingUTF8)) r[0] = 0;
	return r;
}

static void item(MenuRef m, int i)
{
	CFStringRef text = NULL;
	OSStatus s = CopyMenuItemTextAsCFString(m, i, &text);
	MenuCommand cmd = 0; GetMenuItemCommandID(m, i, &cmd);
	MenuItemAttributes at = 0; OSStatus as = GetMenuItemAttributes(m, i, &at);
	UInt16 key = 0; Boolean virt = 0; GetMenuItemCommandKey(m, i, false, &key);
	UInt16 vkey = 0; GetMenuItemCommandKey(m, i, true, &vkey);
	UInt8 mods = 0; GetMenuItemModifiers(m, i, &mods);
	CharParameter mark = 0; GetItemMark(m, i, &mark);
	MenuRef sub = NULL; GetMenuItemHierarchicalMenu(m, i, &sub);
	P("  item %d: text=%d:%s cmd=%u attr=%d:%#x enabled=%d key=%u vkey=%u mods=%u mark=%d sub=%d\n", i, (int)s, str(text), (unsigned)cmd,
		(int)as, (unsigned)at, IsMenuItemEnabled(m, i), key, vkey, mods, (int)mark, sub ? GetMenuID(sub) : 0);
	if (text) CFRelease(text);
}

static void menu(const char *label, MenuRef m)
{
	CFStringRef t = NULL;
	CopyMenuTitleAsCFString(m, &t);
	MenuAttributes at = 0; GetMenuAttributes(m, &at);
	P(" %s: id=%d title=%s attr=%#x items=%d refs=%lu enabled=%d\n", label, GetMenuID(m), str(t), (unsigned)at, CountMenuItems(m),
		(unsigned long)CFGetRetainCount(m), IsMenuItemEnabled(m, 0));
	if (t) CFRelease(t);
	for (int i = 1; i <= CountMenuItems(m); i++) item(m, i);
}

static OSStatus handler(EventHandlerCallRef r, EventRef e, void *d) { P("    %s handler kind=%u\n", (const char *)d, (unsigned)GetEventKind(e)); return eventNotHandledErr; }

int main(void)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	alarm(60);
	P("== create\n");
	MenuRef m = NULL, s = NULL;
	ST(CreateNewMenu(100, 0, &m));
	menu("new", m);
	ST(SetMenuTitleWithCFString(m, CFSTR("File")));
	MenuItemIndex ix = 99;
	ST(InsertMenuItemTextWithCFString(m, CFSTR("New"), 0, 0, 'new '));
	ST(InsertMenuItemTextWithCFString(m, CFSTR("Close"), 1, kMenuItemAttrDisabled, 'clos'));
	ST(InsertMenuItemTextWithCFString(m, CFSTR("Open"), 1, 0, 'open'));
	ST(InsertMenuItemTextWithCFString(m, CFSTR("-dash"), 100, kMenuItemAttrSeparator, 0));
	ST(AppendMenuItemTextWithCFString(m, CFSTR("Last"), 0, 'last', &ix));
	P("  appended at %d\n", ix);
	ST(AppendMenuItemTextWithCFString(m, NULL, 0, 0, &ix));
	ST(InsertMenuItemTextWithCFString(m, CFSTR("Neg"), -1, 0, 0));
	menu("filled", m);
	P("== items\n");
	DisableMenuItem(m, 1); P("  disabled 1: %d\n", IsMenuItemEnabled(m, 1));
	EnableMenuItem(m, 1); P("  enabled 1: %d\n", IsMenuItemEnabled(m, 1));
	DisableMenuItem(m, 0); P("  menu disabled: menu=%d item1=%d\n", IsMenuItemEnabled(m, 0), IsMenuItemEnabled(m, 1));
	EnableMenuItem(m, 0);
	DisableMenuItem(m, 77); P("  out of range enabled=%d\n", IsMenuItemEnabled(m, 77));
	CheckMenuItem(m, 1, true); SetItemMark(m, 2, '*');
	ST(SetMenuItemCommandID(m, 1, 'NEW!'));
	ST(SetMenuItemCommandID(m, 77, 'NEW!'));
	ST(SetMenuItemCommandKey(m, 1, false, 'n'));
	ST(SetMenuItemCommandKey(m, 2, false, 'O'));
	ST(SetMenuItemCommandKey(m, 3, true, 0x0d));
	ST(SetMenuItemModifiers(m, 2, kMenuShiftModifier | kMenuOptionModifier));
	ST(SetMenuItemKeyGlyph(m, 3, 0x17));
	ST(SetMenuItemIndent(m, 3, 2));
	ST(SetMenuItemTextWithCFString(m, 3, CFSTR("Close All")));
	ST(SetMenuItemTextWithCFString(m, 77, CFSTR("x")));
	ST(SetMenuItemTextWithCFString(m, 0, CFSTR("x")));
	MenuCommand c = 7; ST(GetMenuItemCommandID(m, 77, &c));
	ST(ChangeMenuItemAttributes(m, 1, kMenuItemAttrHidden, 0));
	ST(ChangeMenuItemAttributes(m, 2, kMenuItemAttrDisabled, 0));
	ST(ChangeMenuItemAttributes(m, 3, 0, kMenuItemAttrDisabled));
	ST(ChangeMenuItemAttributes(m, 77, kMenuItemAttrHidden, 0));
	ST(ChangeMenuAttributes(m, kMenuAttrAutoDisable, 0));
	menu("changed", m);
	ST(ChangeMenuItemAttributes(m, 1, 0, kMenuItemAttrHidden));
	ST(ChangeMenuAttributes(m, 0, kMenuAttrAutoDisable));
	P("== properties\n");
	int v = 41, o = 0; ByteCount as = 0;
	ST(SetMenuItemProperty(m, 2, 'pear', 'numb', sizeof v, &v));
	ST(GetMenuItemProperty(m, 2, 'pear', 'numb', sizeof o, &as, &o)); P("  value=%d size=%lu\n", o, (unsigned long)as);
	short h = 0; ST(GetMenuItemProperty(m, 2, 'pear', 'numb', sizeof h, &as, &h)); P("  short=%d size=%lu\n", h, (unsigned long)as);
	ST(GetMenuItemProperty(m, 2, 'pear', 'numb', 0, &as, NULL));
	v = 43; ST(SetMenuItemProperty(m, 2, 'pear', 'numb', sizeof v, &v));
	o = 0; GetMenuItemProperty(m, 2, 'pear', 'numb', sizeof o, NULL, &o); P("  replaced=%d\n", o);
	ST(GetMenuItemProperty(m, 1, 'pear', 'numb', sizeof o, &as, &o));
	ST(GetMenuItemProperty(m, 2, 'othr', 'numb', sizeof o, &as, &o));
	ST(SetMenuItemProperty(m, 0, 'pear', 'menu', sizeof v, &v));
	o = 0; ST(GetMenuItemProperty(m, 0, 'pear', 'menu', sizeof o, NULL, &o)); P("  on the menu=%d\n", o);
	ST(SetMenuItemProperty(m, 77, 'pear', 'numb', sizeof v, &v));
	ST(RemoveMenuItemProperty(m, 2, 'pear', 'numb'));
	ST(RemoveMenuItemProperty(m, 2, 'pear', 'numb'));
	ST(GetMenuItemProperty(m, 2, 'pear', 'numb', sizeof o, &as, &o));
	P("== submenu and delete\n");
	ST(CreateNewMenu(101, 0, &s));
	InsertMenuItemTextWithCFString(s, CFSTR("Recent"), 0, 0, 'rcnt');
	ST(SetMenuItemHierarchicalMenu(m, 2, s));
	P("  sub refs=%lu\n", (unsigned long)CFGetRetainCount(s));
	menu("with submenu", m);
	ST(SetMenuItemHierarchicalMenu(m, 2, NULL));
	P("  sub refs=%lu\n", (unsigned long)CFGetRetainCount(s));
	ST(SetMenuItemHierarchicalMenu(m, 2, s));
	DeleteMenuItem(m, 2);
	P("  sub refs after item deleted=%lu\n", (unsigned long)CFGetRetainCount(s));
	ST(DeleteMenuItems(m, 1, 2));
	ST(DeleteMenuItems(m, 77, 1));
	ST(DeleteMenuItems(m, 2, 100));
	DeleteMenuItem(m, 0); DeleteMenuItem(m, 55);
	menu("after deleting", m);
	P("== retain\n");
	CFRetain(m); P("  refs=%lu\n", (unsigned long)CFGetRetainCount(m));
	CFRelease(m); P("  refs=%lu\n", (unsigned long)CFGetRetainCount(m));
	CFStringRef tn = CFCopyTypeIDDescription(CFGetTypeID(m)); P("  typeName=%s\n", str(tn)); CFRelease(tn);
	P("== root menu\n");
	MenuRef root = NULL, bar = NULL, got = (MenuRef)1;
	got = AcquireRootMenu(); P("  root at start: %s\n", got ? "some" : "(null)");
	if (got) { menu("root at start", got); CFRelease(got); }
	CreateNewMenu(1, 0, &bar);
	InsertMenuItemTextWithCFString(bar, CFSTR("File"), 0, 0, 0);
	SetMenuItemHierarchicalMenu(bar, 1, m);
	ST(SetRootMenu(bar));
	got = AcquireRootMenu(); P("  root same=%d refs=%lu\n", got == bar, (unsigned long)CFGetRetainCount(bar));
	CFRelease(got);
	ST(SetRootMenu(NULL));
	P("  refs=%lu\n", (unsigned long)CFGetRetainCount(bar));
	P("== menu events\n");
	EventTargetRef t = GetMenuEventTarget(m);
	P("  target=%d stable=%d distinct=%d\n", t != NULL, t == GetMenuEventTarget(m), t != GetMenuEventTarget(s) && t != GetApplicationEventTarget());
	const EventTypeSpec ty = { 'pear', 1 };
	InstallEventHandler(t, handler, 1, &ty, "menu", NULL);
	InstallEventHandler(GetApplicationEventTarget(), handler, 1, &ty, "app", NULL);
	EventRef e = NULL; CreateEvent(NULL, 'pear', 1, 0, 0, &e);
	ST(SendEventToEventTarget(e, t));
	ST(SendEventToEventTarget(e, GetEventDispatcherTarget()));
	ST(SendEventToEventTargetWithOptions(e, t, kEventTargetDontPropagate));
	P("== menu list\n");
	MenuRef l = NULL, l2 = NULL;
	CreateNewMenu(200, 0, &l); CreateNewMenu(201, 0, &l2);
	P("  before insert: %d\n", GetMenuHandle(200) == l);
	InsertMenu(l, 0); P("  inserted: %d refs=%lu\n", GetMenuHandle(200) == l, (unsigned long)CFGetRetainCount(l));
	InsertMenu(l, 0); P("  inserted again: refs=%lu\n", (unsigned long)CFGetRetainCount(l));
	InsertMenu(l2, -1); P("  submenu list: %d\n", GetMenuHandle(201) == l2);
	DeleteMenu(200); P("  deleted: %s refs=%lu\n", GetMenuHandle(200) ? "still" : "gone", (unsigned long)CFGetRetainCount(l));
	DeleteMenu(999); DeleteMenu(201); CFRelease(l); CFRelease(l2);
	P("== more\n");
	CreateNewMenu(300, kMenuAttrAutoDisable, &l);
	P("  attr at creation=%#x\n", ({ MenuAttributes a = 0; GetMenuAttributes(l, &a); (unsigned)a; }));
	InsertMenuItemTextWithCFString(l, CFSTR("a"), 0, 0, 0);
	ST(SetMenuItemCommandKey(l, 1, true, 0x0d));
	ST(SetMenuItemCommandKey(l, 1, false, 'q'));
	menu("virtual then character", l);
	ST(SetMenuItemCommandKey(l, 9, false, 'q'));
	ST(SetMenuItemModifiers(l, 9, 1));
	ST(SetMenuItemKeyGlyph(l, 9, 1));
	ST(SetMenuItemIndent(l, 9, 1));
	ST(SetMenuItemHierarchicalMenu(l, 9, NULL));
	ST(SetMenuItemTextWithCFString(l, 1, NULL));
	ST(SetMenuTitleWithCFString(l, NULL));
	ST(InsertMenuItemTextWithCFString(NULL, CFSTR("a"), 0, 0, 0));
	int w = 5, o2 = 0; SetMenuItemProperty(l, 1, 'pear', 'numb', sizeof w, &w);
	ST(GetMenuItemProperty(l, 1, 'pear', 'numb', sizeof o2, NULL, NULL));
	ST(GetMenuItemProperty(l, 1, 'pear', 'numb', 0, NULL, &o2));
	ST(SetMenuItemProperty(l, 1, 'pear', 'zero', 0, &w));
	ST(SetMenuItemProperty(l, 1, 'pear', 'null', 4, NULL));
	CheckMenuItem(l, 1, true); CheckMenuItem(l, 1, false);
	menu("unchecked", l);
	CFRelease(l);
	P("== dispose\n");
	CFRelease(s);
	CFRelease(bar);
	P("  m refs=%lu\n", (unsigned long)CFGetRetainCount(m));
	CFRelease(m);
	P("done\n");
	return 0;
}

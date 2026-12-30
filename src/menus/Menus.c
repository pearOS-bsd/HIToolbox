// SPDX-License-Identifier: BSD-2-Clause
// The Menu Manager of HIToolbox: what a menu holds.  Nothing is drawn or tracked.
// Behaviour measured on macOS 26.7.2 (test/menuprobe.c, test/apple/menuprobe-vm.txt).
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "../events/Targets.h"
#include "../tis/TISInternal.h"		// the CoreFoundation class functions (after the SDK headers)
#include "menudecls.h"

enum {
	menuNotFound = -5620, menuItemNotFound = -5622, menuInvalid = -5623,	// MacErrors.h
	menuPropertyNotFound = -5604,
};

struct property {
	struct property *next;
	OSType creator, tag;
	ByteCount size;
	unsigned char data[];
};

struct item {
	CFStringRef text;
	MenuCommand command;
	MenuItemAttributes attributes;
	UInt16 character, virtualKey;
	UInt8 modifiers;
	SInt16 glyph;
	UInt32 indent;
	CharParameter mark;
	MenuRef submenu;
	struct property *properties;
};

struct OpaqueMenuRef {
	uintptr_t isa;
	uint64_t info;
	MenuID id;
	MenuAttributes attributes;
	Boolean disabled;
	CFStringRef title;
	struct item **items;
	ItemCount count;
	struct property *properties;
	struct OpaqueEventTargetRef target;
};

static void freeProperties(struct property *p)
{
	for (struct property *n; p; p = n) n = p->next, free(p);
}

static void freeItem(struct item *i)
{
	if (i->text) CFRelease(i->text);
	if (i->submenu) CFRelease(i->submenu);
	freeProperties(i->properties);
	free(i);
}

static void finalize(CFTypeRef cf)
{
	MenuRef m = (MenuRef)cf;
	HITargetRemoveHandlers(&m->target);
	for (ItemCount i = 0; i < m->count; i++) freeItem(m->items[i]);
	free(m->items);
	if (m->title) CFRelease(m->title);
	freeProperties(m->properties);
}

static const CFRuntimeClass menuClass = { .className = "HIObject", .finalize = finalize };
static CFTypeID menuType;
static void registerClass(void) { menuType = _CFRuntimeRegisterClass(&menuClass); }

OSStatus CreateNewMenu(MenuID id, MenuAttributes attributes, MenuRef *out)
{
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	pthread_once(&once, registerClass);
	if (!out) return paramErr;
	const CFIndex extra = sizeof(struct OpaqueMenuRef) - 2 * sizeof(uint64_t);
	MenuRef m = (MenuRef)_CFRuntimeCreateInstance(NULL, menuType, extra, NULL);
	if (!m) return memFullErr;
	memset((char *)m + 2 * sizeof(uint64_t), 0, extra);
	m->id = id;
	m->attributes = attributes;
	m->target.parent = GetApplicationEventTarget();
	*out = m;
	return noErr;
}

EventTargetRef GetMenuEventTarget(MenuRef m) { return m ? &m->target : NULL; }
MenuID GetMenuID(MenuRef m) { return m ? m->id : 0; }
ItemCount CountMenuItems(MenuRef m) { return m ? m->count : 0; }

static struct item *itemAt(MenuRef m, MenuItemIndex i) { return m && i >= 1 && i <= m->count ? m->items[i - 1] : NULL; }

OSStatus GetMenuAttributes(MenuRef m, MenuAttributes *out)
{
	if (!m) return menuInvalid;
	if (!out) return paramErr;
	*out = m->attributes;
	return noErr;
}

OSStatus ChangeMenuAttributes(MenuRef m, MenuAttributes set, MenuAttributes clear)
{
	if (!m) return menuInvalid;
	m->attributes = (m->attributes | set) & ~clear;
	return noErr;
}

OSStatus SetMenuTitleWithCFString(MenuRef m, CFStringRef title)
{
	if (!m) return menuInvalid;
	if (!title) return paramErr;
	CFStringRef copy = CFStringCreateCopy(NULL, title);
	if (m->title) CFRelease(m->title);
	m->title = copy;
	return noErr;
}

OSStatus CopyMenuTitleAsCFString(MenuRef m, CFStringRef *out)
{
	if (!m) return menuInvalid;
	if (!out) return paramErr;
	*out = m->title ? CFRetain(m->title) : CFSTR("");
	return noErr;
}

// ---- items ----
// after = the item the new one follows; 0 = first; negative or past the end = last
static OSStatus insert(MenuRef m, CFStringRef text, SInt32 after, MenuItemAttributes attributes, MenuCommand command, MenuItemIndex *at)
{
	if (!m) return menuInvalid;
	ItemCount where = after < 0 || (ItemCount)after > m->count ? m->count : (ItemCount)after;
	struct item *i = calloc(1, sizeof *i), **items = realloc(m->items, (m->count + 1) * sizeof *items);
	if (items) m->items = items;
	if (!i || !items) { free(i); return memFullErr; }
	i->text = text ? CFStringCreateCopy(NULL, text) : CFSTR("");
	i->attributes = attributes;
	if (attributes & kMenuItemAttrSeparator) i->attributes |= kMenuItemAttrDisabled;
	i->command = command;
	memmove(items + where + 1, items + where, (m->count - where) * sizeof *items);
	items[where] = i;
	m->count++;
	if (at) *at = where + 1;
	return noErr;
}

OSStatus InsertMenuItemTextWithCFString(MenuRef m, CFStringRef text, MenuItemIndex after, MenuItemAttributes attributes, MenuCommand command)
{
	return insert(m, text, (SInt16)after, attributes, command, NULL);
}

OSStatus AppendMenuItemTextWithCFString(MenuRef m, CFStringRef text, MenuItemAttributes attributes, MenuCommand command, MenuItemIndex *at)
{
	return insert(m, text, -1, attributes, command, at);
}

static void removeItem(MenuRef m, ItemCount at)
{
	freeItem(m->items[at]);
	memmove(m->items + at, m->items + at + 1, (m->count - at - 1) * sizeof *m->items);
	m->count--;
}

void DeleteMenuItem(MenuRef m, MenuItemIndex i)
{
	if (itemAt(m, i)) removeItem(m, i - 1);
}

OSStatus DeleteMenuItems(MenuRef m, MenuItemIndex first, ItemCount count)
{
	if (!m) return menuInvalid;
	if (first < 1 || count > m->count || first - 1 + count > m->count) return paramErr;
	while (count--) removeItem(m, first - 1);
	return noErr;
}

Boolean IsMenuItemEnabled(MenuRef m, MenuItemIndex i)
{
	if (m && !i) return !m->disabled;
	struct item *it = itemAt(m, i);
	return it && !(it->attributes & kMenuItemAttrDisabled);
}

void EnableMenuItem(MenuRef m, MenuItemIndex i)
{
	if (m && !i) m->disabled = false;
	struct item *it = itemAt(m, i);
	if (it) it->attributes &= ~kMenuItemAttrDisabled;
}

void DisableMenuItem(MenuRef m, MenuItemIndex i)
{
	if (m && !i) m->disabled = true;
	struct item *it = itemAt(m, i);
	if (it) it->attributes |= kMenuItemAttrDisabled;
}

void SetItemMark(MenuRef m, MenuItemIndex i, CharParameter mark)
{
	struct item *it = itemAt(m, i);
	if (it) it->mark = mark;
}

void GetItemMark(MenuRef m, MenuItemIndex i, CharParameter *mark)
{
	struct item *it = itemAt(m, i);
	if (mark) *mark = it ? it->mark : 0;
}

void CheckMenuItem(MenuRef m, MenuItemIndex i, Boolean on) { SetItemMark(m, i, on ? 0x12 : 0); }	// checkMark

#define ITEM(m, i) struct item *it = itemAt(m, i); if (!(m)) return menuInvalid; if (!it) return paramErr

OSStatus CopyMenuItemTextAsCFString(MenuRef m, MenuItemIndex i, CFStringRef *out)
{
	ITEM(m, i);
	if (!out) return paramErr;
	*out = CFRetain(it->text);
	return noErr;
}

OSStatus SetMenuItemTextWithCFString(MenuRef m, MenuItemIndex i, CFStringRef text)
{
	ITEM(m, i);
	if (!text) return paramErr;
	CFStringRef copy = CFStringCreateCopy(NULL, text);
	CFRelease(it->text);
	it->text = copy;
	return noErr;
}

OSStatus GetMenuItemCommandID(MenuRef m, MenuItemIndex i, MenuCommand *out)
{
	ITEM(m, i);
	if (!out) return paramErr;
	*out = it->command;
	return noErr;
}

OSStatus SetMenuItemCommandID(MenuRef m, MenuItemIndex i, MenuCommand command)
{
	ITEM(m, i);
	it->command = command;
	return noErr;
}

OSStatus GetMenuItemAttributes(MenuRef m, MenuItemIndex i, MenuItemAttributes *out)
{
	ITEM(m, i);
	if (!out) return paramErr;
	*out = it->attributes;
	return noErr;
}

OSStatus ChangeMenuItemAttributes(MenuRef m, MenuItemIndex i, MenuItemAttributes set, MenuItemAttributes clear)
{
	ITEM(m, i);
	it->attributes = (it->attributes | set) & ~clear;
	return noErr;
}

// the character and the virtual key are kept side by side; setting a virtual key marks the item as using it
OSStatus SetMenuItemCommandKey(MenuRef m, MenuItemIndex i, Boolean virtualKey, UInt16 key)
{
	ITEM(m, i);
	if (virtualKey) it->virtualKey = key, it->attributes |= kMenuItemAttrUseVirtualKey;
	else it->character = key;
	return noErr;
}

OSStatus GetMenuItemCommandKey(MenuRef m, MenuItemIndex i, Boolean virtualKey, UInt16 *key)
{
	ITEM(m, i);
	if (!key) return paramErr;
	*key = virtualKey ? it->virtualKey : it->character;
	return noErr;
}

OSStatus SetMenuItemModifiers(MenuRef m, MenuItemIndex i, UInt8 modifiers)
{
	ITEM(m, i);
	it->modifiers = modifiers;
	return noErr;
}

OSStatus GetMenuItemModifiers(MenuRef m, MenuItemIndex i, UInt8 *out)
{
	ITEM(m, i);
	if (!out) return paramErr;
	*out = it->modifiers;
	return noErr;
}

// kept for the drawing to come: HIToolbox exports no call that reads them back
OSStatus SetMenuItemKeyGlyph(MenuRef m, MenuItemIndex i, SInt16 glyph)
{
	ITEM(m, i);
	it->glyph = glyph;
	return noErr;
}

OSStatus SetMenuItemIndent(MenuRef m, MenuItemIndex i, UInt32 indent)
{
	ITEM(m, i);
	it->indent = indent;
	return noErr;
}

OSStatus SetMenuItemHierarchicalMenu(MenuRef m, MenuItemIndex i, MenuRef submenu)
{
	ITEM(m, i);
	if (submenu) CFRetain(submenu);
	if (it->submenu) CFRelease(it->submenu);
	it->submenu = submenu;
	return noErr;
}

OSStatus GetMenuItemHierarchicalMenu(MenuRef m, MenuItemIndex i, MenuRef *out)
{
	ITEM(m, i);
	if (!out) return paramErr;
	*out = it->submenu;
	return noErr;
}

// ---- properties; item 0 is the menu ----
static struct property **propertiesOf(MenuRef m, MenuItemIndex i, OSStatus *error)
{
	struct item *it = itemAt(m, i);
	*error = !m ? menuInvalid : i && !it ? paramErr : noErr;
	return *error ? NULL : it ? &it->properties : &m->properties;
}

static struct property **findProperty(struct property **p, OSType creator, OSType tag)
{
	while (*p && ((*p)->creator != creator || (*p)->tag != tag)) p = &(*p)->next;
	return p;
}

OSStatus SetMenuItemProperty(MenuRef m, MenuItemIndex i, OSType creator, OSType tag, ByteCount size, const void *data)
{
	OSStatus error;
	struct property **list = propertiesOf(m, i, &error);
	if (!list) return error;
	if (!data) return paramErr;
	struct property *p = malloc(sizeof *p + size);
	if (!p) return memFullErr;
	p->creator = creator; p->tag = tag; p->size = size;
	memcpy(p->data, data, size);
	struct property **at = findProperty(list, creator, tag), *old = *at;
	p->next = old ? old->next : NULL;
	*at = p;
	free(old);
	return noErr;
}

OSStatus GetMenuItemProperty(MenuRef m, MenuItemIndex i, OSType creator, OSType tag, ByteCount bufferSize, ByteCount *actualSize, void *data)
{
	OSStatus error;
	struct property **list = propertiesOf(m, i, &error);
	if (!list) return error;
	if (!data) return paramErr;
	struct property *p = *findProperty(list, creator, tag);
	if (!p) return menuPropertyNotFound;
	if (actualSize) *actualSize = p->size;
	memcpy(data, p->data, p->size < bufferSize ? p->size : bufferSize);
	return noErr;
}

OSStatus RemoveMenuItemProperty(MenuRef m, MenuItemIndex i, OSType creator, OSType tag)
{
	OSStatus error;
	struct property **list = propertiesOf(m, i, &error);
	if (!list) return error;
	struct property **at = findProperty(list, creator, tag), *old = *at;
	if (!old) return menuPropertyNotFound;
	*at = old->next;
	free(old);
	return noErr;
}

// ---- the menu list and the root menu ----
static CFMutableArrayRef menuList;
static MenuRef root;

static CFIndex listed(MenuID id)
{
	for (CFIndex i = 0; menuList && i < CFArrayGetCount(menuList); i++)
		if (((MenuRef)CFArrayGetValueAtIndex(menuList, i))->id == id) return i;
	return kCFNotFound;
}

MenuRef GetMenuHandle(MenuID id)
{
	CFIndex i = listed(id);
	return i == kCFNotFound ? NULL : (MenuRef)CFArrayGetValueAtIndex(menuList, i);
}

void InsertMenu(MenuRef m, MenuID before)
{
	if (!m || listed(m->id) != kCFNotFound) return;
	if (!menuList) menuList = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
	CFIndex at = before > 0 ? listed(before) : kCFNotFound;
	if (at == kCFNotFound) CFArrayAppendValue(menuList, m);
	else CFArrayInsertValueAtIndex(menuList, at, m);
}

void DeleteMenu(MenuID id)
{
	CFIndex i = listed(id);
	if (i != kCFNotFound) CFArrayRemoveValueAtIndex(menuList, i);
}

// a process starts with an empty root menu of its own
MenuRef AcquireRootMenu(void)
{
	if (!root && CreateNewMenu(-20484, 0, &root)) return NULL;
	CFRetain(root);
	return root;
}

OSStatus SetRootMenu(MenuRef m)
{
	if (!m) return menuInvalid;
	CFRetain(m);
	if (root) CFRelease(root);
	root = m;
	return noErr;
}

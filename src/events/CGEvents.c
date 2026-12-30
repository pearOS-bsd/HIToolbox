// SPDX-License-Identifier: BSD-2-Clause
// CGEvent <-> EventRef, and EventRef -> EventRecord.  The CGEvents are CoreGraphics' own; a converted event keeps the one it
// came from.  Behaviour measured on macOS 26.7.2 (test/cvprobe.c, test/apple/cvprobe-vm.txt) and read from the decompiled
// CreateEventWithCGEvent and Convert*EventToEventRecord.
// Not converted: tablet, gesture and system-defined events (they become 'cgs ' events), and window data (no windows here).
#include <ApplicationServices/ApplicationServices.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "EventInternal.h"

extern Boolean ConvertEventRefToEventRecord(EventRef, EventRecord *);

// CGEvent fields the headers do not name, as Apple's conversion reads them
enum {
	fieldButton = 3, fieldWindow = 51, fieldKeyChar = 77, fieldKeyFlags = 80, fieldInverted = 137,
	keyHasString = 0x10,		// set by CGEventKeyboardSetUnicodeString: the key carries text of its own
};

static void set(EventRef e, EventParamName name, EventParamType type, ByteCount size, const void *data)
{
	SetEventParameter(e, name, type, size, data);
}

static void set32(EventRef e, EventParamName name, EventParamType type, UInt32 v) { set(e, name, type, sizeof v, &v); }

static void setPoint(EventRef e, EventParamName name, double x, double y)
{
	HIPoint p = { x, y };
	set(e, name, typeHIPoint, sizeof p, &p);
}

static UInt32 modifiers(CGEventRef cg)
{
	static const struct { CGEventFlags cg; UInt32 carbon; } map[] = {
		{ kCGEventFlagMaskCommand, cmdKey }, { kCGEventFlagMaskShift, shiftKey }, { kCGEventFlagMaskAlphaShift, alphaLock },
		{ kCGEventFlagMaskAlternate, optionKey }, { kCGEventFlagMaskControl, controlKey },
		{ kCGEventFlagMaskNumericPad, 1 << 16 }, { kCGEventFlagMaskSecondaryFn, 1 << 17 },
	};
	const CGEventFlags flags = CGEventGetFlags(cg);
	UInt32 m = 0;
	for (size_t i = 0; i < sizeof map / sizeof *map; i++)
		if (flags & map[i].cg) m |= map[i].carbon;
	return m;
}

// ---- keys ----
static EventRef keyEvent(CGEventRef cg, CGEventType type, EventTime when)
{
	EventRef e = NULL;
	const int64_t repeat = CGEventGetIntegerValueField(cg, kCGKeyboardEventAutorepeat);
	UniCharCount length = 0;
	CGEventKeyboardGetUnicodeString(cg, 0, &length, NULL);
	if (type == kCGEventKeyDown && length && (CGEventGetIntegerValueField(cg, fieldKeyFlags) & keyHasString)) {
		// kind 7 is what Apple makes (not kEventTextInputUnicodeForKeyEvent)
		UniChar *text = malloc(length * sizeof *text);
		if (!text || CreateEvent(NULL, kEventClassTextInput, 7, when, 3, &e)) {
			free(text);
			return NULL;
		}
		CGEventKeyboardGetUnicodeString(cg, length, &length, text);
		const ScriptLanguageRecord language = { 0, 0 };
		unsigned char component[8] = { 0 };
		memcpy(component, &language, sizeof language);
		set(e, kEventParamTextInputSendComponentInstance, typeComponentInstance, sizeof component, component);
		set(e, kEventParamTextInputSendText, typeUnicodeText, length * sizeof *text, text);
		free(text);
		return e;
	}
	const UInt32 kind = type == kCGEventFlagsChanged ? kEventRawKeyModifiersChanged
		: type == kCGEventKeyUp ? kEventRawKeyUp : repeat > 0 ? kEventRawKeyRepeat : kEventRawKeyDown;
	if (CreateEvent(NULL, kEventClassKeyboard, kind, when, kind == kEventRawKeyModifiersChanged ? 7 : 3, &e)) return NULL;
	// the character of a key that went down is found later, by the text input system
	const char c = type == kCGEventKeyUp ? (char)CGEventGetIntegerValueField(cg, fieldKeyChar) : 0;
	set(e, kEventParamKeyMacCharCodes, typeChar, 1, &c);
	set32(e, kEventParamKeyCode, typeUInt32, (UInt32)CGEventGetIntegerValueField(cg, kCGKeyboardEventKeycode));
	set32(e, kEventParamKeyModifiers, typeUInt32, modifiers(cg));
	if (type != kCGEventFlagsChanged)
		set32(e, kEventParamKeyboardType, typeUInt32, (UInt32)CGEventGetIntegerValueField(cg, kCGKeyboardEventKeyboardType));
	return e;
}

// ---- the mouse ----
static pthread_mutex_t buttonLock = PTHREAD_MUTEX_INITIALIZER;
static UInt32 buttons;			// the chord: kept from the events seen, started from the event system's state

static UInt32 chord(int button, int change)	// change: 1 down, -1 up, 0 none
{
	static Boolean known;
	pthread_mutex_lock(&buttonLock);
	if (!known) {
		known = true;
		for (int i = 0; i < 32; i++)
			if (CGEventSourceButtonState(kCGEventSourceStateCombinedSessionState, (CGMouseButton)i)) buttons |= 1u << i;
	}
	if (change > 0) buttons |= 1u << button;
	else if (change < 0) buttons &= ~(1u << button);
	const UInt32 b = buttons;
	pthread_mutex_unlock(&buttonLock);
	return b;
}

static EventRef mouseEvent(CGEventRef cg, CGEventType type, EventTime when)
{
	UInt32 kind, button = 0;
	int change = 0;
	switch (type) {
	case kCGEventLeftMouseDown: kind = kEventMouseDown, button = 0, change = 1; break;
	case kCGEventRightMouseDown: kind = kEventMouseDown, button = 1, change = 1; break;
	case kCGEventOtherMouseDown: kind = kEventMouseDown, change = 1; break;
	case kCGEventLeftMouseUp: kind = kEventMouseUp, button = 0, change = -1; break;
	case kCGEventRightMouseUp: kind = kEventMouseUp, button = 1, change = -1; break;
	case kCGEventOtherMouseUp: kind = kEventMouseUp, change = -1; break;
	case kCGEventMouseMoved: kind = kEventMouseMoved; break;
	case kCGEventRightMouseDragged: kind = kEventMouseDragged, button = 1; break;
	case kCGEventLeftMouseDragged: kind = kEventMouseDragged; break;
	default: kind = kEventMouseDragged; break;
	}
	if (type >= kCGEventOtherMouseDown) button = (UInt32)CGEventGetIntegerValueField(cg, fieldButton) & 31;
	EventRef e = NULL;
	if (CreateEvent(NULL, kEventClassMouse, kind, when, kEventAttributeUserEvent, &e)) return NULL;
	const CGPoint at = CGEventGetLocation(cg);
	setPoint(e, kEventParamMouseLocation, at.x, at.y);
	set32(e, kEventParamKeyModifiers, typeUInt32, modifiers(cg));
	if (kind == kEventMouseMoved || kind == kEventMouseDragged)
		setPoint(e, kEventParamMouseDelta, CGEventGetDoubleValueField(cg, kCGMouseEventDeltaX), CGEventGetDoubleValueField(cg, kCGMouseEventDeltaY));
	if (kind != kEventMouseMoved) {
		const EventMouseButton b = button + 1;
		set(e, kEventParamMouseButton, typeMouseButton, sizeof b, &b);
		set32(e, kEventParamClickCount, typeUInt32, (UInt32)CGEventGetIntegerValueField(cg, kCGMouseEventClickState));
		set32(e, 'cgwi', typeUInt32, (UInt32)CGEventGetIntegerValueField(cg, fieldWindow));
		set32(e, kEventParamMouseChord, typeUInt32, chord((int)button, change));
	}
	return e;
}

static EventRef wheel(CGEventRef cg, EventTime when)
{
	EventRef e = NULL;
	if (CreateEvent(NULL, kEventClassMouse, kEventMouseWheelMoved, when, kEventAttributeUserEvent, &e)) return NULL;
	int64_t delta = CGEventGetIntegerValueField(cg, kCGScrollWheelEventDeltaAxis1);
	const EventMouseWheelAxis axis = delta ? kEventMouseWheelAxisY : kEventMouseWheelAxisX;
	if (!delta) delta = CGEventGetIntegerValueField(cg, kCGScrollWheelEventDeltaAxis2);
	const SInt32 d = (SInt32)delta;
	const Boolean inverted = CGEventGetIntegerValueField(cg, fieldInverted) & 1;
	const CGPoint at = CGEventGetLocation(cg);
	set(e, kEventParamMouseWheelAxis, typeMouseWheelAxis, sizeof axis, &axis);
	set(e, kEventParamMouseWheelDelta, typeSInt32, sizeof d, &d);
	set(e, 'diri', typeBoolean, sizeof inverted, &inverted);
	set32(e, kEventParamKeyModifiers, typeUInt32, modifiers(cg));
	setPoint(e, kEventParamMouseLocation, at.x, at.y);
	return e;
}

// a continuous (pixel) scroll is a scroll event with the wheel event inside it
static EventRef scrollEvent(CGEventRef cg, EventTime when)
{
	if (!CGEventGetIntegerValueField(cg, kCGScrollWheelEventIsContinuous)) return wheel(cg, when);
	EventRef e = NULL;
	if (CreateEvent(NULL, kEventClassMouse, kEventMouseScroll, when, kEventAttributeUserEvent, &e)) return NULL;
	const SInt32 x = (SInt32)CGEventGetIntegerValueField(cg, kCGScrollWheelEventPointDeltaAxis2),
		y = (SInt32)CGEventGetIntegerValueField(cg, kCGScrollWheelEventPointDeltaAxis1);
	const Boolean inverted = CGEventGetIntegerValueField(cg, fieldInverted) & 1;
	const CGPoint at = CGEventGetLocation(cg);
	set(e, 'saxx', typeSInt32, sizeof x, &x);
	set(e, 'saxy', typeSInt32, sizeof y, &y);
	set(e, 'diri', typeBoolean, sizeof inverted, &inverted);
	set32(e, kEventParamKeyModifiers, typeUInt32, modifiers(cg));
	setPoint(e, kEventParamMouseLocation, at.x, at.y);
	if ((e->sub = wheel(cg, when)))
		set(e, kEventParamEventRef, typeEventRef, sizeof e->sub, &e->sub);
	return e;
}

// ---- the calls ----
OSStatus CreateEventWithCGEvent(CFAllocatorRef allocator, CGEventRef cg, EventAttributes attributes, EventRef *out)
{
	(void)allocator;
	if (!cg || !out) return paramErr;
	const CGEventType type = CGEventGetType(cg);
	const EventTime when = CGEventGetTimestamp(cg) / 1e9;
	EventRef e = NULL;
	switch (type) {
	case kCGEventKeyDown: case kCGEventKeyUp: case kCGEventFlagsChanged:
		e = keyEvent(cg, type, when);
		break;
	case kCGEventLeftMouseDown: case kCGEventLeftMouseUp: case kCGEventRightMouseDown: case kCGEventRightMouseUp:
	case kCGEventOtherMouseDown: case kCGEventOtherMouseUp: case kCGEventMouseMoved:
	case kCGEventLeftMouseDragged: case kCGEventRightMouseDragged: case kCGEventOtherMouseDragged:
		e = mouseEvent(cg, type, when);
		break;
	case kCGEventScrollWheel:
		e = scrollEvent(cg, when);
		break;
	default:
		CreateEvent(NULL, 'cgs ', type, when, 0, &e);
		break;
	}
	if (!e) return memFullErr;
	e->attributes |= attributes;
	e->cg = CFRetain(cg);
	*out = e;
	return noErr;
}

CGEventRef CopyEventCGEvent(EventRef e) { return e && e->cg ? (CGEventRef)CFRetain(e->cg) : NULL; }

// ---- the classic event record ----
static Point pointer(void)
{
	Point p = { 0, 0 };
	CGEventRef now = CGEventCreate(NULL);
	if (now) {
		const CGPoint at = CGEventGetLocation(now);
		p.h = (short)at.x, p.v = (short)at.y;
		CFRelease(now);
	}
	return p;
}

static Boolean get(EventRef e, EventParamName name, EventParamType type, ByteCount size, void *data)
{
	return GetEventParameter(e, name, type, NULL, size, NULL, data) == noErr;
}

static void keyRecord(EventRef e, EventRecord *r)
{
	ByteCount size = 0;
	if (GetEventParameter(e, kEventParamKeyMacCharCodes, typeChar, NULL, 0, &size, NULL) || size != 1) return;
	unsigned char c = 0;
	UInt32 code = 0, m = 0;
	get(e, kEventParamKeyMacCharCodes, typeChar, 1, &c);
	get(e, kEventParamKeyCode, typeUInt32, sizeof code, &code);
	get(e, kEventParamKeyModifiers, typeUInt32, sizeof m, &m);
	r->message = c | code << 8;
	r->modifiers = (EventModifiers)m;
	r->what = e->kind == kEventRawKeyDown ? keyDown : e->kind == kEventRawKeyRepeat ? autoKey : e->kind == kEventRawKeyUp ? keyUp : nullEvent;
}

static void mouseRecord(EventRef e, EventRecord *r)
{
	UInt32 m = 0;
	EventMouseButton button = 1;
	if (!get(e, kEventParamMouseLocation, typeQDPoint, sizeof r->where, &r->where) || !get(e, kEventParamKeyModifiers, typeUInt32, sizeof m, &m))
		return;
	get(e, kEventParamMouseButton, typeMouseButton, sizeof button, &button);
	r->modifiers = (EventModifiers)m;
	if (e->kind == kEventMouseMoved || e->kind == kEventMouseDragged) {
		if (e->kind == kEventMouseMoved) r->modifiers |= btnState;
		r->what = osEvt;
		r->message = 0xfa000000;		// mouseMovedMessage in the high byte
	} else if ((e->kind == kEventMouseDown || e->kind == kEventMouseUp) && (button == 1 || button == 2)) {
		if (button == 2) r->modifiers |= controlKey;	// a contextual menu click
		r->what = e->kind == kEventMouseDown ? mouseDown : mouseUp;
	}
}

Boolean ConvertEventRefToEventRecord(EventRef e, EventRecord *r)
{
	if (!r) return false;
	if (!e) return r->what != nullEvent;
	r->what = nullEvent;
	r->message = 0;
	r->modifiers = 0;
	r->when = (UInt32)(e->time * 60 + 0.5);
	r->where = pointer();
	if (e->cls == kEventClassKeyboard) keyRecord(e, r);
	else if (e->cls == kEventClassMouse) mouseRecord(e, r);
	else if (e->cls == kEventClassApplication && (e->kind == kEventAppActivated || e->kind == kEventAppDeactivated)) {
		r->what = osEvt;
		r->message = e->kind == kEventAppActivated ? 0x1000001 : 0x1000000;	// suspend/resume
	}
	return r->what != nullEvent;
}

// SPDX-License-Identifier: BSD-2-Clause
// evprobe: what the Carbon Event Manager answers, without a window server.  Built against Apple's Carbon on a Mac and against
// our HIToolbox; the two transcripts are compared (test/run.sh).
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

// exported by HIToolbox, not declared for 64-bit programs
extern UInt32 GetEventAttributes(EventRef);
extern void RunApplicationEventLoop(void), QuitApplicationEventLoop(void);

#define P(...) printf(__VA_ARGS__)
#define ST(x) P("  %s -> %d\n", #x, (int)(x))

static const char *cc(UInt32 c)
{
	static char b[4][8]; static int n; char *s = b[n++ & 3];
	for (int i = 0; i < 4; i++) { char ch = c >> (24 - 8 * i); s[i] = ch >= 32 && ch < 127 ? ch : '.'; }
	s[4] = 0; return s;
}

static EventRef ev(UInt32 cls, UInt32 kind)
{
	EventRef e = NULL;
	OSStatus s = CreateEvent(NULL, cls, kind, 0, kEventAttributeNone, &e);
	if (s) P("  CreateEvent -> %d\n", (int)s);
	return e;
}

static UInt32 num(EventRef e)
{
	UInt32 v = 0;
	GetEventParameter(e, 'numb', typeUInt32, NULL, sizeof v, NULL, &v);
	return v;
}

static EventRef numbered(UInt32 n)
{
	EventRef e = ev('pear', n);
	SetEventParameter(e, 'numb', typeUInt32, sizeof n, &n);
	return e;
}

static void attributes(void)
{
	P("== events\n");
	EventRef e = NULL;
	ST(CreateEvent(NULL, 'pear', 7, 12.5, kEventAttributeUserEvent, &e));
	P("  class=%s kind=%u time=%.2f attrs=%u count=%lu\n", cc(GetEventClass(e)), (unsigned)GetEventKind(e), GetEventTime(e),
		(unsigned)GetEventAttributes(e), (unsigned long)GetEventRetainCount(e));
	EventRef r = RetainEvent(e);
	P("  retain same=%d count=%lu\n", r == e, (unsigned long)GetEventRetainCount(e));
	ReleaseEvent(e);
	ST(SetEventTime(e, 3.25));
	P("  time=%.2f\n", GetEventTime(e));
	EventRef z = ev('pear', 1);
	P("  time0 is now: %d\n", GetEventTime(z) > 0 && GetCurrentEventTime() - GetEventTime(z) < 1.0 && GetCurrentEventTime() - GetEventTime(z) >= 0);
	ReleaseEvent(z);
	SInt32 i = -5; SInt32 oi = 0; EventParamType at = 0; ByteCount as = 0;
	ST(SetEventParameter(e, 'numb', typeSInt32, sizeof i, &i));
	ST(GetEventParameter(e, 'numb', typeSInt32, &at, sizeof oi, &as, &oi));
	P("  value=%d type=%s size=%lu\n", (int)oi, cc(at), (unsigned long)as);
	at = 0; as = 0;
	ST(GetEventParameter(e, 'none', typeSInt32, &at, sizeof oi, &as, &oi));
	ST(GetEventParameter(e, 'numb', typeWildCard, &at, sizeof oi, &as, &oi));
	P("  wildcard type=%s size=%lu\n", cc(at), (unsigned long)as);
	ST(GetEventParameter(e, 'numb', typeSInt32, NULL, 0, &as, NULL));
	P("  size only=%lu\n", (unsigned long)as);
	SInt16 sh = 0; oi = 0;
	ST(GetEventParameter(e, 'numb', typeSInt32, NULL, sizeof sh, &as, &sh));
	P("  short buffer: size=%lu got=%d\n", (unsigned long)as, sh);
	Float32 f = 0; ST(GetEventParameter(e, 'numb', typeIEEE32BitFloatingPoint, &at, sizeof f, &as, &f)); P("  float=%.1f at=%s\n", f, cc(at));
	Float64 d = 0; ST(GetEventParameter(e, 'numb', typeIEEE64BitFloatingPoint, NULL, sizeof d, NULL, &d)); P("  double=%.1f\n", d);
	UInt32 u = 0; ST(GetEventParameter(e, 'numb', typeUInt32, NULL, sizeof u, NULL, &u));
	SInt64 q = 0; ST(GetEventParameter(e, 'numb', typeSInt64, NULL, sizeof q, NULL, &q)); P("  int64=%lld\n", q);
	SInt16 h = 0; ST(GetEventParameter(e, 'numb', typeSInt16, NULL, sizeof h, NULL, &h)); P("  int16=%d\n", h);
	Boolean bo = 0; ST(GetEventParameter(e, 'numb', typeBoolean, NULL, sizeof bo, NULL, &bo));
	char str[32] = {0}; ST(GetEventParameter(e, 'numb', typeUTF8Text, NULL, sizeof str, &as, str));
	HIPoint p = { 3.5, -2 }, op = { 0, 0 }; Point qd = { 0, 0 };
	ST(SetEventParameter(e, 'pnt ', typeHIPoint, sizeof p, &p));
	ST(GetEventParameter(e, 'pnt ', typeHIPoint, NULL, sizeof op, &as, &op)); P("  hipoint=%.1f,%.1f size=%lu\n", op.x, op.y, (unsigned long)as);
	ST(GetEventParameter(e, 'pnt ', typeQDPoint, &at, sizeof qd, &as, &qd)); P("  qdpoint h=%d v=%d at=%s\n", qd.h, qd.v, cc(at));
	i = 9; ST(SetEventParameter(e, 'numb', typeSInt32, sizeof i, &i));
	GetEventParameter(e, 'numb', typeSInt32, NULL, sizeof oi, NULL, &oi); P("  replaced=%d\n", (int)oi);
	ST(RemoveEventParameter(e, 'numb'));
	ST(RemoveEventParameter(e, 'numb'));
	ST(GetEventParameter(e, 'numb', typeSInt32, NULL, sizeof oi, NULL, &oi));
	ST(SetEventParameter(e, 'emp ', typeData, 0, NULL));
	ST(GetEventParameter(e, 'emp ', typeData, NULL, 0, &as, NULL)); P("  empty size=%lu\n", (unsigned long)as);
	SInt32 big = 42; SetEventParameter(e, 'numb', typeSInt32, sizeof big, &big);
	EventRef c = CopyEvent(e);
	P("  copy: same=%d class=%s kind=%u time=%.2f attrs=%u count=%lu", c == e, cc(GetEventClass(c)), (unsigned)GetEventKind(c), GetEventTime(c),
		(unsigned)GetEventAttributes(c), (unsigned long)GetEventRetainCount(c));
	oi = 0; GetEventParameter(c, 'numb', typeSInt32, NULL, sizeof oi, NULL, &oi); P(" param=%d\n", (int)oi);
	EventRef as2 = CopyEventAs(NULL, e, 'othr', 9);
	if (as2) {
		oi = 0; OSStatus gs = GetEventParameter(as2, 'numb', typeSInt32, NULL, sizeof oi, NULL, &oi);
		P("  copyAs: class=%s kind=%u param %d=%d\n", cc(GetEventClass(as2)), (unsigned)GetEventKind(as2), (int)gs, (int)oi);
		ReleaseEvent(as2);
	}
	ReleaseEvent(c);
	P("== coercions\n");
	i = 42; SetEventParameter(e, 'numb', typeSInt32, sizeof i, &i);
	u = 0; ST(GetEventParameter(e, 'numb', typeUInt32, NULL, sizeof u, NULL, &u)); P("  uint=%u\n", (unsigned)u);
	bo = 0; ST(GetEventParameter(e, 'numb', typeBoolean, NULL, sizeof bo, NULL, &bo));
	i = 1; SetEventParameter(e, 'numb', typeSInt32, sizeof i, &i);
	ST(GetEventParameter(e, 'numb', typeBoolean, NULL, sizeof bo, NULL, &bo)); P("  bool=%d\n", bo);
	i = -5; SetEventParameter(e, 'numb', typeSInt32, sizeof i, &i);
	memset(str, 0, sizeof str); as = 0; ST(GetEventParameter(e, 'numb', typeUTF8Text, &at, sizeof str, &as, str)); P("  utf8=%s size=%lu at=%s\n", str, (unsigned long)as, cc(at));
	at = 0; as = 0; ST(GetEventParameter(e, 'numb', typeWildCard, &at, 0, &as, NULL)); P("  query type=%s size=%lu\n", cc(at), (unsigned long)as);
	ST(GetEventParameter(e, 'numb', typeSInt32, NULL, 0, NULL, NULL));
	ST(GetEventParameter(e, 'numb', typeSInt32, NULL, 0, NULL, &oi));
	HIPoint p2 = { -2.7, 70000.5 }; SetEventParameter(e, 'pnt ', typeHIPoint, sizeof p2, &p2);
	ST(GetEventParameter(e, 'pnt ', typeQDPoint, NULL, sizeof qd, NULL, &qd)); P("  qdpoint h=%d v=%d\n", qd.h, qd.v);
	Point q2 = { 11, 12 }; SetEventParameter(e, 'pnt ', typeQDPoint, sizeof q2, &q2);
	ST(GetEventParameter(e, 'pnt ', typeHIPoint, &at, sizeof op, &as, &op)); P("  hipoint=%.1f,%.1f at=%s size=%lu\n", op.x, op.y, cc(at), (unsigned long)as);
	HISize sz = { 4, 5 }; SetEventParameter(e, 'siz ', typeHISize, sizeof sz, &sz);
	ST(GetEventParameter(e, 'siz ', typeHIPoint, NULL, sizeof op, NULL, &op));
	CFStringRef cs = CFSTR("x"), got = NULL; SetEventParameter(e, 'cfst', typeCFStringRef, sizeof cs, &cs);
	ST(GetEventParameter(e, 'cfst', typeCFStringRef, NULL, sizeof got, NULL, &got)); P("  same string=%d\n", got == cs);
	ST(SetEventParameter(NULL, 'numb', typeSInt32, sizeof i, &i));
	P("  null event: class=%u kind=%u\n", (unsigned)GetEventClass(NULL), (unsigned)GetEventKind(NULL));
	ReleaseEvent(e);
}

// ---- handlers ----
static const char *expect_names[] = { "app1", "app2", "disp1", "mon1" };
static OSStatus results[4];
static int callNext[4];

static OSStatus handler(EventHandlerCallRef ref, EventRef e, void *data)
{
	long i = (long)data;
	P("    %s kind=%u", expect_names[i], (unsigned)GetEventKind(e));
	EventTargetRef t = NULL;
	if (callNext[i]) {
		P(" next:\n");
		OSStatus s = CallNextEventHandler(ref, e);
		P("    %s next -> %d\n", expect_names[i], (int)s);
		if (callNext[i] == 2) return s;
	} else P("\n");
	(void)t;
	return results[i];
}

static OSStatus other(EventHandlerCallRef ref, EventRef e, void *data) { P("    other\n"); return noErr; }

static void send(const char *label, EventTargetRef t, UInt32 kind)
{
	EventRef e = ev('pear', kind);
	P("  %s:\n", label);
	OSStatus s = SendEventToEventTarget(e, t);
	P("  %s -> %d\n", label, (int)s);
	ReleaseEvent(e);
}

static void handlers(void)
{
	P("== handlers\n");
	EventTargetRef app = GetApplicationEventTarget(), disp = GetEventDispatcherTarget(), mon = GetEventMonitorTarget();
	P("  targets app=%d disp=%d mon=%d distinct=%d stable=%d\n", app != NULL, disp != NULL, mon != NULL, app != disp && disp != mon && app != mon, app == GetApplicationEventTarget());
	for (int i = 0; i < 4; i++) results[i] = eventNotHandledErr, callNext[i] = 0;
	const EventTypeSpec t12[] = { { 'pear', 1 }, { 'pear', 2 } }, t3[] = { { 'pear', 3 } };
	EventHandlerRef h1 = NULL, h2 = NULL, hd = NULL, hx = NULL;
	send("app, no handler", app, 1);
	ST(InstallEventHandler(app, handler, 2, t12, (void *)0, &h1));
	send("app, one, not handled", app, 1);
	results[0] = noErr; send("app, one, handled", app, 1);
	results[0] = -1234; send("app, one, error", app, 1);
	send("app, other kind", app, 9);
	results[0] = noErr;
	ST(InstallEventHandler(app, handler, 2, t12, (void *)1, &h2));
	results[1] = eventNotHandledErr; send("two, newest passes", app, 1);
	results[1] = noErr; send("two, newest handles", app, 1);
	results[1] = -77; send("two, newest errs", app, 1);
	results[1] = noErr; callNext[1] = 1; send("two, newest calls next then noErr", app, 1);
	results[0] = eventNotHandledErr; callNext[1] = 2; send("two, newest returns next's answer", app, 1);
	callNext[1] = 0; results[0] = noErr;
	ST(InstallEventHandler(app, handler, 2, t12, (void *)0, &hx));
	ST(InstallEventHandler(app, handler, 1, t3, (void *)0, &hx));
	ST(InstallEventHandler(app, other, 0, NULL, (void *)0, &hx));
	send("after other with no types", app, 1);
	results[1] = eventNotHandledErr;
	ST(AddEventTypesToHandler(h2, 1, t3));
	send("added type", app, 3);
	ST(RemoveEventTypesFromHandler(h2, 1, t3));
	send("removed type", app, 3);
	ST(RemoveEventTypesFromHandler(h2, 1, t3));
	ST(AddEventTypesToHandler(h2, 2, t12));
	ST(RemoveEventTypesFromHandler(h2, 1, t12));
	send("kind 1 after add twice, remove once", app, 1);
	ST(AddEventTypesToHandler(h2, 1, t12));
	ST(InstallEventHandler(disp, handler, 2, t12, (void *)2, &hd));
	results[2] = eventNotHandledErr; send("disp handler, send to disp", disp, 1);
	send("disp handler, send to app", app, 1);
	results[2] = noErr; send("disp handles, send to disp", disp, 1);
	ST(RemoveEventHandler(hd));
	send("disp without handler", disp, 1);
	EventHandlerRef hm = NULL;
	ST(InstallEventHandler(mon, handler, 2, t12, (void *)3, &hm));
	send("monitor installed, send to app", app, 1);
	results[3] = noErr; send("send to monitor", mon, 1);
	ST(RemoveEventHandler(hm));
	EventRef e = ev('pear', 1);
	results[0] = noErr; results[1] = noErr;
	P("  options:\n");
	ST(SendEventToEventTargetWithOptions(e, disp, kEventTargetDontPropagate));
	ST(SendEventToEventTargetWithOptions(e, app, kEventTargetSendToAllHandlers));
	results[1] = eventNotHandledErr; results[0] = eventNotHandledErr;
	ST(SendEventToEventTargetWithOptions(e, app, kEventTargetSendToAllHandlers));
	results[1] = noErr; results[0] = eventNotHandledErr;
	ST(SendEventToEventTargetWithOptions(e, app, kEventTargetSendToAllHandlers));
	results[1] = eventNotHandledErr; results[0] = noErr;
	ST(SendEventToEventTargetWithOptions(e, app, kEventTargetSendToAllHandlers));
	results[1] = -77; results[0] = noErr;
	ST(SendEventToEventTargetWithOptions(e, app, kEventTargetSendToAllHandlers));
	results[1] = noErr; results[0] = -77;
	ST(SendEventToEventTargetWithOptions(e, app, kEventTargetSendToAllHandlers));
	ST(SendEventToEventTarget(NULL, app));
	ST(SendEventToEventTarget(e, NULL));
	ReleaseEvent(e);
	ST(RemoveEventHandler(h2));
	results[0] = noErr; send("after removing the newest", app, 1);
	ST(RemoveEventHandler(h1));
	send("after removing all but other", app, 1);
}

// ---- queue ----
static Boolean isKind(EventRef e, void *k) { return GetEventKind(e) == (UInt32)(long)k; }

static void drain(const char *label, EventQueueRef q)
{
	P("  %s: count=%lu order", label, (unsigned long)GetNumEventsInQueue(q));
	EventRef e;
	const EventTypeSpec any[] = { { 'pear', 1 }, { 'pear', 2 }, { 'pear', 3 }, { 'pear', 4 }, { 'pear', 5 }, { 'pear', 6 } };
	while (ReceiveNextEvent(6, any, kEventDurationNoWait, true, &e) == noErr) { P(" %u", (unsigned)num(e)); ReleaseEvent(e); }
	P("\n");
}

static void queue(void)
{
	P("== queue\n");
	EventQueueRef q = GetCurrentEventQueue();
	P("  main=current=%d loop main=current=%d\n", q == GetMainEventQueue(), GetMainEventLoop() == GetCurrentEventLoop());
	// the first receive of a process brings in events of the system's own: take them out before counting
	EventRef w;
	while (ReceiveNextEvent(0, NULL, 0.3, true, &w) == noErr) ReleaseEvent(w);
	FlushEventQueue(q);
	for (UInt32 k = 1; k <= 6; k++) {
		const EventPriority pr[] = { kEventPriorityStandard, kEventPriorityLow, kEventPriorityHigh, kEventPriorityStandard, kEventPriorityHigh, kEventPriorityLow };
		w = numbered(k); PostEventToQueue(q, w, pr[k - 1]); ReleaseEvent(w);
	}
	P("  any type order:");
	while (ReceiveNextEvent(0, NULL, 0, true, &w) == noErr) { P(" %u", (unsigned)num(w)); ReleaseEvent(w); }
	P("\n");
	EventRef e = numbered(1);
	ST(PostEventToQueue(q, e, kEventPriorityStandard));
	P("  count after post=%lu queued=%lu\n", (unsigned long)GetEventRetainCount(e), (unsigned long)GetNumEventsInQueue(q));
	ST(PostEventToQueue(q, e, kEventPriorityStandard));
	ReleaseEvent(e);
	const struct { UInt32 n; EventPriority p; } post[] = { { 2, kEventPriorityLow }, { 3, kEventPriorityHigh }, { 4, kEventPriorityStandard }, { 5, kEventPriorityHigh }, { 6, kEventPriorityLow } };
	for (int i = 0; i < 5; i++) { e = numbered(post[i].n); PostEventToQueue(q, e, post[i].p); ReleaseEvent(e); }
	EventRef f = FindSpecificEventInQueue(q, isKind, (void *)4);
	P("  find 4: %d count=%lu queued=%lu\n", f ? (int)num(f) : -1, f ? (unsigned long)GetEventRetainCount(f) : 0, (unsigned long)GetNumEventsInQueue(q));
	P("  find 9: %s\n", FindSpecificEventInQueue(q, isKind, (void *)9) ? "found" : "(null)");
	const EventTypeSpec t[] = { { 'pear', 3 }, { 'pear', 4 } };
	EventRef g = NULL;
	ST(ReceiveNextEvent(2, t, 0, false, &g));
	P("  peek=%d count=%lu queued=%lu\n", (int)num(g), (unsigned long)GetEventRetainCount(g), (unsigned long)GetNumEventsInQueue(q));
	ST(ReceiveNextEvent(2, t, 0, true, &g));
	P("  pull=%d count=%lu queued=%lu\n", (int)num(g), (unsigned long)GetEventRetainCount(g), (unsigned long)GetNumEventsInQueue(q));
	ReleaseEvent(g);
	ST(RemoveEventFromQueue(q, f));
	ST(RemoveEventFromQueue(q, f));
	const EventTypeSpec five[] = { { 'pear', 5 } };
	ST(FlushEventsMatchingListFromQueue(q, 1, five));
	ST(FlushSpecificEventsFromQueue(q, isKind, (void *)6));
	drain("rest", q);
	e = numbered(1); PostEventToQueue(q, e, kEventPriorityStandard); ReleaseEvent(e);
	ST(FlushEventQueue(q));
	P("  queued=%lu\n", (unsigned long)GetNumEventsInQueue(q));
	double t0 = CFAbsoluteTimeGetCurrent();
	g = (EventRef)1;
	ST(ReceiveNextEvent(2, t, 0.3, true, &g));
	P("  waited=%d\n", CFAbsoluteTimeGetCurrent() - t0 > 0.25);
	ST(ReceiveNextEvent(2, t, kEventDurationNoWait, true, &g));
}

// ---- loop and timers ----
static int fired;
static EventLoopTimerRef timer;
static void tick(EventLoopTimerRef t, void *d)
{
	fired++;
	if (fired == 3 && d) QuitEventLoop(GetCurrentEventLoop());
}

static OSStatus quitter(EventHandlerCallRef ref, EventRef e, void *d)
{
	P("    handler got %u\n", (unsigned)GetEventKind(e));
	if (GetEventKind(e) == 2) QuitApplicationEventLoop();
	return noErr;
}

static void postQuit(EventLoopTimerRef t, void *d)
{
	for (UInt32 k = 1; k <= 2; k++) { EventRef e = numbered(k); PostEventToQueue(GetMainEventQueue(), e, kEventPriorityStandard); ReleaseEvent(e); }
}

static void loops(void)
{
	P("== loop\n");
	EventLoopRef l = GetCurrentEventLoop();
	ST(RunCurrentEventLoop(0.2));
	ST(InstallEventLoopTimer(l, 0.05, 0.05, tick, (void *)1, &timer));
	ST(RunCurrentEventLoop(2.0));
	P("  fired=%d\n", fired);
	ST(RemoveEventLoopTimer(timer));
	fired = 0;
	ST(InstallEventLoopTimer(l, 0.05, 0, tick, NULL, &timer));
	RunCurrentEventLoop(0.3);
	P("  one shot fired=%d\n", fired);
	ST(SetEventLoopTimerNextFireTime(timer, 0.05));
	RunCurrentEventLoop(0.3);
	P("  rearmed fired=%d\n", fired);
	ST(RemoveEventLoopTimer(timer));
	const EventTypeSpec t[] = { { 'pear', 1 }, { 'pear', 2 } };
	EventHandlerRef h = NULL;
	InstallEventHandler(GetApplicationEventTarget(), quitter, 2, t, NULL, &h);
	EventLoopTimerRef p = NULL;
	InstallEventLoopTimer(GetMainEventLoop(), 0.05, 0, postQuit, NULL, &p);
	RunApplicationEventLoop();
	P("  application loop returned\n");
	RemoveEventLoopTimer(p);
	RemoveEventHandler(h);
}

int main(void)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	alarm(60);
	attributes();
	handlers();
	queue();
	loops();
	P("done\n");
	return 0;
}

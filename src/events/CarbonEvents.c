// SPDX-License-Identifier: BSD-2-Clause
// The Carbon Event Manager of HIToolbox: events, targets and handlers, queues, loops and timers.  No window server events yet.
// Behaviour measured on macOS 26.7.2 (test/evprobe.c, test/apple/evprobe-vm.txt) and read from the decompiled GetEventParameter.
#include <mach/mach_time.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "Targets.h"

#define LOCK() pthread_mutex_lock(&lock)
#define UNLOCK() pthread_mutex_unlock(&lock)
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// ---- events ----
struct param {
	struct param *next;
	OSType name, type;
	size_t size;
	unsigned char data[];
};

struct OpaqueEventRef {
	UInt32 cls, kind, attributes, refs;
	EventTime time;
	struct param *params;
	struct OpaqueEventQueueRef *queue;	// not NULL while posted
	struct OpaqueEventRef *next;		// in the queue
	EventPriority priority;
};

EventTime GetCurrentEventTime(void)
{
	static mach_timebase_info_data_t tb;
	if (!tb.denom) mach_timebase_info(&tb);
	return (double)mach_absolute_time() * tb.numer / tb.denom / 1e9;
}

OSStatus CreateEvent(CFAllocatorRef allocator, UInt32 cls, UInt32 kind, EventTime when, EventAttributes attributes, EventRef *out)
{
	(void)allocator;
	if (!out) return paramErr;
	EventRef e = calloc(1, sizeof *e);
	if (!e) return memFullErr;
	e->cls = cls; e->kind = kind; e->attributes = attributes; e->refs = 1;
	e->time = when ? when : GetCurrentEventTime();
	*out = e;
	return noErr;
}

EventRef RetainEvent(EventRef e)
{
	if (e) __atomic_add_fetch(&e->refs, 1, __ATOMIC_RELAXED);
	return e;
}

void ReleaseEvent(EventRef e)
{
	if (!e || __atomic_sub_fetch(&e->refs, 1, __ATOMIC_ACQ_REL)) return;
	for (struct param *p = e->params, *n; p; p = n) n = p->next, free(p);
	free(e);
}

ItemCount GetEventRetainCount(EventRef e) { return e ? e->refs : 0; }
UInt32 GetEventClass(EventRef e) { return e ? e->cls : 0; }
UInt32 GetEventKind(EventRef e) { return e ? e->kind : 0; }
EventTime GetEventTime(EventRef e) { return e ? e->time : 0; }
UInt32 GetEventAttributes(EventRef e) { return e ? e->attributes : 0; }

OSStatus SetEventTime(EventRef e, EventTime t)
{
	if (!e) return paramErr;
	e->time = t;
	return noErr;
}

static struct param **findParam(EventRef e, OSType name)
{
	struct param **p = &e->params;
	while (*p && (*p)->name != name) p = &(*p)->next;
	return p;
}

OSStatus SetEventParameter(EventRef e, EventParamName name, EventParamType type, ByteCount size, const void *data)
{
	if (!e || !size || !data) return paramErr;
	struct param *p = malloc(sizeof *p + size);
	if (!p) return memFullErr;
	p->name = name; p->type = type; p->size = size;
	memcpy(p->data, data, size);
	struct param **at = findParam(e, name), *old = *at;
	p->next = old ? old->next : NULL;
	*at = p;
	free(old);
	return noErr;
}

OSStatus RemoveEventParameter(EventRef e, EventParamName name)
{
	if (!e) return paramErr;
	struct param **at = findParam(e, name), *old = *at;
	if (old) *at = old->next, free(old);
	return noErr;
}

OSStatus GetEventParameter(EventRef e, EventParamName name, EventParamType desired, EventParamType *actualType,
	ByteCount bufferSize, ByteCount *actualSize, void *data)
{
	if (!e || (!actualType && !actualSize && !data) || (data && (desired == typeWildCard || !bufferSize))) return paramErr;
	struct param *p = *findParam(e, name);
	if (!p) return eventParameterNotFoundErr;

	const void *bytes = p->data;
	size_t size = p->size;
	EventParamType type = p->type;
	AEDesc desc = { typeNull, NULL };
	unsigned char point[sizeof(HIPoint)];
	if (desired != typeWildCard && desired != type) {
		// the two point types are HIToolbox's own; everything else is the Apple Event Manager's coercion
		if (type == typeHIPoint && desired == typeQDPoint && size == sizeof(HIPoint)) {
			HIPoint h; memcpy(&h, p->data, sizeof h);
			Point q = { .v = (short)(int)h.y, .h = (short)(int)h.x };
			memcpy(point, &q, size = sizeof q);
			bytes = point;
		} else if (type == typeQDPoint && desired == typeHIPoint && size == sizeof(Point)) {
			Point q; memcpy(&q, p->data, sizeof q);
			HIPoint h = { q.h, q.v };
			memcpy(point, &h, size = sizeof h);
			bytes = point;
		} else {
			if (AECoercePtr(type, p->data, size, desired, &desc) != noErr) return errAECoercionFail;
			size = AEGetDescDataSize(&desc);
			bytes = NULL;
		}
		type = desired;
	}
	if (actualType) *actualType = type;
	if (actualSize) *actualSize = size;
	if (data) {
		size_t n = size < bufferSize ? size : bufferSize;
		if (bytes) memcpy(data, bytes, n);
		else AEGetDescData(&desc, data, n);
	}
	AEDisposeDesc(&desc);
	return noErr;
}

EventRef CopyEventAs(CFAllocatorRef allocator, EventRef e, UInt32 cls, UInt32 kind)
{
	EventRef c = NULL;
	if (!e || CreateEvent(allocator, cls, kind, e->time, e->attributes, &c)) return NULL;
	c->time = e->time;
	struct param **tail = &c->params;
	for (struct param *p = e->params; p; p = p->next) {
		struct param *q = malloc(sizeof *q + p->size);
		if (!q) break;
		memcpy(q, p, sizeof *p + p->size);
		q->next = NULL;
		*tail = q;
		tail = &q->next;
	}
	return c;
}

EventRef CopyEvent(EventRef e) { return e ? CopyEventAs(NULL, e, e->cls, e->kind) : NULL; }

// ---- targets and handlers ----
struct OpaqueEventHandlerRef {
	struct OpaqueEventHandlerRef *next;
	EventTargetRef target;
	EventHandlerUPP proc;
	void *userData;
	EventTypeSpec *types;
	ItemCount count;
	UInt32 refs;				// the target's, and one per dispatch in flight
	Boolean removed;
};

static struct OpaqueEventTargetRef application, dispatcher = { .parent = &application, .forwards = true }, monitor;

EventTargetRef GetApplicationEventTarget(void) { return &application; }
EventTargetRef GetEventDispatcherTarget(void) { return &dispatcher; }
EventTargetRef GetEventMonitorTarget(void) { return &monitor; }

static OSStatus addTypes(EventHandlerRef h, ItemCount n, const EventTypeSpec *list)
{
	if (!n) return noErr;
	EventTypeSpec *t = realloc(h->types, (h->count + n) * sizeof *t);
	if (!t) return memFullErr;
	memcpy(t + h->count, list, n * sizeof *t);
	h->types = t;
	h->count += n;
	return noErr;
}

OSStatus InstallEventHandler(EventTargetRef target, EventHandlerUPP proc, ItemCount n, const EventTypeSpec *list, void *userData, EventHandlerRef *out)
{
	if (!target || !proc || (n && !list)) return paramErr;
	LOCK();
	for (EventHandlerRef h = target->handlers; h; h = h->next)
		if (h->proc == proc && h->userData == userData) { UNLOCK(); return eventHandlerAlreadyInstalledErr; }
	EventHandlerRef h = calloc(1, sizeof *h);
	if (!h || addTypes(h, n, list)) { UNLOCK(); free(h); return memFullErr; }
	h->target = target; h->proc = proc; h->userData = userData; h->refs = 1;
	h->next = target->handlers;
	target->handlers = h;
	UNLOCK();
	if (out) *out = h;
	return noErr;
}

static void releaseHandler(EventHandlerRef h)	// locked
{
	if (--h->refs) return;
	free(h->types);
	free(h);
}

void HITargetRemoveHandlers(EventTargetRef target)
{
	while (target->handlers) RemoveEventHandler(target->handlers);
}

OSStatus RemoveEventHandler(EventHandlerRef h)
{
	if (!h) return paramErr;
	LOCK();
	struct OpaqueEventHandlerRef **at = &h->target->handlers;
	while (*at && *at != h) at = &(*at)->next;
	if (*at) {
		*at = h->next;
		h->removed = true;
		releaseHandler(h);
	}
	UNLOCK();
	return noErr;
}

OSStatus AddEventTypesToHandler(EventHandlerRef h, ItemCount n, const EventTypeSpec *list)
{
	if (!h || (n && !list)) return paramErr;
	LOCK();
	OSStatus s = addTypes(h, n, list);
	UNLOCK();
	return s;
}

// one instance per type given: a type added twice stays after one removal
OSStatus RemoveEventTypesFromHandler(EventHandlerRef h, ItemCount n, const EventTypeSpec *list)
{
	if (!h || (n && !list)) return paramErr;
	LOCK();
	for (ItemCount i = 0; i < n; i++)
		for (ItemCount j = 0; j < h->count; j++)
			if (h->types[j].eventClass == list[i].eventClass && h->types[j].eventKind == list[i].eventKind) {
				memmove(h->types + j, h->types + j + 1, (h->count - j - 1) * sizeof *h->types);
				h->count--;
				break;
			}
	UNLOCK();
	return noErr;
}

static Boolean wants(EventHandlerRef h, EventRef e)
{
	for (ItemCount i = 0; i < h->count; i++)
		if (h->types[i].eventClass == e->cls && h->types[i].eventKind == e->kind) return true;
	return false;
}

// the handlers an event goes through, newest first; what CallNextEventHandler walks
struct OpaqueEventHandlerCallRef {
	EventHandlerRef *chain;
	size_t count, at, reached;		// at: the next one to call; reached: past the furthest one called
};

// the handlers of a target and of those above it that want the event
static size_t collect(EventTargetRef t, EventRef e, OptionBits options, EventHandlerRef *out)	// locked
{
	size_t n = 0;
	while (t) {
		for (EventHandlerRef h = t->handlers; h; h = h->next)
			if (wants(h, e)) {
				if (out) h->refs++, out[n] = h;
				n++;
			}
		t = t->forwards || !(options & kEventTargetDontPropagate) ? t->parent : NULL;
	}
	return n;
}

static OSStatus callFrom(struct OpaqueEventHandlerCallRef *c, size_t i, EventRef e)
{
	for (; i < c->count; i++) {
		EventHandlerRef h = c->chain[i];
		if (h->removed) continue;
		c->at = i + 1;
		if (c->reached < i + 1) c->reached = i + 1;
		OSStatus s = h->proc(c, e, h->userData);
		if (s != eventNotHandledErr) return s;
		if (c->reached > i + 1) i = c->reached - 1;	// those it called itself are not called again
	}
	return eventNotHandledErr;
}

OSStatus CallNextEventHandler(EventHandlerCallRef ref, EventRef e)
{
	if (!ref || !e) return paramErr;
	size_t here = ref->at;
	OSStatus s = callFrom(ref, here, e);
	ref->at = here;
	return s;
}

OSStatus SendEventToEventTargetWithOptions(EventRef e, EventTargetRef target, OptionBits options)
{
	if (!target) return paramErr;
	if (!e) return eventNotHandledErr;
	LOCK();
	size_t n = collect(target, e, options, NULL);
	EventHandlerRef chain[n ? n : 1];
	collect(target, e, options, chain);
	UNLOCK();
	struct OpaqueEventHandlerCallRef ref = { chain, n, 0, 0 };
	OSStatus r = eventNotHandledErr;
	if (options & kEventTargetSendToAllHandlers) {
		for (size_t i = 0; i < n; i++) {
			if (chain[i]->removed) continue;
			ref.at = i + 1;
			OSStatus s = chain[i]->proc(&ref, e, chain[i]->userData);
			// the first error wins, else handled by any is handled
			if (s != eventNotHandledErr && (r == eventNotHandledErr || r == noErr)) r = s;
		}
	} else
		r = callFrom(&ref, 0, e);
	LOCK();
	for (size_t i = 0; i < n; i++) releaseHandler(chain[i]);
	UNLOCK();
	return r;
}

OSStatus SendEventToEventTarget(EventRef e, EventTargetRef target) { return SendEventToEventTargetWithOptions(e, target, 0); }

// ---- queues and loops: one of each per thread ----
struct OpaqueEventQueueRef {
	EventRef first;				// highest priority first, in posting order within one
	CFRunLoopRef runLoop;
	CFRunLoopSourceRef wake;		// also keeps the run loop from having nothing to wait for
	UInt32 quits;				// QuitEventLoop calls not yet taken by a waiting call
	Boolean quitApplication;
};
struct OpaqueEventLoopRef { struct OpaqueEventQueueRef queue; };

static void nothing(void *info) { (void)info; }

static EventLoopRef newLoop(CFRunLoopRef rl)
{
	EventLoopRef l = calloc(1, sizeof *l);
	CFRunLoopSourceContext c = { .info = l, .perform = nothing };
	l->queue.runLoop = (CFRunLoopRef)CFRetain(rl);
	l->queue.wake = CFRunLoopSourceCreate(NULL, 0, &c);
	CFRunLoopAddSource(rl, l->queue.wake, kCFRunLoopCommonModes);
	return l;
}

static EventLoopRef mainLoop;
static pthread_key_t loopKey;
static void makeMain(void)
{
	pthread_key_create(&loopKey, NULL);
	mainLoop = newLoop(CFRunLoopGetMain());
}

EventLoopRef GetMainEventLoop(void)
{
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	pthread_once(&once, makeMain);
	return mainLoop;
}

EventLoopRef GetCurrentEventLoop(void)
{
	EventLoopRef m = GetMainEventLoop();
	if (pthread_main_np()) return m;
	EventLoopRef l = pthread_getspecific(loopKey);
	if (!l) pthread_setspecific(loopKey, l = newLoop(CFRunLoopGetCurrent()));
	return l;
}

EventQueueRef GetMainEventQueue(void) { return &GetMainEventLoop()->queue; }
EventQueueRef GetCurrentEventQueue(void) { return &GetCurrentEventLoop()->queue; }
CFTypeRef GetCFRunLoopFromEventLoop(EventLoopRef l) { return l ? l->queue.runLoop : NULL; }

static void wake(EventQueueRef q)
{
	CFRunLoopSourceSignal(q->wake);
	CFRunLoopWakeUp(q->runLoop);
}

OSStatus PostEventToQueue(EventQueueRef q, EventRef e, EventPriority priority)
{
	if (!q || !e) return paramErr;
	LOCK();
	if (e->queue) { UNLOCK(); return eventAlreadyPostedErr; }
	EventRef *at = &q->first;
	while (*at && (*at)->priority >= priority) at = &(*at)->next;
	RetainEvent(e);
	e->queue = q; e->priority = priority; e->next = *at;
	*at = e;
	UNLOCK();
	wake(q);
	return noErr;
}

// takes it out of its queue; the queue's reference passes to the caller
static void unlinkEvent(EventRef *at)	// locked
{
	EventRef e = *at;
	*at = e->next;
	e->next = NULL;
	e->queue = NULL;
}

static EventRef *match(EventQueueRef q, ItemCount n, const EventTypeSpec *list)	// locked
{
	for (EventRef *at = &q->first; *at; at = &(*at)->next) {
		if (!n || !list) return at;
		for (ItemCount i = 0; i < n; i++)
			if (list[i].eventClass == (*at)->cls && list[i].eventKind == (*at)->kind) return at;
	}
	return NULL;
}

OSStatus ReceiveNextEvent(ItemCount n, const EventTypeSpec *list, EventTimeout timeout, Boolean pull, EventRef *out)
{
	EventQueueRef q = GetCurrentEventQueue();
	double end = timeout == kEventDurationForever ? 1e300 : GetCurrentEventTime() + timeout;
	Boolean ran = false;
	for (;;) {
		LOCK();
		EventRef *at = match(q, n, list);
		if (at) {
			EventRef e = *at;
			if (pull) unlinkEvent(at);
			UNLOCK();
			if (out) *out = e;
			else if (pull) ReleaseEvent(e);
			return noErr;
		}
		if (q->quits) { q->quits--; UNLOCK(); return eventLoopQuitErr; }
		UNLOCK();
		double left = end - GetCurrentEventTime();
		// at least one pass of the run loop, also with no time to wait
		if (left <= 0 && ran) return eventLoopTimedOutErr;
		CFRunLoopRunInMode(kCFRunLoopDefaultMode, left < 0 ? 0 : left > 1e9 ? 1e9 : left, true);
		ran = true;
	}
}

OSStatus RunCurrentEventLoop(EventTimeout timeout)
{
	EventQueueRef q = GetCurrentEventQueue();
	double end = timeout == kEventDurationForever ? 1e300 : GetCurrentEventTime() + timeout;
	for (;;) {
		LOCK();
		if (q->quits) { q->quits--; UNLOCK(); return eventLoopQuitErr; }
		UNLOCK();
		double left = end - GetCurrentEventTime();
		if (left <= 0) return eventLoopTimedOutErr;
		CFRunLoopRunInMode(kCFRunLoopDefaultMode, left > 1e9 ? 1e9 : left, true);
	}
}

OSStatus QuitEventLoop(EventLoopRef l)
{
	if (!l) return paramErr;
	LOCK();
	l->queue.quits++;
	UNLOCK();
	wake(&l->queue);
	return noErr;
}

void RunApplicationEventLoop(void)
{
	EventQueueRef q = GetMainEventQueue();
	Boolean outer = q->quitApplication;
	q->quitApplication = false;
	while (!q->quitApplication) {
		EventRef e = NULL;
		OSStatus s = ReceiveNextEvent(0, NULL, kEventDurationForever, true, &e);
		if (s == eventLoopQuitErr) continue;
		if (s) break;
		SendEventToEventTarget(e, &dispatcher);
		ReleaseEvent(e);
	}
	q->quitApplication = outer;
}

void QuitApplicationEventLoop(void)
{
	GetMainEventQueue()->quitApplication = true;
	QuitEventLoop(GetMainEventLoop());
}

ItemCount GetNumEventsInQueue(EventQueueRef q)
{
	ItemCount n = 0;
	LOCK();
	for (EventRef e = q ? q->first : NULL; e; e = e->next) n++;
	UNLOCK();
	return n;
}

EventRef FindSpecificEventInQueue(EventQueueRef q, EventComparatorUPP compare, void *data)
{
	EventRef e;
	LOCK();
	for (e = q ? q->first : NULL; e && compare && !compare(e, data); e = e->next) {}
	UNLOCK();
	return e;
}

OSStatus RemoveEventFromQueue(EventQueueRef q, EventRef e)
{
	if (!q || !e) return paramErr;
	LOCK();
	EventRef *at = &q->first;
	while (*at && *at != e) at = &(*at)->next;
	if (*at) unlinkEvent(at);
	else e = NULL;
	UNLOCK();
	if (!e) return eventNotInQueueErr;
	ReleaseEvent(e);
	return noErr;
}

static OSStatus flush(EventQueueRef q, ItemCount n, const EventTypeSpec *list, EventComparatorUPP compare, void *data)
{
	if (!q) return paramErr;
	EventRef gone = NULL;
	LOCK();
	for (EventRef *at = &q->first; *at;) {
		EventRef e = *at;
		Boolean take = !list && !compare;
		for (ItemCount i = 0; list && i < n; i++) take |= list[i].eventClass == e->cls && list[i].eventKind == e->kind;
		if (compare) take = compare(e, data);
		if (!take) { at = &e->next; continue; }
		unlinkEvent(at);
		e->next = gone;
		gone = e;
	}
	UNLOCK();
	for (EventRef e = gone, next; e; e = next) next = e->next, e->next = NULL, ReleaseEvent(e);
	return noErr;
}

OSStatus FlushEventQueue(EventQueueRef q) { return flush(q, 0, NULL, NULL, NULL); }
OSStatus FlushEventsMatchingListFromQueue(EventQueueRef q, ItemCount n, const EventTypeSpec *list) { return list ? flush(q, n, list, NULL, NULL) : paramErr; }
OSStatus FlushSpecificEventsFromQueue(EventQueueRef q, EventComparatorUPP compare, void *data) { return compare ? flush(q, 0, NULL, compare, data) : paramErr; }

// ---- timers ----
struct __EventLoopTimer {
	CFRunLoopTimerRef timer;
	CFRunLoopRef runLoop;
	EventLoopTimerUPP proc;
	void *data;
};

#define NEVER 1e10	// a one shot timer stays armable after it fired: a repeating CF timer with an interval never reached

static void fire(CFRunLoopTimerRef t, void *info)
{
	(void)t;
	EventLoopTimerRef timer = info;
	timer->proc(timer, timer->data);
}

static CFAbsoluteTime after(EventTimerInterval delay) { return CFAbsoluteTimeGetCurrent() + (delay < 0 ? NEVER : delay); }

OSStatus InstallEventLoopTimer(EventLoopRef l, EventTimerInterval delay, EventTimerInterval interval, EventLoopTimerUPP proc, void *data, EventLoopTimerRef *out)
{
	if (!l || !proc || !out) return paramErr;
	EventLoopTimerRef t = calloc(1, sizeof *t);
	if (!t) return memFullErr;
	CFRunLoopTimerContext c = { .info = t };
	t->proc = proc; t->data = data;
	t->runLoop = l->queue.runLoop;
	t->timer = CFRunLoopTimerCreate(NULL, after(delay), interval > 0 ? interval : NEVER, 0, 0, fire, &c);
	CFRunLoopAddTimer(t->runLoop, t->timer, kCFRunLoopCommonModes);
	*out = t;
	return noErr;
}

OSStatus SetEventLoopTimerNextFireTime(EventLoopTimerRef t, EventTimerInterval delay)
{
	if (!t) return paramErr;
	CFRunLoopTimerSetNextFireDate(t->timer, after(delay));
	CFRunLoopWakeUp(t->runLoop);
	return noErr;
}

OSStatus RemoveEventLoopTimer(EventLoopTimerRef t)
{
	if (!t) return paramErr;
	CFRunLoopTimerInvalidate(t->timer);
	CFRelease(t->timer);
	free(t);
	return noErr;
}

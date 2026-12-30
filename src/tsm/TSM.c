// SPDX-License-Identifier: BSD-2-Clause
// TSM documents: what an application tells the Text Services Manager about its text areas, which one is active and the
// properties each keeps.  No input method runs yet, so there is never an inline session to fix.
// Behaviour measured on macOS 26.7.2 (test/tsmprobe.c, test/apple/tsmprobe-vm.txt) and read from the decompiled
// NewTSMDocument and TSM*DocumentProperty.
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "tsmdecls.h"

enum {
	tagRefcon = 'refc', tagInputWindow = 'uswm', tagUnicodeWindow = 'dpub', tagTextService = 'tsvc', tagUnicode = 'udoc',
	tagEnabledSources = 'enis', tagInputSource = 'inis', tagFixed = 'tmTE',
};

struct property {
	struct property *next;
	OSType tag;
	UInt32 size;
	unsigned char data[];
};

// a deleted document stays here: Apple still takes property calls for one
struct document {
	struct document *next;
	Boolean deleted;
	struct property *properties;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct document *documents, *active, standard;	// standard: the default document, for a NULL id
#define LOCK() pthread_mutex_lock(&lock)
#define UNLOCK() pthread_mutex_unlock(&lock)

static struct document *known(TSMDocumentID id)	// locked
{
	for (struct document *d = documents; d; d = d->next)
		if ((TSMDocumentID)d == id) return d;
	return NULL;
}

static struct document *live(TSMDocumentID id)	// locked
{
	struct document *d = known(id);
	return d && !d->deleted ? d : NULL;
}

static struct property **find(struct document *d, OSType tag)
{
	struct property **p = &d->properties;
	while (*p && (*p)->tag != tag) p = &(*p)->next;
	return p;
}

static Boolean holdsObject(OSType tag) { return tag == tagEnabledSources || tag == tagInputSource; }

static void drop(struct document *d, OSType tag)
{
	struct property **at = find(d, tag), *old = *at;
	if (!old) return;
	*at = old->next;
	if (holdsObject(tag)) {
		CFTypeRef cf;
		memcpy(&cf, old->data, sizeof cf);
		CFRelease(cf);
	}
	free(old);
}

static OSStatus put(struct document *d, OSType tag, UInt32 size, const void *data)
{
	struct property *p = malloc(sizeof *p + size);
	if (!p) return memFullErr;
	p->tag = tag;
	p->size = size;
	memcpy(p->data, data, size);
	drop(d, tag);
	p->next = d->properties;
	d->properties = p;
	return noErr;
}

OSErr NewTSMDocument(SInt16 n, InterfaceTypeList types, TSMDocumentID *out, SRefCon refcon)
{
	*out = NULL;		// Apple's writes here before anything else, and crashes on NULL too
	if (n <= 0) return tsmUnsupportedTypeErr;
	const OSType *list = types;
	Boolean service = false, unicode = false;
	for (int i = 0; i < n; i++) {
		if (list[i] == tagTextService) service = true;
		if (list[i] == tagUnicode) unicode = true;
	}
	if (!service && !unicode) return tsmUnsupportedTypeErr;
	struct document *d = calloc(1, sizeof *d);
	if (!d) return memFullErr;
	const UInt32 zero = 0;
	for (int i = 0; i < n; i++) put(d, list[i], sizeof zero, &zero);
	if (unicode) put(d, tagUnicodeWindow, sizeof zero, &zero);
	put(d, tagRefcon, sizeof refcon, &refcon);
	LOCK();
	d->next = documents;
	documents = d;
	UNLOCK();
	*out = (TSMDocumentID)d;
	return noErr;
}

#define DOCUMENT(d, id) \
	LOCK(); \
	struct document *d = live(id); \
	if (!d) { UNLOCK(); return tsmInvalidDocIDErr; }

OSErr DeleteTSMDocument(TSMDocumentID id)
{
	DOCUMENT(d, id);
	if (active == d) active = NULL;
	d->deleted = true;
	while (d->properties) drop(d, d->properties->tag);
	UNLOCK();
	return noErr;
}

OSErr ActivateTSMDocument(TSMDocumentID id)
{
	DOCUMENT(d, id);
	active = d;
	UNLOCK();
	return noErr;
}

OSErr DeactivateTSMDocument(TSMDocumentID id)
{
	DOCUMENT(d, id);
	if (active == d) active = NULL;
	UNLOCK();
	return noErr;
}

OSErr FixTSMDocument(TSMDocumentID id)
{
	DOCUMENT(d, id);
	const OSErr status = active == d ? noErr : tsmDocNotActiveErr;
	UNLOCK();
	return status;
}

TSMDocumentID TSMGetActiveDocument(void)
{
	LOCK();
	struct document *d = active;
	UNLOCK();
	return (TSMDocumentID)d;
}

static OSStatus inputWindow(struct document *d, Boolean use)
{
	const UInt32 zero = 0;
	if (use) return put(d, tagInputWindow, sizeof zero, &zero);
	drop(d, tagInputWindow);
	return noErr;
}

OSStatus UseInputWindow(TSMDocumentID id, Boolean use)
{
	if (!id) return noErr;		// every document that did not say otherwise: nothing to show without an input method
	DOCUMENT(d, id);
	const OSStatus status = inputWindow(d, use);
	UNLOCK();
	return status;
}

// property calls take NULL for the default document, and a deleted one
#define PROPERTIES(d, id) \
	LOCK(); \
	struct document *d = (id) ? known(id) : &standard; \
	if (!d) { UNLOCK(); return tsmInvalidDocIDErr; }

OSStatus TSMSetDocumentProperty(TSMDocumentID id, TSMDocumentPropertyTag tag, UInt32 size, void *data)
{
	if (tag == tagTextService || tag == tagUnicode || tag == tagFixed) return paramErr;
	PROPERTIES(d, id);
	OSStatus status = noErr;
	if ((tag == tagInputWindow && d == &standard) || !data || (holdsObject(tag) && size != sizeof(CFTypeRef))) {
		status = paramErr;
	} else if (holdsObject(tag)) {
		CFTypeRef cf;
		memcpy(&cf, data, sizeof cf);
		if (!cf) drop(d, tag);
		else {
			CFRetain(cf);
			if ((status = put(d, tag, size, data))) CFRelease(cf);
		}
	} else {
		status = put(d, tag, size, data);
	}
	UNLOCK();
	return status;
}

OSStatus TSMGetDocumentProperty(TSMDocumentID id, TSMDocumentPropertyTag tag, UInt32 bufferSize, UInt32 *actual, void *data)
{
	PROPERTIES(d, id);
	OSStatus status = noErr;
	const struct property *p = NULL;
	if ((!actual && !data) || (!bufferSize && data)) status = paramErr;
	else if (!(p = *find(d, tag))) status = tsmDocPropertyNotFoundErr;
	else {
		if (actual) *actual = p->size;
		if (data) memcpy(data, p->data, p->size < bufferSize ? p->size : bufferSize);
		if (data && holdsObject(tag) && bufferSize >= sizeof(CFTypeRef)) {	// the caller's to release
			CFTypeRef cf;
			memcpy(&cf, p->data, sizeof cf);
			CFRetain(cf);
		}
	}
	UNLOCK();
	return status;
}

OSStatus TSMRemoveDocumentProperty(TSMDocumentID id, TSMDocumentPropertyTag tag)
{
	if (tag == tagTextService || tag == tagUnicode || tag == tagFixed) return paramErr;
	PROPERTIES(d, id);
	OSStatus status = noErr;
	if (tag == tagInputWindow && d == &standard) status = paramErr;
	else drop(d, tag);
	UNLOCK();
	return status;
}

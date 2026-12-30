// SPDX-License-Identifier: BSD-2-Clause
#include <CoreFoundation/CoreFoundation.h>

// CFRuntime.h of CoreFoundation (open source, not in the SDK)
typedef struct {
	CFIndex version;
	const char *className;
	void (*init)(CFTypeRef);
	CFTypeRef (*copy)(CFAllocatorRef, CFTypeRef);
	void (*finalize)(CFTypeRef);
	Boolean (*equal)(CFTypeRef, CFTypeRef);
	CFHashCode (*hash)(CFTypeRef);
	CFStringRef (*copyFormattingDesc)(CFTypeRef, CFDictionaryRef);
	CFStringRef (*copyDebugDesc)(CFTypeRef);
	void (*reclaim)(CFTypeRef);
	uint32_t (*refcount)(intptr_t, CFTypeRef);
} CFRuntimeClass;
extern CFTypeID _CFRuntimeRegisterClass(const CFRuntimeClass *);
extern CFTypeRef _CFRuntimeCreateInstance(CFAllocatorRef, CFTypeID, CFIndex, unsigned char *);

#ifndef __HITOOLBOX__
typedef struct __TISInputSource *TISInputSourceRef;
#endif
#include <MacTypes.h>
#ifndef __MACERRORS__
enum { paramErr = -50 };	// MacErrors.h (CarbonCore)
#endif

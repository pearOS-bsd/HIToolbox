// SPDX-License-Identifier: BSD-2-Clause
// What an EventRef holds (not a CF object: Apple's CFGetTypeID says "Not A Type").
#include "CarbonEvents.h"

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
	CFTypeRef cg;				// the CGEvent it was made from
	EventRef sub;				// the wheel event inside a scroll event ('evnt')
};

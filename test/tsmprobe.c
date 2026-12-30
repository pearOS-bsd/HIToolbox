// SPDX-License-Identifier: BSD-2-Clause
// tsmprobe: secure event input and TSM documents.  Built against Apple's Carbon on a Mac and against our HIToolbox; the two
// transcripts are compared (test/run.sh).  Secure input is left off at the end.
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/tsm/tsmdecls.h"

#define P(...) printf(__VA_ARGS__)
#define ST(x) P("  %s -> %d\n", #x, (int)(x))

/* another process: is secure input on for it too? */
static void other(const char *self)
{
	char cmd[1200];
	snprintf(cmd, sizeof cmd, "'%s' query", self);
	fflush(stdout);
	system(cmd);
}

static void secure(const char *self)
{
	P("secure event input\n");
	ST(IsSecureEventInputEnabled());
	ST(DisableSecureEventInput());
	ST(EnableSecureEventInput());
	usleep(200000);
	ST(IsSecureEventInputEnabled());
	other(self);
	ST(EnableSecureEventInput());
	ST(DisableSecureEventInput());
	usleep(200000);
	ST(IsSecureEventInputEnabled());
	ST(DisableSecureEventInput());
	usleep(200000);
	ST(IsSecureEventInputEnabled());
	other(self);
	ST(DisableSecureEventInput());
}

static void active(const char *when, TSMDocumentID a, TSMDocumentID b)
{
	TSMDocumentID d = TSMGetActiveDocument();
	P("  active %s: %s\n", when, !d ? "none" : d == a ? "A" : d == b ? "B" : "another");
}

static void property(TSMDocumentID d, OSType tag)
{
	unsigned char buf[64] = { 0 };
	UInt32 size = 999;
	OSStatus s = TSMGetDocumentProperty(d, tag, sizeof buf, &size, buf);
	P("  get '%c%c%c%c' -> %d size %u", (int)(tag >> 24), (int)(tag >> 16) & 255, (int)(tag >> 8) & 255, (int)tag & 255, (int)s, (unsigned)size);
	if (s == noErr)
		for (UInt32 i = 0; i < size && i < 16; i++)
			P(" %02x", buf[i]);
	P("\n");
}

static void documents(void)
{
	P("TSM documents\n");
	active("at the start", 0, 0);
	ST(IsSecureEventInputEnabled());
	TSMDocumentID a = 0, b = 0, c = 0;
	InterfaceTypeList types = { kUnicodeDocumentInterfaceType };
	ST(NewTSMDocument(1, types, &a, (SRefCon)1234));
	P("  A %s\n", a ? "made" : "null");
	active("after New", a, b);
	types[0] = kTextServiceDocumentInterfaceType;
	ST(NewTSMDocument(1, types, &b, 0));
	ST(NewTSMDocument(0, types, &c, 0));
	types[0] = 'pear';
	ST(NewTSMDocument(1, types, &c, 0));
	ST(ActivateTSMDocument(a));
	active("after Activate A", a, b);
	ST(ActivateTSMDocument(a));
	ST(ActivateTSMDocument(b));
	active("after Activate B", a, b);
	ST(DeactivateTSMDocument(a));
	active("after Deactivate A", a, b);
	ST(DeactivateTSMDocument(b));
	active("after Deactivate B", a, b);
	ST(DeactivateTSMDocument(b));
	ST(FixTSMDocument(a));
	ST(ActivateTSMDocument(a));
	ST(FixTSMDocument(a));
	P("properties\n");
	property(a, kTSMDocumentRefconPropertyTag);
	property(a, 'uswm');
	property(a, 'pear');
	int v = 0x01020304;
	ST(TSMSetDocumentProperty(a, 'pear', sizeof v, &v));
	property(a, 'pear');
	ST(TSMSetDocumentProperty(a, 'pear', 2, &v));
	property(a, 'pear');
	ST(TSMSetDocumentProperty(a, 'pea2', 0, &v));
	ST(TSMSetDocumentProperty(a, 'pea3', 4, NULL));
	property(b, 'pear');
	UInt32 size = 0;
	ST(TSMGetDocumentProperty(a, 'pear', 0, &size, NULL));
	P("  size %u\n", (unsigned)size);
	unsigned char small = 0xee;
	ST(TSMGetDocumentProperty(a, 'pear', 1, &size, &small));
	P("  size %u byte %02x\n", (unsigned)size, small);
	ST(TSMGetDocumentProperty(a, 'pear', 0, &size, &small));
	ST(TSMGetDocumentProperty(a, 'pear', 0, NULL, NULL));
	ST(TSMGetDocumentProperty(a, 'pear', 4, NULL, &v));
	v = 0x01020304;
	property(a, 'udoc');
	property(a, 'tsvc');
	property(a, 'dpub');
	property(b, 'udoc');
	property(b, 'tsvc');
	property(b, 'dpub');
	ST(TSMSetDocumentProperty(a, 'udoc', 4, &v));
	ST(TSMSetDocumentProperty(a, 'tsvc', 4, &v));
	ST(TSMSetDocumentProperty(a, 'tmTE', 4, &v));
	ST(TSMRemoveDocumentProperty(a, 'udoc'));
	ST(TSMRemoveDocumentProperty(a, 'tsvc'));
	ST(TSMRemoveDocumentProperty(a, 'tmTE'));
	ST(TSMSetDocumentProperty(a, 'refc', 4, &v));
	property(a, 'refc');
	{
		InterfaceTypeList two = { 'pear' };
		OSType list[3] = { 'pear', 'udoc', 'tsvc' };
		TSMDocumentID e = 0;
		ST(NewTSMDocument(3, list, &e, 0));
		property(e, 'pear');
		property(e, 'tsvc');
		ST(DeleteTSMDocument(e));
	}
	ST(TSMRemoveDocumentProperty(a, 'pear'));
	ST(TSMRemoveDocumentProperty(a, 'pear'));
	property(a, 'pear');
	P("input window\n");
	ST(UseInputWindow(a, true));
	property(a, 'uswm');
	ST(UseInputWindow(a, false));
	property(a, 'uswm');
	ST(UseInputWindow(NULL, true));
	ST(UseInputWindow(NULL, false));
	P("delete\n");
	ST(DeleteTSMDocument(a));
	active("after Delete of the active one", a, b);
	ST(DeleteTSMDocument(a));
	ST(ActivateTSMDocument(a));
	ST(DeactivateTSMDocument(a));
	ST(FixTSMDocument(a));
	ST(TSMSetDocumentProperty(a, 'pear', 4, &v));
	property(a, 'pear');
	ST(TSMRemoveDocumentProperty(a, 'pear'));
	ST(UseInputWindow(a, true));
	ST(DeleteTSMDocument(b));
	ST(DeleteTSMDocument(NULL));
	ST(ActivateTSMDocument(NULL));
	ST(DeactivateTSMDocument(NULL));
	ST(FixTSMDocument(NULL));
	ST(TSMSetDocumentProperty(NULL, 'pear', 4, &v));
	property(NULL, 'pear');
}

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	alarm(90);
	if (argc > 1 && !strcmp(argv[1], "query")) {
		P("  other process: IsSecureEventInputEnabled -> %d\n", IsSecureEventInputEnabled());
		return 0;
	}
	secure(argv[0]);
	documents();
	return 0;
}

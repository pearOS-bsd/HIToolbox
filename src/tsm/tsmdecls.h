// SPDX-License-Identifier: BSD-2-Clause
// Text Services Manager calls HIToolbox exports; the SDK does not declare them for 64-bit programs.
#include <Carbon/Carbon.h>
extern OSErr NewTSMDocument(SInt16, InterfaceTypeList, TSMDocumentID *, SRefCon);
extern OSErr DeleteTSMDocument(TSMDocumentID);
extern OSErr ActivateTSMDocument(TSMDocumentID);
extern OSErr DeactivateTSMDocument(TSMDocumentID);
extern OSErr FixTSMDocument(TSMDocumentID);
extern OSStatus UseInputWindow(TSMDocumentID, Boolean);
extern TSMDocumentID TSMGetActiveDocument(void);
extern OSStatus TSMSetDocumentProperty(TSMDocumentID, TSMDocumentPropertyTag, UInt32, void *);
extern OSStatus TSMGetDocumentProperty(TSMDocumentID, TSMDocumentPropertyTag, UInt32, UInt32 *, void *);
extern OSStatus TSMRemoveDocumentProperty(TSMDocumentID, TSMDocumentPropertyTag);

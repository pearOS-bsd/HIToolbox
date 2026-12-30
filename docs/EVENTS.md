# Carbon events and menus, ours

`src/events/`, `src/menus/` and `src/tsm/`, part of the same build as the Text Input Sources ([TIS.md](TIS.md)).  Not a replacement of Apple's:
[SYMBOLS.md](SYMBOLS.md).  `sh test/run.sh DIR` compares the two with the probes `test/evprobe.c`, `test/menuprobe.c`,
`test/cvprobe.c` (conversion, menu keys) and `test/tsmprobe.c` (secure input, TSM); Apple's
answers on macOS 26.7.2 are in `test/apple/`.

## Events
Events and their parameters, handlers on the application, dispatcher, monitor and menu targets, `CallNextEventHandler`, one queue per
thread with priorities, `ReceiveNextEvent`, event loops, `RunApplicationEventLoop`, timers.

Measured (and, for `GetEventParameter`, read with Zword):
* `GetEventParameter` is `paramErr` without any output, and with a data pointer but type wildcard or size 0.  Another type than the
  stored one goes through the Apple Event Manager's coercion (`errAECoercionFail`); HIPoint and QDPoint are HIToolbox's own (C casts).
* Handlers: newest first; only `eventNotHandledErr` passes on; the same function and data can be installed once per target; event types
  are a multiset (added twice, removed once: still there); `kEventTargetSendToAllHandlers` returns the first error, else success if any
  handler handled it.
* The dispatcher hands an unhandled event to the application target even with `kEventTargetDontPropagate`; a menu target does it only
  without that option.

## Menus
`CreateNewMenu`, items (insert, delete, text, command id, attributes, mark, command key, modifiers, glyph, indent, submenu),
properties, the menu list (`InsertMenu` / `DeleteMenu` / `GetMenuHandle`), the root menu, menu event targets.  A `MenuRef` is a
CoreFoundation object of class `HIObject` (`CFRetain` / `CFRelease`), as Apple's.

## CGEvent conversion
`CreateEventWithCGEvent`, `CopyEventCGEvent` (the event keeps its CGEvent; one made with `CreateEvent` has none),
`ConvertEventRefToEventRecord`.  Keys, modifier changes, mouse buttons, movement, drags, scrolling; other types become `'cgs '`
events.  Measured: a key that goes down has no character (the key up takes it from CGEvent field 77); it becomes a text input event
(`'text'` kind 7) only after `CGEventKeyboardSetUnicodeString` (bit 0x10 of field 80).  A right click is a `mouseDown` with
`controlKey` in the record; button 3 gives no record.

## Menu key equivalents
`IsMenuKeyEvent` with a menu or the menu list, submenus, disabled items, the three options.  Command, Option and Control must match
exactly; Shift may be down without the item asking for it when the item's character needs it (`{`, `+`).  Fn and keypad flags do
not count against an item with Command.  `_HIMenuIsCarbonMenuKeyEvent` answers no (there is no Carbon menu bar; Apple's said no in
every probed case).

## Secure event input
The process counts `EnableSecureEventInput` / `DisableSecureEventInput` (`paramErr` when not enabled) and calls SkyLight's
`SLSSetSecureEventInput` on the first and last; `IsSecureEventInputEnabled` is `SLSIsSecureEventInputSet`.

## TSM documents
`NewTSMDocument`, delete, activate, deactivate, `FixTSMDocument`, `TSMGetActiveDocument`, `UseInputWindow`, the three property
calls.  As Apple's: property calls still work on a deleted document and take NULL for the default one.

## Not there
* **No menu is drawn or tracked**: no sizes (`GetMenuWidth`, `CalcMenuSize`, item bounds), no menu bar, no selection,
  `KeyEventMatchesMenuItem`, no icons or titles with icons.
* **No window server events**: nothing puts keyboard or mouse events in the queue (the CGEvent queue calls AppKit imports), no
  window / view / control targets, no hot keys, no event loop observers.  Converted events carry no window.
* **TSM key processing and input methods**: `TSMProcessRawKeyEvent*`, dead key state, input method properties.
* Tablet, gesture and system-defined CGEvents are not converted to their own classes.
* **Not verified on pearOS**: conversion, menu keys, secure input and TSM were compared on macOS only.  On pearOS our WindowServer
  keeps the secure input state (SkyLight message 30087) but whether `SLSIsSecureEventInputSet` reads it from the scoreboard is
  not checked.
* `SetMenuItemKeyGlyph` and `SetMenuItemIndent` store values nothing can read back (HIToolbox exports no getter): only their status
  codes are verified.
* Apple's `AE` coercion looks for `INIT_ScriptHL` in a loaded HIToolbox and logs a failure when ours is loaded from another path.

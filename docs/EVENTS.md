# Carbon events and menus, ours

`src/events/` and `src/menus/`, part of the same build as the Text Input Sources ([TIS.md](TIS.md)).  Not a replacement of Apple's:
[SYMBOLS.md](SYMBOLS.md).  `sh test/run.sh DIR` compares the two with the probes `test/evprobe.c` and `test/menuprobe.c`; Apple's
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

## Not there
* **No menu is drawn or tracked**: no sizes (`GetMenuWidth`, `CalcMenuSize`, item bounds), no menu bar, no selection, no key equivalents
  (`IsMenuKeyEvent`, `KeyEventMatchesMenuItem`), no icons or titles with icons.
* **No window server events**: nothing puts keyboard or mouse events in the queue; no `CGEvent` conversion (`CopyEventCGEvent`,
  `CreateEventWithCGEvent`), no window / view / control targets, no secure event input, no hot keys, no event loop observers.
* `SetMenuItemKeyGlyph` and `SetMenuItemIndent` store values nothing can read back (HIToolbox exports no getter): only their status
  codes are verified.
* Apple's `AE` coercion looks for `INIT_ScriptHL` in a loaded HIToolbox and logs a failure when ours is loaded from another path.

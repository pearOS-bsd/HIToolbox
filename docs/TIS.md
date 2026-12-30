# Text Input Sources (TIS) of HIToolbox, ours

`src/tis/` is the first piece of our own HIToolbox: the Text Input Sources API with **keyboard layouts only**, on CoreFoundation.
Build (on a Mac): `sh build.sh OUTDIR`.  Check against Apple's: `sh test/run.sh WORKDIR`.

It is **not** a replacement of Apple's HIToolbox and nothing loads it by default: [SYMBOLS.md](SYMBOLS.md).

## What is exported
`TISCreateInputSourceList`, `TISCreateASCIICapableInputSourceList`, `TISCopyCurrent*` (four), `TISCopyInputSourceForLanguage`,
`TISCopyInputSourceRefForInputSourceID`, `TISGetInputSourceProperty`, `TISInputSourceGetTypeID`, `TISSelect/Deselect/Enable/DisableInputSource`,
and the `kTIS*` constants somebody imports, with Apple's string values (read on the Mac with `dlsym`).

## Layouts
US, ABC, Romanian, German: our `.keylayout` files (`keylayout/`) compiled to `uchr` by `tools/uchr.py`; names, ids, script codes and
language lists in `src/tis/Layouts.plist` (what Apple's `TISGetInputSourceProperty` answers for those ids).

## Behaviour, and where it comes from
`test/tisprobe.c` run against Apple's Carbon on macOS 26.7.2 (25G332) is recorded in `test/apple/tisprobe-vm.txt`; from the same
preference start (U.S. only, no history, `test/start.plist`).  Read with Zword from HIToolbox of that cache:

* `TISCreateInputSourceList` takes these keys out of the filter before comparing: languages, `uchr`, icon ref / URL / family,
  data file properties and word list, preferred locale part, locale parts, handwriting languages and names.  Every other key must be
  present on the source and `CFEqual`.  Without `includeAllInstalled` only enabled sources.  Nothing matching gives NULL.
* `TISCopyInputSourceForLanguage`: canonical language; `ja`, `ko`, `zh` go through a filtered list; else the first enabled keyboard
  layout whose ICU exemplar characters contain the language's.  A code that is no language has an empty set: the first layout.
* Observed: selecting a disabled source is -50; deselecting a keyboard layout is -50; disabling the selected one selects the most recent
  other from the history, then disables; disabling the last layout does nothing; the history is the new source followed by the older
  entries that are still enabled; preference entries are `{InputSourceKind "Keyboard Layout", KeyboardLayout ID, KeyboardLayout Name}`.

## Differences from Apple's
* Keyboard layouts only: no input methods, input modes, palettes, ink.
* `TISCopyInputSourceForLanguage` uses the layout's language list, not ICU exemplar sets.
* The layouts type the pear (U+E9EA) where Apple's type U+F8FF (`keylayout/README.md`).
* Apple's run posted `TISNotifySelectedKeyboardInputSourceChanged` 9 times for 7 changes of selection; ours posts 7.
* No `TISRegisterInputSource`, no input method keyboard layout override, no icons.

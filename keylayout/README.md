# keylayout: keyboard layouts as Apple's TIS reads them

Apple keeps its layouts in `AppleKeyboardLayouts-L.dat` (a private binary format, 1.5 MB, bundle id `com.apple.keyboardlayout.all`).  What the Mac also reads, from `/Library/Keyboard Layouts` and `~/Library/Keyboard Layouts`, is the public `.keylayout` XML format (TN2056, `KeyboardLayout.dtd`).  Ours are `.keylayout` files, so the product needs no Apple file for them.

| path | what |
|---|---|
| `probe/kbprobe.c` | on a Mac: `list` the layouts, `register FILE`, `dump ID`: UCKeyTranslate for every Carbon modifier state and key code 0..127, from no dead key state and from each dead key state |
| `tools/keylayout.py` | `gen` (transcript to .keylayout), `eval` (our reader of the format), `diff` (states renamed by first appearance, so only behaviour counts; `--strict` also compares the state number Apple leaves after a completed combination) |
| `layouts/` | ABC, US, Romanian, German as `.keylayout` (generated from Apple's transcripts; ids -21001..-21004, group 126) |
| `test/apple/` | Apple's transcripts of those four (macOS 26.7, Intel runner, keyboard type 40) |
| `test/run-offline.sh` | our reader against the transcripts (Linux, FreeBSD: python3 only) |
| `test/all-layouts.sh` | on a Mac: every layout Apple has, regenerated, loaded into Apple's TIS, compared |

CI (`.github/workflows/keylayout.yml`): the Mac job records Apple's answers, drops our files into `/Library/Keyboard Layouts`, registers them with `TISRegisterInputSource` and lets Apple's own `UCKeyTranslate` answer for them.  That is the proof; the offline reader only proves our reading of the format is the same as Apple's on these data.

Not done: the input source ids.  A plain file gets `org.unknown.keylayout.<name>`; Apple's are `com.apple.keylayout.<name>` (and the layout id in `KeyboardLayout ID`, 252 for ABC).  Registering a bundle with `KLInfo_<name>` / `TISInputSourceID` through `TISRegisterInputSource` listed nothing on the runner (3 variants tried), so the ids have to come from our own TIS in HIToolbox.  Kinds of input source other than layouts (input methods, emoji / `CharacterPaletteIM`, the input menu) are not touched.

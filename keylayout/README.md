# keylayout: keyboard layouts as Apple's TIS reads them

Apple keeps its layouts in `AppleKeyboardLayouts-L.dat` (a private binary format, 1.5 MB, bundle id `com.apple.keyboardlayout.all`).  What the Mac also reads, from `/Library/Keyboard Layouts` and `~/Library/Keyboard Layouts`, is the public `.keylayout` XML format (TN2056, `KeyboardLayout.dtd`).  Ours are `.keylayout` files, so the product needs no Apple file for them.

| path | what |
|---|---|
| `probe/kbprobe.c` | on a Mac: `list` the layouts, `register FILE`, `dump ID`: UCKeyTranslate for every Carbon modifier state and key code 0..127, from no dead key state and from each dead key state |
| `tools/keylayout.py` | `gen` (transcript to .keylayout), `eval` (our reader of the format), `diff` (states renamed by first appearance, so only behaviour counts; `--strict` also compares the state number Apple leaves after a completed combination) |
| `layouts/` | ABC, US, Romanian, German as `.keylayout` (generated from Apple's transcripts; ids -21001..-21004, group 126) |
| `test/apple/` | Apple's transcripts of those four (macOS 26.7, Intel runner, keyboard type 40) |
| `test/run-offline.sh` | our reader against the transcripts (Linux, FreeBSD: python3 only) |
| `test/pear-free.sh` | on a Mac: no layout of Apple types U+E9EA, the code point of the pear |
| `test/all-layouts.sh` | on a Mac: every layout Apple has, regenerated, loaded into Apple's TIS, compared |

## The one intentional difference: the pear
On a Mac, Option-Shift-K (ABC, US, Romanian) types U+F8FF, Apple's private code point for its logo.  On pearOS the same keys type **U+E9EA, the pear**.  German has U+F8FF on
another key (the one right of ü, key code 30, with Option-Shift): there that key types the pear, and German Option-Shift-K stays as on the Mac.  No other answer differs; the
comparisons say so (`--pear` lists the changed answers, and everything else must be equal).

U+F8FF is not removed: documents from a Mac keep it, and the Bucharest fonts draw a plain apple there (not Apple's logo).  These layouts no longer type it.  The Mac's own ways
to get it stay what they are (a character picker, copy and paste); we add none.

Our layouts are written with `keylayout.py gen ... --pear`.  `all-layouts.sh` checks the generator against every layout of the Mac without it.

CI (`.github/workflows/keylayout.yml`): the Mac job records Apple's answers, drops our files into `/Library/Keyboard Layouts`, registers them with `TISRegisterInputSource` and lets Apple's own `UCKeyTranslate` answer for them.  That is the proof; the offline reader only proves our reading of the format is the same as Apple's on these data.

Not done: the input source ids.  A plain file gets `org.unknown.keylayout.<name>`; Apple's are `com.apple.keylayout.<name>` (and the layout id in `KeyboardLayout ID`, 252 for ABC).  Registering a bundle with `KLInfo_<name>` / `TISInputSourceID` through `TISRegisterInputSource` listed nothing on the runner (3 variants tried), so the ids have to come from our own TIS in HIToolbox.  Kinds of input source other than layouts (input methods, emoji / `CharacterPaletteIM`, the input menu) are not touched.

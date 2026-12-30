# What a replacement of HIToolbox has to export

`symbols/*.txt`: the symbols others import from HIToolbox (directly or through the Carbon umbrella), measured with `tools/imports.py`
on 2026-12-30.  `tools/coverage.sh <our Mach-O>` counts what we export.  Apple's HIToolbox 26.7.2 exports 1198 symbols.

| list | who | symbols | ours |
|---|---|---|---|
| `image` | the Mach-O files of a pearOS image (185; only TextInputMenuAgent imports any) | 13 | 13 |
| `appkit` | Apple's AppKit (dyld cache), which the desktop runs on | 347 | 98 |
| `cache-other` | 8 more dylibs of the cache | 89 | 35 |
| `mac-programs` | Apple's programs and tools | 188 | 69 |
| all together | | 501 | 125 |

So **Apple's copy cannot be replaced yet**: dyld would fail to bind AppKit.  Nothing in the image was switched.
Missing for AppKit, the large groups: menu drawing, sizes and tracking, the menu bar and presentation modes, `CGEvent`
conversion and event receipt from the window server, HIToolbox windows and HIView, TSM documents and key processing, secure event
input, accessibility of HIObject.  Darling's HIToolbox (`upstream/darling-HIToolbox`, GPL-3.0) has sources for several of them, not used
so far.

Not counted: symbols looked up at run time (`dlsym`, soft linking) and Objective-C classes.

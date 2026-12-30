# What a replacement of HIToolbox has to export

`symbols/*.txt`: the symbols others import from HIToolbox (directly or through the Carbon umbrella), measured with `tools/imports.py`
on 2026-12-30.  `tools/coverage.sh <our Mach-O>` counts what we export.  Apple's HIToolbox 26.7.2 exports 1198 symbols.

| list | who | symbols | ours |
|---|---|---|---|
| `image` | the Mach-O files of a pearOS image (185; only TextInputMenuAgent imports any) | 13 | 13 |
| `appkit` | Apple's AppKit (dyld cache), which the desktop runs on | 347 | 37 |
| `cache-other` | 8 more dylibs of the cache | 89 | 0 |
| `mac-programs` | Apple's programs and tools | 188 | 47 |
| all together | | 501 | 55 |

So **Apple's copy cannot be replaced yet**: dyld would fail to bind AppKit.  Nothing in the image was switched.
Missing for AppKit, the large groups: Menu Manager (menus and menu tracking), Carbon Events (event objects, queues, targets, handlers,
timers), HIToolbox windows and HIView, TSM documents and key processing, secure event input, the menu bar / presentation modes,
accessibility of HIObject.  Darling's HIToolbox (`upstream/darling-HIToolbox`, GPL-3.0) has sources for several of them, not used so far.

Not counted: symbols looked up at run time (`dlsym`, soft linking) and Objective-C classes.

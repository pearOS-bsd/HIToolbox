# HIToolbox

HIToolbox, HIServices, ApplicationServices: menus, events, Carbon pieces between AppKit and the window server.

**Status: started, work paused (2026-12-30)** — the Text Input Sources with our own keyboard layouts ([docs/TIS.md](docs/TIS.md)), the core of the Carbon Event Manager, CGEvent conversion, secure input, TSM documents, menus as data with their key equivalents ([docs/EVENTS.md](docs/EVENTS.md)); far from a replacement of Apple's ([docs/SYMBOLS.md](docs/SYMBOLS.md)), so nothing loads it by default.  It is one piece of a cache of our own for pearOS (see `docs/development/CACHE-LIBRARIES.md` in https://github.com/pearOS-bsd/docs).

Source: our own.

## Upstream sources (starting point)
`upstream/` holds unmodified source of other open projects (see [PROVENANCE.md](PROVENANCE.md): origin, commit, licence), taken so that this repository starts from working code instead of from nothing.  Our own work goes beside it, not inside it.
The survey of the projects these come from: https://github.com/pearOS-bsd/docs/blob/main/development/EXISTING-PROJECTS.md

# Browser native backend unification

Active: web/index.html -> /api/fuse -> bin/mfif_studio.exe --nogui.
The old inline JavaScript fusion helper remains for historical/reference math tests, but the active UI run does not call it.
Foreground/background PNGs and fusion PNG are native engine outputs. Rendering still uses the existing browser lighting/far-fog implementation. It is not native renderer parity.
Original executables, DCT dictionary, fusion config and performance flags are unchanged.
Use web.cmd; do not open the HTML as a file. Node.js host is preferred, Python standard-library host remains an optional fallback.
Old validation/browser_quality_before_after.csv describes the previous browser-only method; it is not the new browser backend's quality score.

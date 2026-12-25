# Far Fog update — MFIF_C_G_W111_X04

## Active execution path identified

The browser interface in the supplied package is served by:

`web.cmd` → `web/server.py` → `web/index.html`

`web/server.py` serves `web/index.html` as the page. The visible browser UI and its fusion / mask / relighting code are embedded in `web/index.html`; the page does not call `/api/fuse`, `bin/mfif_studio.exe`, or `web/site/app.js` for its displayed pipeline. Therefore this update modifies the active browser page in `web/index.html`.

The native C++ desktop path (`source/mfif_studio.cpp`, `source/dmap_engine.hpp`, `bin/mfif_studio.exe`) is a separate program. It was inspected but not modified or rebuilt in this browser-focused update. In particular, native `makeMasks()` uses a bottom-image decision-map majority to infer `aIsFg`; that heuristic is not used by the active browser page.

## What the original browser code assumed

- `MF.analyze(A, B, ...)` assumes A is near-focus / foreground-sharp and B is far-focus / background-sharp.
- The page originally labelled these inputs “短焦” and “長焦”, which conflated focus distance with lens focal length.
- The browser page already had an internal `st.swap` option passed to `MF.analyze`, but no visible control to change it.
- The foreground soft matte `alpha` is derived from local focus-measure comparisons and edge-aware propagation. It is not a true depth map.
- The background proxy depth combines a vertical prior with the relative-defocus cue. This is a 2.5D relative-depth approximation, not measured metric depth.
- Original haze attenuation was applied to both foreground and background layers using `t = exp(-beta * depth)`, so even the near foreground received some atmospheric mixing.
- Airlight was estimated from the brightest dark-channel candidates over the whole image, which could allow a bright foreground highlight to influence the estimated atmospheric colour.

## Changes made

### Focus-role / mask inspection

- Replaced ambiguous “長焦／短焦” labels with explicit input A / input B labels and the current assumed focus roles.
- Added a visible A/B role-swap control. It reruns focus analysis and fusion using the existing `st.swap` path; it does not hard-code a per-scene inversion.
- Added a local focus-measure consistency readout for confident foreground and background matte regions. It is explicitly described as a focus-cue diagnostic, not independent depth ground truth.
- Added viewer tabs for foreground mask, background mask, relative depth, and haze weight, with explanatory legends.

### Far-fog mode

The browser UI now defaults to “遠景加霧”. For each foreground / background layer, transmission is:

` t(p) = exp(-beta * max(D(p) - d0, 0)) `

The existing layer compositing remains:

` I(p) = J(p) * t(p) + A * (1 - t(p)) `

- `d0` is exposed as an “起霧距離” slider in the current scene-depth units.
- Pixels/layers with `D <= d0` have transmission 1 and receive no atmospheric mixing.
- Unchecking “遠景加霧” selects the previous full-atmosphere depth attenuation path.
- The haze PSF / light-wrap veil is weighted by the local haze amount in far-fog mode, rather than being applied uniformly over the entire image.
- Volumetric in-scattering is accumulated only beyond the threshold in far-fog mode.
- With virtual light disabled, far-fog-only rendering uses the original fused linear-RGB values and bypasses the relighting Retinex / tone-curve path. This keeps the near region unchanged when it is below the fog threshold.
- The existing full-atmosphere mode retains its prior Retinex / tone-curve path.

### Airlight estimate

- The dark-channel candidate ranking now prefers pixels with foreground alpha <= 0.25, reducing the chance that a warm foreground highlight is selected as atmospheric light.
- If there are too few confident background candidates, it falls back to whole-image candidates and labels that fallback in the UI.
- The UI displays the estimated airlight colour swatch and its sRGB values. This is diagnostic; it is not a manual airlight colour picker.

### Settings and exports

- `farFog`, `fogStart`, and the A/B swap state are persisted in the existing `mfsite.v1` localStorage record. Old records remain readable and use the new defaults.
- Added downloads for relative-depth and haze-weight previews.
- PSNR / MS-SSIM remain computed from the fused image and optional GT only; haze output is not scored against GT.

## Verification performed

Run from the project root:

`node validation/far_fog_math_test.js`

The test checks:

- `D <= d0` gives `t = 1` in far-fog mode.
- Farther depth has lower transmission.
- Full-atmosphere mode continues to haze the near layer.
- With light off, the near foreground RGB is preserved in far-fog mode.
- Far background receives haze and has positive haze weight.
- `beta = 0` reproduces the near input in far-fog-only mode.

The inline core and app JavaScript were also syntax-checked with Node.js.

## Limitations / not claimed

- The original person-scene A/B images from the user's screenshot were not included as a matching input pair in this ZIP. Therefore this package update cannot certify whether that specific pair has A/B reversed. The new role-swap control and mask/depth/haze-weight previews let the user verify it on the actual pair.
- The focus-map diagnostic is derived from the same local focus cues used by the matte; it is not an independent depth measurement.
- The relative depth remains a 2.5D proxy combining matte, defocus cue, and a vertical prior. It may fail on unusual camera angles, complex occlusions, or scenes where the background is not farther toward the top of the image.
- The browser app remains JavaScript-based. The native C++ executable and its bottom-region `aIsFg` heuristic have not been changed by this update. If the user launches `bin/mfif_studio.exe` directly, these new browser controls will not appear there.
- No new Windows EXE was built. The modified active browser page is served directly by the existing Python web server.

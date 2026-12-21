# Changelog

## 2.2.0

Saved patches from earlier versions open unchanged.

- New module, Dual VCO: two oscillators with eight range and sync modes each (locked or free horizontal and vertical bands, seconds, frames), clock inputs and five wave shapes.
- New module, Sum: a dual summing and distribution amplifier with a subtracting input per section.
- New module, Nonlinear: analog logic on grey levels, a rectifier (mirror, darks, lights) and a gamma section.
- Bypass now works: a bypassed module is taken out of the picture. Processors pass their input through; generators go black.
- Source: added a RATE knob with CV for video playback speed (paused to 4x).
- Source: added a LOOP / ONCE switch, a RESTART trigger input and an END output for video files.
- Output: the SYPHON button is now SHARE. On Windows it sends the picture to other apps with Spout. This is new and experimental; please report how it behaves on your graphics card.
- Feedback: when its signal passes through one Output's THRU jacks into a second Output, it reads the first Output's picture, as you would expect.

## 2.1.0

Saved patches from 2.0.0 open unchanged: no jack was renumbered and no module changed width.

- Added CV inputs for 33 knobs across 16 modules: Key, Curves, Compare, Soften, Bent, Polar, Shapes, Rotate, Edges, Keyer, Noise, Trace, Slices, Spectrum, Grid and Store.
- Output: added THRU OUT jacks (R, G, B and black-and-white) so a finished picture can be processed further and sent to a second Output module.
- Panels: jacks, knobs and labels realigned on every module; some jacks moved to sit under the knob they control.
- Added a manual with a section for every module and sixteen example patches (`docs/manual.md`).

## 2.0.0

- First release: 41 modules.

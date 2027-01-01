# Changelog

## 2.3.11

Saved patches open as before. Nothing on the Output panel has moved.

- Output: new START and STOP jacks, either side of the RECORD button, start and stop the recording from a trigger. With only START patched, each trigger starts or stops it, as the RUN output of a clock module expects. With STOP patched too, START only starts and STOP only stops, for the start and stop outputs of MIDI to CV. Right-click > START jack > Gate records for as long as the voltage is high.

## 2.3.10

Saved patches from earlier versions open and look the same, apart from the small differences noted below.

- Ten new modules:
  - Receive: a live picture from another program, such as a camera app, through Syphon on a Mac or Spout on Windows.
  - Clouds: moving clouds and cell patterns.
  - Lens: bulge, pinch, twirl, fisheye and wrap-around.
  - Tiles: repeats a picture in a grid.
  - Glow: soft light around the bright parts.
  - Blend: fourteen blend modes for two colour pictures.
  - Screen: halftone dots, line screens and dither.
  - Fringe: pulls the colours apart.
  - Tube: the look of an old picture tube.
  - Monitor: a waveform monitor and vectorscope on the panel.
- Seven new example patches for them, 27 to 33, in `docs/patches` and the manual.
- Manual: new sections on how analog video works, how it carries over to Rack, and how to drive Theia from other Rack modules.
- Counter, Shift, Latch and video clocks into Dual VCO use far less GPU time. Their results are now worked out once per step of the scan and line, not once per pixel, so the saving grows with the size of the format.
- Vector uses far less GPU time when X and Y are ordinary voltages. The line is drawn as shapes, so only the pixels near it cost anything. A voltage at SIZE is now read once per frame unless it changes quickly. After Warp, Mirror or another effect that moves the picture, the edges of the line can differ very slightly from before.
- Scanner: the PATH output works out its line or circle directly and costs about a tenth of what it did.
- Recording no longer makes Rack wait for the graphics card. Frames are fetched two frames after they were drawn, and the graphics card hands them over in the form the encoder wants. For H.264 that is half the data of before and ffmpeg no longer has to convert it, which helps most at 1440p and 4K.
- Recordings are stored and labelled as HD video (BT.709). They used to be unlabelled, so players had to guess and could show reds and greens slightly off.
- Fixed a crash when Sync and a module with picture memory (Store, Delay, Counter, Shift, Latch, Perspective) were deleted together, or the format changed in the same moment such a module was deleted.

## 2.3.9

- Shift: stages 2, 3 and 4 now work with every kind of clock. They used to need several clock pulses within one line of the picture.
- Shift, Counter and Latch now work with ordinary Rack clocks. They keep their state from one clock pulse to the next, and Shift and Latch can hold whole pictures.
- Shift with a video clock: each line carries on from the line before, as on hardware. Shift modules in saved patches keep starting each line empty; the right-click menu changes that.
- Counter and Latch in saved patches look different if a clock from an ordinary Rack module drives them, because they now count and hold.
- Switching Sync's format no longer makes moving pictures jump. Drift, slow and free-running oscillators, Perspective and other movement carry on from where they were.
- "Patterns look the same in every format" now also keeps the speed: free-running oscillators drift and roll as they do at 720p 60, and sound draws the same number of waves. Feedback, Store, Delay, Noise and Dual VCO's FRAMES range no longer change speed with the frame rate. Patches with this option on can move differently from before in formats other than 720p 60.
- Feedback trails, Store and Delay keep their picture when the format changes. They used to go black.
- Recording stops when only the frame rate changes, for example from 1080p 60 to 1080p 30. It used to carry on and play back at the wrong speed.

## 2.3.8

Saved patches from earlier versions open and look the same. Counter, Shift, Latch and video clocks into Dual VCO now react one frame later.

- New modules: Wipe (moves between two pictures behind sixteen shapes), Layers (stacks four coloured shapes), Hits (kick, snare and hat triggers from a track, and a tap tempo clock) and Motion (moves up to four points along a path, in time with a clock).
- Much less GPU time for Counter, Shift, Latch and video clocks into Dual VCO, most of all when one feeds another.
- Perspective: relief needs about half as many steps as before. A new right-click option, Relief detail, sets it to fast, normal or fine; fine is how it was in 2.3.7.
- The picture runs smoothly at any audio block size. It used to stop and jump with large blocks, which showed as soon as an Audio module was in the patch.
- Adding or patching other makers' modules no longer makes the picture pause, and unplugging and replugging a Theia cable is quicker.
- Output no longer waits for the graphics card to read back cable voltages, which arrive one frame later than before.
- Output's right-click menu points out when Rack is set to several audio threads, the most likely cause of sound dropping out next to video.
- Much faster chains of effects such as Warp, Mirror, Soften, Edges and Bent. A costly part of the patch is now drawn once per frame, and the next effect reads that picture instead of working it out again for every sample. Hard edges can differ by a pixel in long chains. Patching such a chain no longer freezes the screen for seconds.
- Patches with many picture-storing modules use fewer of the graphics card's texture slots.
- The output window is only redrawn when there is a new frame.
- The modules now appear by category in Rack's module browser, and each category has its own stripe colour on the panel.

## 2.3.7

Saved patches from earlier versions open unchanged.

- New module, Perspective: puts a picture or a grid on a card, a floor, a corridor, a tunnel, a cube or a ball in 3D space. It has relief, distance fog and movement, and puts out depth, position and mask signals.
- New module, Envelopes: five envelope generators with gate, trigger and loop modes. One gate can fire all five.

## 2.3.6

Saved patches from earlier versions open unchanged.

- New module, Power: switches the picture on and off with a gate or trigger, as a cut, a fade, line by line, in scattered lines or like an old TV. It also has CV inputs for the level of each colour and for monochrome.

## 2.3.5

Saved patches from earlier versions open unchanged: no jack was renumbered and no module changed width.

1440p and 4K:

- Sync: new formats 1440p 60, 4K 30 and 4K 60, for fast graphics cards.
- Sync: "Patterns look the same in every format" in the right-click menu. Oscillators draw the same number of bars at any size. On for newly added Sync modules, off in older patches.
- Output: new codec option, H.264 made by the graphics card.
- Delay: stored frames are half the picture size in every format, so it is slightly sharper at 1080p.
- Source: video files are decoded at up to the picture's size instead of 720p, so they are sharper at 1080p and up.
- Fixed: frame-exact recording could still drop frames when the encoder was slower than the patch. It now waits.

Audio files:

- Source plays audio files (WAV, AIFF, FLAC, MP3, M4A, Ogg and more) through new AUD L and AUD R jacks. RATE changes the speed, and LOOP / ONCE, RESTART and END work as they do for video.

Output window:

- "Keep output window on top" in Output's right-click menu, or T in the window, keeps the picture in front of Rack while you patch.

More CV inputs:

- Palette: CV inputs for all four hues, all four levels and saturation. Shift already had one.
- Warp: CV inputs for X POS and Y POS.
- Mirror: CV input for MODE.
- Switcher: CV input for FADE.
- Vector: CV input for line thickness.
- Pattern: CV input for the pattern selector.
- Scanner: CV inputs for SIZE and ANGLE.
- Some controls on these modules moved so that each jack sits under or beside its knob.

## 2.3.0

Saved patches from earlier versions open unchanged, with one visible difference: pictures are computed at higher precision, so Feedback and Store trails are smoother (choose 8-bit in Output's menu for the old look).

New modules:

- Warp: moves any picture under the control of two signals.
- Mirror: mirrors and kaleidoscope for any picture.
- Delay: frame delay up to 31 frames, freeze, and slit-scan.
- Palette: gradient colourizer with four colour stops.
- Switcher: four RGB scenes stepped by a clock or CV, with crossfade.
- Vector: draws two signals against each other.
- Pattern: test patterns.
- Titles: text as a key signal, in a built-in font, any font installed on the computer, or a font file you choose.
- Scanner: reads the picture along a path and plays it as audio.

Improvements:

- One-cable colour: with only R patched between two colour modules, G and B follow. On for newly added modules, off in older patches; a switch is in each module's right-click menu.
- Output: SHARE now works in every Mac build, Intel and Apple Silicon, including the VCV Library ones. Syphon is built into the plugin.
- Output: 16-bit picture precision (default), with 8-bit as an option.
- Output: frame-exact recording option, which records every frame in order however heavy the patch.
- Output: Logic detail option (96, 192 or 384 steps) for Counter, Shift, Latch and clocked Dual VCOs.
- Soften, Edges and Bent: new V / H switch to work down columns as well as along lines.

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

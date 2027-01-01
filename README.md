# Theia

Analog-style video synthesis for VCV Rack 2. Patch video the way you patch audio: sync, ramps, oscillators, keyers, mixers and colour processors, then send the picture to a window, a second display, other apps (Spout on Windows, Syphon on Mac) or a video file.

The name comes from Greek mythology: Theia is the Titaness associated with sight, brilliance and light, and the mother of the Sun, the Moon and the Dawn.

Theia is an original implementation. The module set follows the functions found in open DIY video synthesizer designs (the LZX Industries Cadet series and Syntonie's modules), but it uses no LZX or Syntonie names, artwork or circuit files, and is not affiliated with either.

**[Read the manual](docs/manual.md)** for every module and thirty-three example patches you can open in Rack.

## Examples

These frames were rendered by Theia's engine in its headless test harness (the same shader graph and renderer the plugin uses in Rack), so they show the output picture, not the Rack interface.

![Three basic patches](docs/harness-renders.png)

Left to right: two VCOs and a ramp as red, green and blue; one VCO phase-modulating another; a Feedback patch with a soft-edged VCO pulse.

![Shapes, Polar, Keyer, Noise, Slices and Trace](docs/harness-new-modules.png)

A rotated shape from Rotate and Shapes used as the key in Keyer, over a Polar ramp coloured by Color in HSB mode. The background is Noise, a Slices ring and a Trace line.

![Store, Counter and Grid](docs/harness-digital.png)

Store leaving trails behind a drifting circle, Counter staircase bars and a Grid bit pattern.

## How it works

New to video synthesis? The manual starts with [Video synthesis in brief](docs/manual.md#video-synthesis-in-brief), [From hardware to Rack](docs/manual.md#from-hardware-to-rack) and [Working with other Rack modules](docs/manual.md#working-with-other-rack-modules).

Rack's audio engine cannot run at video rates, so Theia does not push video down cables as samples. Every Theia module is a node in a shader graph. The Output module reads the cables between Theia modules, writes one GPU fragment shader for the whole patch and runs it once per video frame. Re-patching rebuilds the shader instantly.

- **Levels:** black to white is 0 to 5 V on the cable (the docs and shader code call this 0 to 1). Each cable is one channel, as on hardware: patch R, G and B separately.
- **CV and audio into video:** any Theia input also accepts ordinary Rack signals, with 5 V = 1.0. One frame's worth of samples is laid out from the top of the picture to the bottom, so an LFO moves the whole frame and audio-rate signals draw horizontal bars. Use **Scale** to convert +/-5 V or 0-10 V sources.
- **Time:** frames are locked to the audio engine's sample clock. **Sync** sets the format and gives you frame-locked CV (frame pulse, frame ramp, 1 V/oct of the frame rate) so audio oscillators can be tuned or hard-synced to the picture.
- **Cable loops** between video modules are broken with black. For video feedback use **Feedback**, which returns the previous output frame, or **Store**, whose outputs are one frame late.
- Every patched video output also carries a voltage: its signal scanned corner to corner once per frame, 5 V = white. This needs an Output module in the patch.
- Counter, Shift, Latch and the video clock inputs of Dual VCO replay a clock that comes from another Theia module along each line (or column) in 96 steps (192 or 384 from Output's menu). They read a stored copy of their inputs, so they see the clock as it was one frame ago and their cost does not grow with the patch in front of them. With an ordinary Rack clock, Counter, Shift and Latch run in time and keep their state.
- **One cable for colour:** when only the R input of a colour module is patched, from the R output of another colour module, G and B follow. It is on for newly added modules and off in patches saved before 2.3; each module has a switch in its right-click menu.

## Modules

Rack's module browser shows the modules in this order when the search box is empty: pick **Theia** in its Brand menu. (With text in the search box, Rack sorts by its own search score.) The colour is the stripe on the panel.

### System (yellow)

| Module | Function |
|---|---|
| [Sync](docs/manual.md#sync) | Format master (720p, 1080p, 1440p, 4K, NTSC, PAL, 4:3, square, vertical) and frame-locked CV outputs. Without one, the patch runs at 720p60. |
| [Output](docs/manual.md#output) | RGB encoder, monitor, output window, fullscreen, sharing to other apps (Spout / Syphon), recording. Only R patched = monochrome. THRU jacks pass the finished picture (R, G, B and black-and-white) on for more processing and a second Output. |
| [Monitor](docs/manual.md#monitor) | Waveform monitor and vectorscope on the panel, for setting levels and colours. |

### Generators (cyan)

| Module | Function |
|---|---|
| [Ramps](docs/manual.md#ramps) | H and V ramps, inverted and triangle versions, phase shift. |
| [VCO](docs/manual.md#vco) | Video oscillator: low, vertical (frame-rate) and horizontal (line-rate) ranges; free, V or H sync; sine, triangle, ramp, pulse. FM input: CV changes frequency, video modulates phase. |
| [Dual VCO](docs/manual.md#dual-vco) | Two wide-range oscillators, each with eight range and sync modes (locked or free horizontal and vertical bands, seconds, frames), a clock input and square, sine, parabola, double ramp and triangle outputs. |
| [Quad](docs/manual.md#quad) | Quadrature oscillator, four phases. |
| [Drift](docs/manual.md#drift) | Ramps that scroll at a set speed. |
| [Polar](docs/manual.md#polar) | Angle and radius ramps with movable centre and repeats. |
| [Shapes](docs/manual.md#shapes) | Diamond-to-circle-to-square shape with soft edge and gradient; accepts external ramps. |
| [Color](docs/manual.md#color) | Flat colour source, RGB or HSB knobs. |
| [Noise](docs/manual.md#noise) | Static: grey noise, snow and line noise with grain, rate and density. |
| [Grid](docs/manual.md#grid) | Low-resolution bit patterns (XOR, AND, rings and animated variants) plus stepped ramps for pixelating anything position-driven. |
| [Pattern](docs/manual.md#pattern) | Test patterns: colour bars, grey steps, grid, checkerboard, ramps. |
| [Trace](docs/manual.md#trace) | Draws audio, CV or video as a waveform line or fill. |
| [Vector](docs/manual.md#vector) | Draws two audio, CV or video signals against each other (Lissajous figures). |
| [Titles](docs/manual.md#titles) | Text as a key signal, with position and size control. |
| [Source](docs/manual.md#source) | Still image, video file or audio file (right-click to load), with playback rate, loop or play-once, restart trigger and end output. Audio plays through its own left and right jacks. Video and audio need ffmpeg; video plays without its sound. |
| [Clouds](docs/manual.md#clouds) | Moving clouds and cell patterns that a picture can bend. |
| [Receive](docs/manual.md#receive) | Live picture shared by another program through Syphon (Mac) or Spout (Windows). |

### Mixing and keying (purple)

| Module | Function |
|---|---|
| [Fader](docs/manual.md#fader) | Crossfader / VCA. With a key as CV it is a keyer. |
| [Proc](docs/manual.md#proc) | Gain, bias, invert, clip. |
| [Sum](docs/manual.md#sum) | Dual summing and distribution amplifier: three adding inputs, one subtracting input and three outputs per section; B starts from A's sum. |
| [Combine](docs/manual.md#combine) | Min, max, sum, difference. |
| [Multiply](docs/manual.md#multiply) | Four-quadrant multiplier. |
| [Matrix](docs/manual.md#matrix) | 3x3 matrix mixer / colourizer. |
| [Key](docs/manual.md#key) | Hard / soft key generator. |
| [Keyer](docs/manual.md#keyer) | Luma, chroma or external key, RGB foreground over RGB background. |
| [Switcher](docs/manual.md#switcher) | Four RGB scenes, stepped by a clock or CV, with crossfade. |
| [Wipe](docs/manual.md#wipe) | Moves between two colour pictures behind sixteen shapes, with borders, soft edges and a timed GO button. |
| [Layers](docs/manual.md#layers) | Stacks four shapes in their own colours, front to back, over a background picture. |
| [Blend](docs/manual.md#blend) | Fourteen blend modes for two colour pictures: multiply, screen, overlay, difference and more. |

### Shaping (orange)

| Module | Function |
|---|---|
| [Scale](docs/manual.md#scale) | Quad CV range converter. |
| [Curves](docs/manual.md#curves) | Triple exp / log shaper. |
| [Folds](docs/manual.md#folds) | Triple wave folder. |
| [Rectify](docs/manual.md#rectify) | Triple full-wave rectifier with 2:1 mix. |
| [Nonlinear](docs/manual.md#nonlinear) | Fixed nonlinear functions: analog logic on grey levels (minimum, maximum, absolute difference, intersection, clip), a rectifier (mirror, darks, lights) and gamma (square and log), with negative switches. |
| [Compare](docs/manual.md#compare) | Triple comparator with AND, OR, XOR. |
| [Slices](docs/manual.md#slices) | Five adjacent soft keys from one signal. |
| [Poster](docs/manual.md#poster) | Triple posterizer, 2 to 8 levels. |
| [Bits](docs/manual.md#bits) | 3-bit digitizer with separate bit outputs, and the reverse. |
| [Screen](docs/manual.md#screen) | Halftone dots, line screens and ordered dither. |

### Colour (pink)

| Module | Function |
|---|---|
| [Proc Amp](docs/manual.md#proc-amp) | Brightness, contrast, saturation, hue on RGB. |
| [Palette](docs/manual.md#palette) | Gradient colourizer: one signal through four colour stops, with shift and hard or smooth steps. |
| [Component](docs/manual.md#component) | RGB to YPbPr and back. |
| [Power](docs/manual.md#power) | Switches the picture on and off with a gate or trigger (cut, fade, line by line, scattered lines, old TV), with CV over each colour and monochrome. |
| [Fringe](docs/manual.md#fringe) | Pulls red and blue apart, sideways or outwards from the centre. |
| [Tube](docs/manual.md#tube) | The look of a picture tube: curved glass, scan lines, phosphor stripes, smear and dark corners. |

### Spatial and memory (green)

| Module | Function |
|---|---|
| [Rotate](docs/manual.md#rotate) | Rotates, zooms and shifts a ramp pair (feed its outputs to Shapes or anything position-driven). |
| [Warp](docs/manual.md#warp) | Moves any picture under the control of two signals: ripples, scan-line displacement, melting. |
| [Mirror](docs/manual.md#mirror) | Mirrors any picture left-right, top-bottom or four ways, or folds it into a kaleidoscope. |
| [Perspective](docs/manual.md#perspective) | Puts a picture or a grid on surfaces in 3D space (card, floor, corridor, tunnel, cube, ball), with relief, distance fog, and depth, position and mask outputs. |
| [Soften](docs/manual.md#soften) | Horizontal softener / edge enhancer. |
| [Edges](docs/manual.md#edges) | Triple high-pass filter / edge extractor. |
| [Bent](docs/manual.md#bent) | Overdriven, misbehaving enhancer. |
| [Feedback](docs/manual.md#feedback) | Previous frame with zoom, rotate, shift. |
| [Delay](docs/manual.md#delay) | Frame delay up to 31 frames, with freeze. A video signal on the time input gives slit-scan. |
| [Store](docs/manual.md#store) | Frame buffer: freeze, paint through a write key, trails, scroll and mosaic. Its outputs are one frame behind, so patching them back into its inputs is allowed. |
| [Lens](docs/manual.md#lens) | Bulge, pinch, twirl, fisheye and wrap-around lenses for any picture. |
| [Tiles](docs/manual.md#tiles) | Repeats any picture in a grid, with brickwork shift and mirrored tiles. |
| [Glow](docs/manual.md#glow) | Soft light around the bright parts of the picture. |

### Digital logic (blue)

| Module | Function |
|---|---|
| [Logic](docs/manual.md#logic) | Two-input gates: AND, OR, XOR, NAND, NOR, XNOR. |
| [Counter](docs/manual.md#counter) | 4-bit up/down counter with bit and staircase outputs. |
| [Shift](docs/manual.md#shift) | 4-bit shift register for bars, gates or whole pictures. |
| [Latch](docs/manual.md#latch) | Triple D flip-flop with shared clock. |

### Sound, rhythm and movement (yellow)

| Module | Function |
|---|---|
| [Spectrum](docs/manual.md#spectrum) | Five-band audio envelope follower (ordinary CV outputs) for audio-reactive patches. |
| [Hits](docs/manual.md#hits) | Finds kick, snare and hat hits in a track and sends triggers, with a tap tempo clock (ordinary voltages). |
| [Envelopes](docs/manual.md#envelopes) | Five ADSR envelope generators with gate, trigger and loop modes. One gate can fire all five. |
| [Motion](docs/manual.md#motion) | Moves up to four points along circles, figure eights, bounces and other paths, in time with a clock (ordinary voltages). |
| [Scanner](docs/manual.md#scanner) | Reads the picture along a line or circle and plays it as a pitched audio wave. |

## Getting the picture out

All on the Output module:

- **WINDOW** opens a separate output window. Drag it to any display, including a virtual one. To patch on one monitor, turn on **Keep output window on top** in the right-click menu, or press T in the window. OBS can capture it as a window.
- **FULLSCREEN** fills the display chosen in the right-click menu. Press F or Esc in the output window to toggle.
- **SHARE** sends the picture straight to other apps on the same computer, as a sender named "Theia". On Windows it uses Spout: OBS with the Spout plugin, Resolume and TouchDesigner can receive it. On macOS it uses Syphon: OBS with a Syphon source, VDMX, Resolume and MadMapper can receive it.
- **RECORD** writes H.264 `.mp4` (made by the processor or the graphics card) or ProRes `.mov` (right-click to choose), with the audio patched into AUD L and AUD R. The **START** and **STOP** jacks beside it take triggers, so a clock's RUN output or a MIDI start and stop can run the recording. Recording needs `ffmpeg` on the machine (`brew install ffmpeg` on macOS). Files go to `Movies/Theia` (or `Videos/Theia`) unless you choose another folder. Turn on **Frame-exact** in the right-click menu to record every frame in order, even when the patch is too heavy to run in real time. It is the way to record at 4K.

## Building

Needs the Rack 2 SDK.

```
make RACK_DIR=/path/to/Rack-SDK install
```

Spout (Windows) and Syphon (macOS) are built into the plugin from the source in `third_party/spout` and `third_party/syphon`, each under its own BSD 2-Clause license. Nothing extra needs downloading.

## License

GPL-3.0-or-later. See LICENSE.txt.

The Spout and Syphon sources in `third_party/` keep their own BSD 2-Clause licenses; see the license file in each folder.

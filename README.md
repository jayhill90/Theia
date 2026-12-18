# Theia

Analog-style video synthesis for VCV Rack 2. Patch video the way you patch audio: sync, ramps, oscillators, keyers, mixers and colour processors, then send the picture to a window, a second display, Syphon or a video file.

Theia is an original implementation. The module set follows the functions found in open DIY video synthesizer designs (the LZX Industries Cadet series and Syntonie's modules), but it uses no LZX or Syntonie names, artwork or circuit files, and is not affiliated with either.

**[Read the manual](docs/manual.md)** for every module and sixteen example patches you can open in Rack.

## Examples

These frames were rendered by Theia's engine in its headless test harness (the same shader graph and renderer the plugin uses in Rack), so they show the output picture, not the Rack interface.

![Three basic patches](docs/harness-renders.png)

Left to right: two VCOs and a ramp as red, green and blue; one VCO phase-modulating another; a Feedback patch with a soft-edged VCO pulse.

![Shapes, Polar, Keyer, Noise, Slices and Trace](docs/harness-new-modules.png)

A rotated shape from Rotate and Shapes used as the key in Keyer, over a Polar ramp coloured by Color in HSB mode. The background is Noise, a Slices ring and a Trace line.

![Store, Counter and Grid](docs/harness-digital.png)

Store leaving trails behind a drifting circle, Counter staircase bars and a Grid bit pattern.

## How it works

Rack's audio engine cannot run at video rates, so Theia does not push video down cables as samples. Every Theia module is a node in a shader graph. The Output module reads the cables between Theia modules, writes one GPU fragment shader for the whole patch and runs it once per video frame. Re-patching rebuilds the shader instantly.

- **Levels:** black to white is 0 to 5 V on the cable (the docs and shader code call this 0 to 1). Each cable is one channel, as on hardware: patch R, G and B separately.
- **CV and audio into video:** any Theia input also accepts ordinary Rack signals, with 5 V = 1.0. One frame's worth of samples is laid out from the top of the picture to the bottom, so an LFO moves the whole frame and audio-rate signals draw horizontal bars. Use **Scale** to convert +/-5 V or 0-10 V sources.
- **Time:** frames are locked to the audio engine's sample clock. **Sync** sets the format and gives you frame-locked CV (frame pulse, frame ramp, 1 V/oct of the frame rate) so audio oscillators can be tuned or hard-synced to the picture.
- **Cable loops** between video modules are broken with black. For video feedback use **Feedback**, which returns the previous output frame.
- Every patched video output also carries a voltage: its signal scanned corner to corner once per frame, 5 V = white. This needs an Output module in the patch.
- Counter, Shift and Latch replay their clock along each line (or column) in 96 steps, so they are blocky by nature and cost more GPU time than other modules.

## Modules

| Module | Function |
|---|---|
| Sync | Format master (720p, 1080p, NTSC, PAL, 4:3, square, vertical) and frame-locked CV outputs. Without one, the patch runs at 720p60. |
| Output | RGB encoder, monitor, output window, fullscreen, Syphon, recording. Only R patched = monochrome. THRU jacks pass the finished picture (R, G, B and black-and-white) on for more processing and a second Output. |
| Ramps | H and V ramps, inverted and triangle versions, phase shift. |
| VCO | Video oscillator: low, vertical (frame-rate) and horizontal (line-rate) ranges; free, V or H sync; sine, triangle, ramp, pulse. FM input: CV changes frequency, video modulates phase. |
| Quad | Quadrature oscillator, four phases. |
| Fader | Crossfader / VCA. With a key as CV it is a keyer. |
| Proc | Gain, bias, invert, clip. |
| Key | Hard / soft key generator. |
| Multiply | Four-quadrant multiplier. |
| Scale | Quad CV range converter. |
| Matrix | 3x3 matrix mixer / colourizer. |
| Combine | Min, max, sum, difference. |
| Folds | Triple wave folder. |
| Curves | Triple exp / log shaper. |
| Compare | Triple comparator with AND, OR, XOR. |
| Poster | Triple posterizer, 2 to 8 levels. |
| Rectify | Triple full-wave rectifier with 2:1 mix. |
| Proc Amp | Brightness, contrast, saturation, hue on RGB. |
| Component | RGB to YPbPr and back. |
| Soften | Horizontal softener / edge enhancer. |
| Bent | Overdriven, misbehaving enhancer. |
| Feedback | Previous frame with zoom, rotate, shift. |
| Source | Still image or looping video file (right-click to load). Video needs ffmpeg and plays without its audio. |
| Polar | Angle and radius ramps with movable centre and repeats. |
| Shapes | Diamond-to-circle-to-square shape with soft edge and gradient; accepts external ramps. |
| Drift | Ramps that scroll at a set speed. |
| Rotate | Rotates, zooms and shifts a ramp pair (feed its outputs to Shapes or anything position-driven). |
| Edges | Triple high-pass filter / edge extractor. |
| Color | Flat colour source, RGB or HSB knobs. |
| Keyer | Luma, chroma or external key, RGB foreground over RGB background. |
| Noise | Static: grey noise, snow and line noise with grain, rate and density. |
| Bits | 3-bit digitizer with separate bit outputs, and the reverse. |
| Trace | Draws audio, CV or video as a waveform line or fill. |
| Slices | Five adjacent soft keys from one signal. |
| Spectrum | Five-band audio envelope follower (ordinary CV outputs) for audio-reactive patches. |
| Logic | Two-input gates: AND, OR, XOR, NAND, NOR, XNOR. |
| Counter | 4-bit up/down counter with bit and staircase outputs. |
| Shift | 4-bit shift register. |
| Latch | Triple D flip-flop with shared clock. |
| Grid | Low-resolution bit patterns (XOR, AND, rings and animated variants) plus stepped ramps for pixelating anything position-driven. |
| Store | Frame buffer: freeze, paint through a write key, trails, scroll and mosaic. Its outputs are one frame behind, so patching them back into its inputs is allowed. |

## Getting the picture out

All on the Output module:

- **WINDOW** opens a separate output window. Drag it to any display, including a virtual one. OBS can capture it as a window.
- **FULLSCREEN** fills the display chosen in the right-click menu. Press F or Esc in the output window to toggle.
- **SYPHON** (macOS) publishes a server named "Theia". In OBS add a *Syphon Client* source; VDMX, Resolume, MadMapper and TouchDesigner see it too.
- **RECORD** writes H.264 `.mp4` or ProRes `.mov` (right-click to choose), with the audio patched into AUDIO L/R. Recording needs `ffmpeg` on the machine (`brew install ffmpeg` on macOS). Files go to `Movies/Theia` (or `Videos/Theia`) unless you choose another folder.

## Building

Needs the Rack 2 SDK.

```
make RACK_DIR=/path/to/Rack-SDK install
```

Syphon output is optional and only for local Intel-Mac builds: run `./get-syphon.sh` once, then build. Builds without it (including VCV Library builds) leave the SYPHON button inactive.

## License

GPL-3.0-or-later. See LICENSE.txt.

The optional Syphon framework fetched by `get-syphon.sh` is the Syphon SDK 5 from https://github.com/Syphon/Syphon-Framework, under its own BSD-style license (see the framework's headers).

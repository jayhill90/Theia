# Theia manual

Theia is a set of video synthesis modules for VCV Rack 2. This manual explains the ideas behind analog video synthesis and how they work in Rack, shows how other Rack modules can drive Theia, describes every module, and ends with thirty-three patches you can open and take apart.

- [Video synthesis in brief](#video-synthesis-in-brief)
- [From hardware to Rack](#from-hardware-to-rack)
- [How Theia works](#how-theia-works)
- [Your first patch](#your-first-patch)
- [Working with other Rack modules](#working-with-other-rack-modules)
- [Modules](#modules)
  - System: [Sync](#sync), [Output](#output), [Monitor](#monitor)
  - Generators: [Ramps](#ramps), [VCO](#vco), [Dual VCO](#dual-vco), [Quad](#quad), [Drift](#drift), [Polar](#polar), [Shapes](#shapes), [Color](#color), [Noise](#noise), [Grid](#grid), [Pattern](#pattern), [Trace](#trace), [Vector](#vector), [Titles](#titles), [Source](#source), [Clouds](#clouds), [Camera](#camera), [Receive](#receive)
  - Mixing and keying: [Fader](#fader), [Proc](#proc), [Sum](#sum), [Combine](#combine), [Multiply](#multiply), [Matrix](#matrix), [Key](#key), [Keyer](#keyer), [Switcher](#switcher), [Wipe](#wipe), [Layers](#layers), [Blend](#blend)
  - Shaping: [Scale](#scale), [Curves](#curves), [Folds](#folds), [Rectify](#rectify), [Nonlinear](#nonlinear), [Compare](#compare), [Slices](#slices), [Poster](#poster), [Bits](#bits), [Screen](#screen)
  - Colour: [Proc Amp](#proc-amp), [Palette](#palette), [Component](#component), [Power](#power), [Fringe](#fringe), [Tube](#tube)
  - Spatial and memory: [Rotate](#rotate), [Warp](#warp), [Mirror](#mirror), [Perspective](#perspective), [Soften](#soften), [Edges](#edges), [Bent](#bent), [Feedback](#feedback), [Delay](#delay), [Store](#store), [Lens](#lens), [Tiles](#tiles), [Glow](#glow)
  - Digital logic: [Logic](#logic), [Counter](#counter), [Shift](#shift), [Latch](#latch)
  - Sound, rhythm and movement: [Spectrum](#spectrum), [Hits](#hits), [Envelopes](#envelopes), [Motion](#motion), [Scanner](#scanner)
- [Patches](#patches)
- [If something looks wrong](#if-something-looks-wrong)

## Video synthesis in brief

Theia is modelled on analog video synthesizers such as the LZX and Syntonie systems. If you know audio synthesis, most of it carries over. There is one new idea: in video, time is position.

**The raster.** A video picture is drawn as a row of lines, each from left to right, starting at the top of the screen. When the bottom is reached, the next frame starts at the top again. At 720p 60 that is 60 frames a second and about 47,000 lines a second. A video signal is a voltage that says how bright the spot being drawn is at each moment. So when something happens in the signal decides where it shows on the screen.

**Frequency becomes pattern.** A wave that repeats ten times during one line draws ten bars side by side. A wave that repeats ten times during one frame draws ten bars stacked on top of each other. A wave slower than the frame rate changes the whole picture over time. These are the three ranges of Theia's VCO:

| RANGE | Frequency | Compared with | What you see |
|---|---|---|---|
| H | 10 kHz to 10 MHz | the line rate (47.28 kHz at 720p 60) | vertical bars, one for each cycle in a line |
| V | 20 Hz to 20 kHz | the frame rate (60 Hz) | horizontal bars, one for each cycle in a frame |
| LO | 0.02 to 20 Hz | slower than a frame | the whole picture fading or pulsing |

You see a little fewer bars than there are cycles, because part of every line and of every frame falls outside the visible picture, as it does on a real monitor. Engineers call that part blanking.

**Sync.** Bars stand still only if the wave starts at the same point on every line or in every frame. On hardware, a sync generator sends pulses to every oscillator for this. In Theia the VCO's SYNC switch does it: H restarts the wave on every line, V on every frame, and FREE lets it run. A free wave that is not an exact multiple of the line or frame rate drifts sideways or rolls. The Sync module is the sync generator: it sets the line and frame rate, which Theia calls the format, for the whole patch.

**Ramps are position.** A sawtooth wave at the line rate rises from left to right, so its voltage is the horizontal position. One at the frame rate is the vertical position. The Ramps module makes both. Anything that reshapes a voltage then reshapes space. A comparator on a horizontal ramp gives a vertical edge, and its threshold sets where the edge is. Adding the two ramps gives a diagonal. Shapes, Polar and Rotate do sums like these for you.

**Brightness is voltage.** In Theia black is 0 V and white is 5 V. Gain is contrast, an offset is brightness, and turning a signal upside down gives a negative (Proc). Adding two signals mixes their pictures. Multiplying them uses one as a mask for the other (Multiply, Fader).

**Colour is three signals.** Red, green and blue each have their own signal, and Output combines them, as the encoder does on hardware. The same signal on all three gives grey. Different signals give colour wherever they differ. Colourizing means making three signals out of one (Palette, Matrix, Color). Component converts to brightness and two colour signals, which is the form broadcast video uses.

**Keys.** A key is a signal used as a switch between two pictures: white shows one and black the other. It can come from brightness, from one colour, or from any shape. A soft key fades at its edge. A wipe is a key made from ramps. See Key, Keyer and Wipe.

**Modulation.** A signal patched into an oscillator's frequency or phase bends its bars. A slow voltage changes how many bars there are. A picture signal bends every bar by a different amount at every point.

**Filters are blur.** A low-pass filter cannot follow fast changes along a line, so it softens edges. A high-pass filter keeps only the changes, which leaves outlines. See Soften, Edges and Bent.

**Feedback.** Point a camera at its own monitor and the picture feeds on itself. In Theia the Feedback module hands back the frame before, zoomed, turned or shifted, to mix into the new one.

**Logic and memory.** A comparator turns a signal into on or off. Gates, counters and shift registers running at video rates then draw stripes, checks and steps (Logic, Counter, Shift, Latch, Grid, Bits). A frame buffer stores a whole picture (Store, Delay).

| On a hardware video synth | In Theia |
|---|---|
| Sync generator | Sync |
| Ramp generator | Ramps, Drift, Polar |
| Video oscillator | VCO, Dual VCO, Quad |
| Processing amplifier | Proc, Proc Amp |
| Mixer, fader, multiplier | Sum, Fader, Multiply, Matrix, Blend |
| Comparator, keyer | Key, Compare, Slices, Keyer, Wipe |
| Colourizer | Palette, Color, Matrix |
| Encoder and monitor | Output |
| Filters | Soften, Edges, Bent |
| Camera pointed at the monitor | Feedback |
| Frame buffer | Store, Delay |
| Video input | Source, Camera, Receive |
| Waveform monitor, vectorscope | Monitor |

## From hardware to Rack

**A picture is too fast for a Rack cable.** Rack works at audio rates, usually 48,000 values a second. One 720p frame has 921,600 points, and there are 60 frames a second, which is over 55 million values a second. So Theia does not send the picture down the cables as voltages. Each Theia module only describes what it does to the picture. The Output module follows the cables back from its inputs, collects those descriptions, and has the graphics card work out each frame. To you it still behaves like patching signals, but a few things follow from it:

- **Nothing is drawn without an Output.** Only modules whose cables lead to an Output are worked out. Monitor is the exception. Hits, Spectrum, Envelopes and Motion make ordinary voltages and run without one.
- **The frequencies are those of the hardware.** A VCO that reads 473 kHz is not making anything that fast inside Rack. The number tells you how many bars to expect: ten cycles in a line at 720p 60.
- **Controls arrive a frame late.** The picture shows the voltages of one frame ago, about a sixtieth of a second.
- **No sync cables.** Every Theia module is locked to the same format by itself. Without a Sync module the format is 720p 60.
- **Cable loops do not work.** A loop of video cables is cut and reads as black. Feedback and Store give you the frame before instead.
- **The picture is drawn as often as Rack draws its window.** A low setting in View > Frame rate makes the video choppy.

**What other modules see on a video cable.** Scopes, cable lights and audio modules need a real voltage. So each patched video output also carries a rough stand-in for its picture: 64 points along the line from the top-left corner to the bottom-right, once per frame, from 0 V for black to 5 V for white.

**What an ordinary voltage becomes in a picture.** Theia records every ordinary voltage that is patched into it and lays one frame of it, a sixtieth of a second at 60 frames a second, down the picture from top to bottom in 512 steps. The value is the same all along each line. That means:

- A steady or slow voltage is the same over the whole picture, and changes it from frame to frame.
- An audio signal draws horizontal bars, one for each cycle in a frame: one bar at 60 Hz, about seven at 440 Hz. The bars roll unless the frequency is a whole multiple of the frame rate.
- An ordinary voltage can never draw vertical bars. For that it would have to change within one line, which is far faster than Rack runs. Vertical detail comes from Theia's own oscillators and ramps.
- Only the first channel of a polyphonic cable is used.

**Voltage levels.**

| Signal | Usual range in Rack | At a picture input | At a CV jack under a knob |
|---|---|---|---|
| Theia picture signal | 0 to 5 V | black to white | the whole range of the knob |
| LFO or audio | -5 to 5 V | the lower half is below black: use Scale set to +/-5 | swings the knob both ways from its setting |
| Envelope, or a 0 to 10 V source | 0 to 10 V | the upper half is above white: use Scale set to 0-10 | 5 V is already the whole range: turn it down first |
| Gate, trigger, clock | 0 or 10 V | black or white | clock, trigger and gate inputs fire when the voltage rises past about 1 V |
| Pitch, 1 V per octave | about -5 to 5 V | | the V/OCT input of VCO and Quad: each volt doubles the number of bars |

Output shows 0 V and anything below it as black, and 5 V and anything above it as white.

## How Theia works

**Signals.** A cable between two Theia modules carries one picture signal: a brightness for every point on the screen. Black is 0 V and white is 5 V. Colour is made at the very end, by patching three signals into the R, G and B inputs of Output.

**Position makes pattern.** A horizontal ramp is a signal that is dark on the left and bright on the right. Almost everything else is made by bending, folding, comparing and mixing signals like that.

**Ordinary Rack signals work too.** Any Theia input accepts LFOs, envelopes, sequencers and audio. The signal is spread down the picture, one frame of it from top to bottom, so a slow LFO changes the whole frame and an audio-rate signal draws horizontal bars. 5 V counts as white; use Scale for bipolar or 0 to 10 V sources.

**Voltages on video cables.** Each patched video output also carries a real voltage, a scan of its signal from the top-left corner to the bottom-right once per frame. That is what lights the cables, and it lets you send video signals to scopes and audio modules.

**Output runs everything.** The picture is computed on the graphics card by the Output module. A patch with no Output module does nothing, and its cables stay dark.

**CV jacks.** Most knobs have a CV jack directly below or beside them. An unlabelled jack under a knob is that knob's CV input. 5 V sweeps roughly the whole range of the knob, added to its setting. A few that are computed once per frame (speeds, rates, Grid's pattern and bit selectors, Store's persistence and scroll, Mirror's mode, Pattern's pattern selector, Switcher's fade, Power's gate and time, Perspective's MOVE, Clouds' SPEED, Blend's MODE) respond to CV only, not to video signals.

**Bypass.** Bypassing a Theia module (right-click > Bypass) takes it out of the picture. Processors pass their input straight through, as if replaced by a cable; generators and anything with no obvious through path go black. Cables coming into a bypassed module stay lit, because the modules feeding it are still running.

**Loops.** A cable loop between video modules is cut and reads as black. For feedback use Feedback or Store, which hand back the previous frame.

**One-cable colour.** Modules that carry a colour picture have R, G and B jacks. When only the R input of such a module is patched, from the R output of another colour module, G and B follow automatically, so one cable carries the whole picture. It is on for modules you add from now on and off in patches saved before version 2.3, so old patches look the same. Switch it per module from the right-click menu. Patch G or B yourself and the module goes back to using exactly what is patched.

## Your first patch

1. Add **Output** and **VCO** from the Theia brand in the module browser.
2. Patch the VCO's **SIN** output to Output's **R** input. Vertical bars appear on Output's screen.
3. Turn **FREQ**. Flip **RANGE** and **SYNC** to **V** for horizontal bars.
4. Add **Ramps** and patch **H** to Output's **B** input, then a second VCO to **G**. You now have a colour picture.
5. Press **WINDOW** on Output to see it full size.

## Working with other Rack modules

Theia's inputs take voltages from any Rack module, and several Theia modules put out ordinary voltages for the rest of your rack.

**Three kinds of input.**

- **Picture inputs** (IN, A, B, R, G, B and the like) take a Theia picture signal or any voltage. A voltage is drawn as described in [From hardware to Rack](#from-hardware-to-rack).
- **CV jacks**, under or beside a knob, add to the knob's setting. 5 V covers about the whole range of the knob. A slow voltage moves the control for the whole picture. An audio signal changes it line by line, which shows as bands. A Theia picture signal sets it differently at every point of the screen. A few CV jacks are read once per frame and take voltages only; each module's page says which.
- **Clock, trigger and gate inputs** (CLOCK, GO, GATE, RESET, RESTART) take any Rack clock, trigger or gate.

**What to patch where.**

| You have | Patch it to | What happens |
|---|---|---|
| An LFO | Any CV jack: SPIN on Polar, X, Y or SIZE on Shapes, GAIN on Proc, AMT on Lens | Slow, repeating movement |
| An envelope fired by a gate | SIZE on Shapes, CV on Fader, AMOUNT on Glow or Fringe | A flash or a jump on every note |
| A sequencer's CV | LEVELS on Poster, THRESH on Key, SEL CV on Switcher, SEGS on Mirror, MODE on Blend | A different look on every step |
| A clock or a gate | CLOCK on Switcher or Motion, GO on Wipe, GATE on Power or Envelopes, CLOCK on Counter, Shift or Latch, RESTART on Source | Changes in time with the beat |
| A random or sample-and-hold voltage | SHIFT on Palette, ACROSS on Tiles, X WARP on Warp | Surprises |
| A pitch voltage | V/OCT on VCO or Quad | Each octave doubles the bars, so a keyboard plays patterns |
| An audio oscillator | Any picture input, IN on Trace, X and Y on Vector | Horizontal bars, a waveform, or a Lissajous figure |
| A whole mix | AUDIO on Spectrum or Hits | Five envelopes, one per frequency band, or a trigger for each kick, snare and hat |
| A MIDI controller | Rack's MIDI-Map module, mapped to any Theia knob or switch | Hands-on control |

**Getting the level right.** If a voltage does too much at a CV jack, put an attenuator or a VCA before it. For a picture input, Scale converts -5 to 5 V and 0 to 10 V signals to the 0 to 5 V that Theia expects.

**Smoothing steps.** A sequencer or a random source jumps from value to value, and the picture jumps with it. A slew limiter between the two turns the jumps into slides.

**Making bars from sound stand still.** An audio oscillator draws steady bars only at a whole multiple of the frame rate. Sync's V/OCT output is the frame rate as a pitch voltage: patch it to the V/OCT input of an audio oscillator that is set to C4, and the oscillator runs at exactly the frame rate. Each octave up doubles the bars. Sync's FRAME output into the oscillator's hard sync input also works, at any pitch.

**Sending Theia to other modules.**

- **Sync** has FRAME (a pulse at the start of every frame), RAMP (0 to 10 V over each frame), FIELD (a gate that flips every frame) and V/OCT. Put FRAME through a clock divider for rhythms that are locked to the picture.
- **Spectrum, Hits, Envelopes and Motion** put out ordinary voltages, so they can drive any module in Rack, not only Theia: Motion's X into a panner, or an envelope into a VCA.
- **Scanner** turns a line through the picture into an audio wave, and **Source** plays audio files through its AUD L and AUD R outputs.
- **Any video output** carries its 64-point scan. Into a scope it shows the signal. Into a mixer it is a drone at the frame rate whose tone follows the picture. Through a slew limiter or a low-pass filter it becomes a slow voltage that follows the picture's brightness.

**Following music.**


- **Pump with the kick.** Send your mix to Spectrum's AUDIO input and patch SUB to SIZE on Shapes. Turn GAIN until the shape jumps on each kick, and DECAY to set how fast it falls back.
- **Colour from the mix.** Patch Spectrum's MID and AIR outputs into Color's hue and brightness inputs.
- **Draw the sound.** Patch an audio signal into Trace and send LINE to Output. POS at the centre puts 0 V mid-screen.
- **Bars from pitch.** Patch an audio oscillator straight into Output or a Fader input. Its pitch sets the number of horizontal bars. Tune it with Sync's V/OCT output, or hard-sync it from FRAME, to make the bars stand still.
- **Sequenced pictures.** Any gate or stepped CV works on any Theia CV input: a sequencer into Poster's LEVELS CV, Key's THRESH CV or Polar's SPIN changes the picture in time with the pattern.
- **Record it.** Patch the same audio into Output's AUD L and AUD R inputs before pressing RECORD so the file has sound.

## Modules

### System

#### Sync

<img src="modules/Sync.png" alt="Sync panel" height="380" align="right">

Sets the video format for the whole patch and gives ordinary Rack modules frame-locked signals to follow. You only need one. Without a Sync module the patch runs at 1280x720, 60 fps.

Controls
- **FORMAT**: 720p 60, 1080p 60, 1080p 30, NTSC 640x480 59.94, PAL 768x576 50, 4:3 1440x1080, square 1080, vertical 1080x1920, 1440p 60, 4K 30, 4K 60. The two readouts show the size and frame rate.
- **Right-click menu > Patterns look the same in every format**: the picture is the one you get at 720p 60, whatever the format. VCO, Quad and Dual VCO draw as many bars and drift or roll at the same speed, sound and other Rack signals draw as many waves, and Noise grain and Store's mosaic keep their size. Feedback, Store trails and scrolling, Delay, Noise and Dual VCO's FRAMES range keep their speed at other frame rates. The readouts show the frequency actually in use. Off, oscillators keep their frequency in Hz, so the number of bars and how fast free-running ones drift or roll changes with the format, as on real hardware. Movement timed in seconds, such as Drift and Perspective's MOVE, is the same either way. It is on for Sync modules you add from now on and off in patches saved before version 2.3.5.

Outputs
- **FRAME**: 10 V pulse at the start of every frame.
- **RAMP**: 0 to 10 V ramp over each frame.
- **FIELD**: gate that alternates every frame.
- **V/OCT**: the frame rate as a pitch voltage. With matching patterns on it is an octave higher at 30 fps, so that the wave drawn stays the same.

Tips
- All four outputs are normal CV for audio modules, not video. Use FRAME to hard-sync an audio oscillator, or V/OCT to tune one to the frame rate; its waveform then stands still when patched into a Theia input.
- Higher formats cost more GPU time, roughly in line with the number of pixels: 1080p is 2.25 times 720p, 1440p is 4 times and 4K is 9 times. If Rack's frame rate drops, use a lower format. A good way to work is to patch at 720p with matching patterns on, then switch up to record.
- 1440p and 4K are meant for fast graphics cards. Long chains of Warp, Mirror, Soften and Edges are the most expensive.

<br clear="right">

#### Output

<img src="modules/Output.png" alt="Output panel" height="380" align="right">

Turns three signals into the final colour picture, shows it, and sends it out of Rack. Every patch needs one: it is the module that actually runs the video.

Controls
- **WINDOW**: opens a separate output window you can drag to any display.
- **FULLSCREEN**: fills the display chosen in the right-click menu. F or Esc in the output window toggles it.
- **Keep output window on top** (right-click menu, or T in the output window): the window stays in front of Rack while you patch. Each Output has its own setting, saved with the patch.
- **RECORD**: records to a video file. The status line under the screen shows the time and the saved file name.
- **SHARE**: sends the picture to other apps on the same computer, using Spout on Windows and Syphon on Mac. The sender is called Theia.
- **Right-click menu**: fullscreen display, keep on top, VSync, codec, recordings folder, ffmpeg location, and the options below.
- **Codec**: H.264, ProRes, or H.264 made by the graphics card. The graphics card encoder keeps up better at 1440p and 4K. It needs an ffmpeg that supports it (VideoToolbox on Mac; NVIDIA, AMD or Intel on Windows; NVIDIA or Intel on Linux). If none works, Theia uses the processor instead and says so when the file is saved.
- **Precision**: 16-bit (the default) keeps Feedback and Store trails smooth and lets them fade fully to black; 8-bit is the older behaviour and uses less graphics memory.
- **Logic detail**: 96, 192 or 384 steps per line for Counter, Shift, Latch and clocked Dual VCOs. More steps look finer and cost more GPU time.
- **Frame-exact recording**: while recording, Output drives Rack itself, one video frame at a time, so no frame is ever dropped or repeated. A heavy patch records slower than real time and plays back at the right speed. Rack's audio output is silent while it records; audio patched into AUD L and AUD R is still written to the file.
- **One-cable colour**: see How Theia works.

Inputs
- **R, G, B**: red, green and blue. With only R patched the picture is monochrome.
- **AUD L, AUD R**: audio to include in recordings.

Outputs
- **THRU OUT R, G, B**: the finished picture's three channels, for processing it further and sending the result to a second Output.
- **THRU OUT B+W**: the finished picture in black and white.

Tips
- A patch can have several Output modules, each with its own window, recording and SHARE feed. Patch one Output's THRU jacks through more modules into the next (see Two outputs).
- Recording needs ffmpeg installed on the computer. Files go to Movies/Theia (or Videos/Theia). They are stored and labelled as HD video (BT.709), so players show the colours as Rack does.
- The picture is rendered at Rack's screen frame rate, so a low setting in View > Frame rate makes video and recordings choppy.

<br clear="right">

#### Monitor

<img src="modules/Monitor.png" alt="Monitor panel" height="380" align="right">

Measures a picture and shows the result on its panel, the way a video engineer's waveform monitor and vectorscope do. Use it to see whether a signal reaches white, sits too dark, or which colours it holds.

Controls
- **SHOW**: LIGHT draws brightness for each column of the picture, with black at the bottom line, half at the middle line and white at the top. RGB does the same for red, green and blue on top of each other. SIDE BY SIDE puts the three next to each other. WHEEL is a vectorscope: grey sits in the middle and each colour moves out towards its own direction, further the stronger it is.

Inputs
- **R, G, B IN**: the picture to measure. With only R patched it is read as black and white.

Tips
- It has no outputs. Patch a second cable from the output you want to check; an output can feed any number of cables.
- It works from a small copy of the picture, 160 points across, so it costs almost nothing. Fine patterns show as a band, not as single lines.
- Signals above white or below black are shown at the top and bottom lines.
- It needs an Output module in the patch, like everything else.

<br clear="right">

### Generators

#### Ramps

<img src="modules/Ramps.png" alt="Ramps panel" height="380" align="right">

The basic position signals: a horizontal ramp that goes from black at the left to white at the right, and a vertical ramp from black at the top to white at the bottom. Most patterns start here.

Controls
- **H PHASE, V PHASE**: slide the ramp along and wrap it around.

Inputs
- **CV** (x2): phase modulation.

Outputs
- **H, V**: the ramps.
- **H INV, V INV**: reversed.
- **H TRI, V TRI**: triangle versions, bright in the middle.

Tips
- A ramp into Key gives a wipe. A ramp into a VCO's V/OCT input bends its bars.

<br clear="right">

#### VCO

<img src="modules/VCO.png" alt="VCO panel" height="380" align="right">

The video oscillator. At line-rate frequencies it draws vertical bars, at frame-rate frequencies horizontal bars, and below that it fades the whole screen. The readout shows the frequency.

Controls
- **FREQ, FINE**: frequency.
- **PW**: pulse width.
- **RANGE**: H (10 kHz to 10 MHz, vertical bars), V (20 Hz to 20 kHz, horizontal bars), LO (0.02 to 20 Hz).
- **SYNC**: H restarts the wave on every line, V on every frame, FREE lets it run. Synced patterns stand still; free ones drift and roll.
- **FM AMT**: amount for the FM input.

Inputs
- **FM**: from a CV source it changes the frequency; from a video source it bends the phase (see Wobble).
- **V/OCT**: 1 V/oct from CV, or direct phase modulation from video.
- **PW**: pulse width.

Outputs
- **SIN, TRI, RAMP, PULSE**.

Tips
- For steady vertical bars use RANGE H with SYNC H. For steady horizontal bars use RANGE V with SYNC V.
- PULSE is the natural clock for Counter, Shift and Latch.

<br clear="right">

#### Dual VCO

<img src="modules/DualVCO.png" alt="Dual VCO panel" height="380" align="right">

Two identical oscillators in one module, A on the left and B on the right. Each covers everything from line-rate patterns down to motion that takes many seconds, in eight ranges. The readout shows the range and the frequency.

Controls
- **FREQ**: tunes across the range, 100:1 from one end to the other.
- **RANGE**: eight positions, counter-clockwise to clockwise. **H LOCK**: 20 kHz to 2 MHz, restarts on every line, for steady vertical bars. **V+ LOCK**: 300 Hz to 30 kHz, restarts on every frame, for steady horizontal bars. **V- LOCK**: 6 to 600 Hz, restarts on every frame, for a few wide bars or a gradient. **SECONDS**: one cycle in 20 s down to 0.2 s. **FRAMES**: one cycle in 100 frames down to 1 frame, always a whole number of frames. **V- FREE, V+ FREE, H FREE**: the same three bands without the restart, so the pattern drifts and rolls.
- **CV AMT**: amount for the CV input, can be negative.

Inputs
- **CV**: from a CV source it changes the frequency exponentially; at full CV AMT, 5 V covers the whole 100:1 range. From a video source it bends the phase, as on VCO.
- **CLOCK**: restarts the wave. In the three LOCK ranges it restarts at every rising edge of the clock. In the other ranges the wave is held at its start for as long as the clock is high and runs when it goes low.

Outputs
- **SQR, SIN, PARAB** (parabola: a rounded hump, bright in the middle), **2 RAMP** (two ramps per cycle), **TRI**, for each oscillator.

Tips
- Use one half for a pattern and the other in SECONDS or FRAMES to move it.
- FRAMES gives loops that repeat exactly, which is useful for recordings that must loop cleanly.
- Patch another oscillator's pulse into CLOCK in H LOCK to chop the bars into repeating groups (see Clocked bars).
- A video clock is followed in 96 steps along the line or column, as in Counter, so restarts land on that grid, one frame late. A clock from an ordinary Rack module costs nothing extra; in the LOCK ranges it has no visible effect, because the wave already restarts every line or frame.

<br clear="right">

#### Quad

<img src="modules/Quad.png" alt="Quad panel" height="380" align="right">

A sine oscillator with four outputs a quarter-turn apart. Mostly used slow, as a pair of LFOs that move something in a circle.

Controls
- **FREQ**, **RANGE** (same three ranges as VCO).

Inputs
- **V/OCT**.

Outputs
- **0, 90, 180, 270**: the four phases.

Tips
- Patch 0 and 90 into a module's X and Y inputs to orbit it (see Feedback comet).

<br clear="right">

#### Drift

<img src="modules/Drift.png" alt="Drift panel" height="380" align="right">

Ramps that scroll by themselves at a speed you set.

Controls
- **H SPEED, V SPEED**: direction and speed, up to four screens per second.
- **RESET**: back to the start position.

Inputs
- **CV** (x2): speed, CV only.

Outputs
- **H, V, H TRI, V TRI**.

Tips
- Into Shapes' H IN and V IN it carries the shape across the screen.

<br clear="right">

#### Polar

<img src="modules/Polar.png" alt="Polar panel" height="380" align="right">

Position signals measured around and outward from a point instead of across and down: an angle ramp that sweeps around the centre, and a radius ramp that grows outward.

Controls
- **X, Y**: move the centre.
- **SPIN**: rotate the angle ramp.
- **REPEATS**: how many times the angle ramp repeats around the circle (1 to 12).

Inputs
- **X, Y, SPIN** and **REPEATS** CV.

Outputs
- **ANGLE**, **RADIUS**, **ANG TRI** (angle triangle, no seam), **CONE** (inverted radius).

Tips
- RADIUS into Folds gives rings. ANGLE into Color's hue gives a colour wheel.

<br clear="right">

#### Shapes

<img src="modules/Shapes.png" alt="Shapes panel" height="380" align="right">

Draws one shape that morphs from diamond through circle to square.

Controls
- **X, Y, SIZE**: position and size.
- **SHAPE**: diamond, circle (centre), square.
- **ASPECT**: tall to wide.
- **SOFT**: edge softness.

Inputs
- A CV jack under each of the six knobs.
- **H IN, V IN**: optional ramps to draw the shape with, in place of the built-in ones.

Outputs
- **SHAPE**, **INV**, **GRAD** (a gradient, bright at the centre).

Tips
- Whatever you feed H IN and V IN decides where the shape is drawn: Rotate turns it, Drift moves it, Grid pixelates it, and a wobbling VCO melts it.

<br clear="right">

#### Color

<img src="modules/Color.png" alt="Color panel" height="380" align="right">

Three steady levels, for flat colours and offsets.

Controls
- **HSB / RGB**: whether the knobs set red, green, blue or hue, saturation, brightness.
- **R/H, G/S, B/B**.

Inputs
- One CV per knob.

Outputs
- **R, G, B**.

Tips
- In HSB mode, patch any signal into the hue input to turn its grey levels into rainbow colours.

<br clear="right">

#### Noise

<img src="modules/Noise.png" alt="Noise panel" height="380" align="right">

Video static.

Controls
- **GRAIN**: size of the noise blocks, 1 to 64 pixels.
- **DENS**: how much of the SNOW output is white.
- **RATE**: how often the pattern changes, down to frozen.

Inputs
- **GRAIN, DENS** and **RATE** CV.

Outputs
- **NOISE** (grey levels), **SNOW** (black and white), **LINES** (one value per row).

<br clear="right">

#### Grid

<img src="modules/Grid.png" alt="Grid panel" height="380" align="right">

A low-resolution pattern instrument. It divides the screen into cells and computes a number for each cell from its column and row, the way early computer graphics did.

Controls
- **CELLS**: 2 to about 160 cells across.
- **PATT**: X xor Y, X and Y, X or Y, X times Y, and four that animate with an internal counter.
- **BITS**: which three bits of the result go to the bit outputs.
- **SPEED**: counter speed and direction.

Inputs
- A CV jack under each knob.
- **X IN, Y IN**: optional ramps in place of the built-in ones.

Outputs
- **X, Y**: stepped ramps.
- **LEVEL**: the pattern as 256 grey levels.
- **BIT C, B, A**: three bits of the pattern, for colour.

Tips
- The X and Y outputs pixelate anything that accepts ramps, such as Shapes or Rotate.

<br clear="right">

#### Pattern

<img src="modules/Pattern.png" alt="Pattern panel" height="380" align="right">

Test patterns for setting up displays and checking a signal path.

Controls
- **PATTERN**: colour bars, grey steps, grid with circle and centre cross, checkerboard, ramps.
- **SIZE**: size of the grid and checkerboard squares.

Inputs
- **CV** beside PATTERN: steps through the five patterns over 0 to 5 V. CV only.
- **CV** beside SIZE.

Outputs
- **R, G, B**.

Tips
- The circle in the grid is round only when the display shows the picture at the right shape.
- Colour bars and the checkerboard are good sources to try Warp, Mirror and Delay on.

<br clear="right">

#### Trace

<img src="modules/Trace.png" alt="Trace panel" height="380" align="right">

Draws a signal as a waveform, like an oscilloscope. It shows one video frame of the input from left to right.

Controls
- **HGT** (height), **POS** (where 0 V sits), **THK** (line thickness).

Inputs
- **IN**: audio, CV or video.
- A CV jack under each knob.

Outputs
- **LINE**, **FILL** (white below the waveform).

Tips
- One frame is about 16 ms, so low notes show only a cycle or two. An audio oscillator synced to Sync's FRAME output stands still.

<br clear="right">

#### Vector

<img src="modules/Vector.png" alt="Vector panel" height="380" align="right">

Draws two signals against each other, one across and one up, like an oscilloscope in X-Y mode. Two sine waves give Lissajous figures.

Controls
- **SIZE**, **THK** (line thickness).
- **+/-5 / 0-5**: whether the signals swing around zero (audio, LFOs) or run from 0 to 5 V (video, envelopes).

Inputs
- **X, Y**: audio, CV or video.
- A CV jack under each knob.

Outputs
- **OUT**: the figure.

Tips
- Two audio oscillators a fifth apart, synced to Sync's FRAME output, draw a steady knot.
- It shows one video frame of the signals in 96 points, so very high notes turn into scribble.
- With ordinary voltages at X and Y it costs very little GPU time. A video signal at X, Y or SIZE makes every pixel measure the whole line itself, which is much slower.

<br clear="right">

#### Titles

<img src="modules/Titles.png" alt="Titles panel" height="380" align="right">

Puts text on screen as a key signal: white letters on black.

Controls
- **X, Y, SIZE**.
- **Right-click menu > Text**: type the text; use | to start a new line. The readout shows it.
- **Right-click menu > Font**: three built-in fonts (sans, bold, mono), every font installed on this computer, listed by first letter, or any font file you choose (.ttf, .otf, .ttc).

Inputs
- A CV jack for X, Y and SIZE.

Outputs
- **TEXT**, **INV**.

Tips
- Send TEXT to Fader's CV input or Keyer's EXT KEY to cut the letters out of one picture and fill them with another.
- Titles are drawn by Rack's interface, so the module's panel must be on screen at least once for the text to appear.
- A patch remembers an installed font by where its file is. Opened on a computer without that font, the text still shows, in a built-in font, and the Font menu says the font was not found.

<br clear="right">

#### Source

<img src="modules/Image.png" alt="Source panel" height="380" align="right">

Plays a still image, a video file or an audio file.

Controls
- **ZOOM, X, Y**
- **RATE**: playback speed, from paused through normal (1x) to 4x. For video, below 1x frames are held and above 1x frames are skipped. For audio it works like tape speed: the pitch goes up and down with it.
- **LOOP / ONCE**: loop the file for ever, or play it once. Video holds its last frame; audio goes silent.
- **Right-click menu**: Load image, video or audio, Restart, Clear.

Inputs
- A CV jack under each knob.
- **RESTART**: a trigger starts the file again from the beginning. Audio restarts exactly on the trigger; for video see the tips.

Outputs
- **R, G, B, Y**.
- **END**: goes high when a play-once file has finished, and low again when it restarts.
- **AUD L, AUD R**: the sound of an audio file, up to 5 V either way. Mono files play on both. Patch them to your mixer, to Spectrum or Trace, or to Output's AUD L and AUD R so recordings have the sound.

Tips
- Video and audio files need ffmpeg installed. Video plays without its sound.
- Audio files can be WAV, AIFF, FLAC, MP3, M4A, AAC, Ogg, Opus, WMA or CAF. They are held in memory (about 12 MB a minute, up to 90 minutes), so looping and restarting are instant. For loops with no gap use WAV, AIFF or FLAC; compressed formats often add a little silence at the end.
- Audio plays with or without an Output module in the patch, and R, G, B and Y stay black. To see and hear a file, use a second Source for the picture.
- To use a video's own sound, save it as an audio file and load that in a second Source. A trigger into both RESTART jacks starts them close together, but not frame-exact.
- Video files are decoded at up to the size of the picture format, so a 4K file is sharp in a 4K patch. Decoding 4K at full speed takes a fast processor; if playback runs slow, use a smaller file.
- Playback only runs forwards. Very high video rates depend on how fast the computer can decode the file.
- A video restart takes a moment, because the file is reopened: expect the first frame a fraction of a second after the trigger, not on the exact beat.
- Patch END back into RESTART through a delay or a sequencer to replay the clip on your own schedule.

<br clear="right">

#### Clouds

<img src="modules/Clouds.png" alt="Clouds panel" height="380" align="right">

Moving organic patterns: soft clouds, and a field of cells with their walls. None of the other generators can make these.

Controls
- **SIZE**: from a few large shapes to many small ones.
- **DETAIL**: how much fine structure the clouds have.
- **SPEED**: how fast the pattern changes. At the middle it stands still; left of the middle it runs backwards.

Inputs
- **CV** under SIZE and SPEED.
- **X, Y**: a voltage slides the pattern sideways or up and down. A picture signal bends it, a different amount at every point.

Outputs
- **CLOUD**: the clouds.
- **CELLS**: the cells, bright in the middle of each.
- **WALLS**: thin bright lines between the cells.

Tips
- CLOUD into Palette gives smoke, fire or marble, depending on the colours.
- Patch one Clouds into the X and Y of another for swirling, liquid shapes.
- CLOUD into Warp's X WARP and Y WARP makes any picture wobble like a reflection in water.
- CLOUD costs about as much GPU time as two or three ordinary modules. CELLS and WALLS cost a little less.

<br clear="right">

#### Camera

<img src="modules/Camera.png" alt="Camera panel" height="380" align="right">

A live picture from a webcam or a capture card. It uses ffmpeg, like recording and the Image module's video playback.

Controls
- **FIT / FILL**: FILL covers the whole picture and cuts off what does not fit. FIT shows all of the camera's picture, with black bars.
- **MIRROR**: swaps left and right, as in a mirror.
- **Right-click menu > Camera**: the cameras ffmpeg can find. **Start the camera again** helps after one was unplugged. **Upside down** turns the picture over.

Outputs
- **R, G, B**; **B+W**: brightness.

Tips
- The readout shows the camera's name, or what went wrong.
- On a Mac, the system decides whether Rack may use the camera. If the readout says there is no picture, Rack has probably not been given permission, and the Receive module with a Syphon camera app is the way round it.
- The picture is at most 1280x720 and arrives a few frames late, as with any webcam.
- Capture cards for cameras and video mixers show up in the list as cameras.

<br clear="right">

#### Receive

<img src="modules/Receive.png" alt="Receive panel" height="380" align="right">

A live picture from another program on the same computer, through Syphon on a Mac or Spout on Windows. It is the other half of Output's SHARE button. The picture stays on the graphics card, so it costs almost nothing.

Controls
- **FIT / FILL**: FILL covers the whole picture and cuts off what does not fit. FIT shows all of it, with black bars.
- **MIRROR**: swaps left and right.
- **Right-click menu > Sender**: which program to take the picture from. *First one found* takes whatever is being shared. **Upside down** turns the picture over, for a sender that has it the other way up.

Outputs
- **R, G, B**; **B+W**: brightness.

Tips
- The readout shows the sender, or *Waiting for a sender* until one appears. If the sender stops and starts again, the picture comes back by itself.
- Many VJ programs, media players and camera apps can send through Syphon or Spout, which makes this the way to bring in a camera, a browser window or another synth.
- Not available on Linux.

<br clear="right">

### Mixing and keying

#### Fader

<img src="modules/Fader.png" alt="Fader panel" height="380" align="right">

Crossfades between two signals. With CV it is a voltage-controlled mixer; with a key signal as CV it becomes a keyer.

Controls
- **A <> B**: the fade.
- **AMT**: CV amount, can be negative.

Inputs
- **A, B**, **CV**.

Outputs
- **OUT**.

Tips
- With nothing in B it is a VCA for A.

<br clear="right">

#### Proc

<img src="modules/Proc.png" alt="Proc panel" height="380" align="right">

Gain and offset for one signal: contrast, brightness and inversion.

Controls
- **GAIN**: -2 to 2. Negative values invert.
- **BIAS**: brightness offset.

Inputs
- **IN**, **CV** for gain and bias.

Outputs
- **OUT** (clipped to 0 to 5 V), **INV**.

Tips
- A gain just under 1 in a feedback loop makes trails fade out.

<br clear="right">

#### Sum

<img src="modules/Sum.png" alt="Sum panel" height="380" align="right">

A dual summing and distribution amplifier. Each section, A and B, adds three signals, subtracts a fourth, and gives the result on three outputs.

Inputs
- **+** (x3): added together.
- **-**: subtracted from the total.

Outputs
- **OUT** (x3): three copies of the section's sum. The sum is not clipped, so follow it with Proc if it goes past white.

Tips
- With nothing patched into B's first + input, B starts from A's sum. One signal into A then appears on all six outputs, and anything patched into B is added to or subtracted from A's mix.
- Subtracting a signal from itself delayed or shifted leaves only what changed: try a shape minus the same shape moved slightly.

<br clear="right">

#### Combine

<img src="modules/Combine.png" alt="Combine panel" height="380" align="right">

Four ways of combining two signals at once.

Inputs
- **A, B**.

Outputs
- **MIN** (darker of the two), **MAX** (lighter), **SUM**, **DIFF** (difference).

Tips
- MAX overlays shapes; MIN keeps only where they overlap.

<br clear="right">

#### Multiply

<img src="modules/Multiply.png" alt="Multiply panel" height="380" align="right">

Multiplies two signals. The panel reads MULT.

Controls
- **RING / UNI**: UNI is plain A x B (black wherever either is black). RING multiplies around mid grey, like a ring modulator.

Inputs
- **A, B**.

Outputs
- **A x B**.

<br clear="right">

#### Matrix

<img src="modules/Matrix.png" alt="Matrix panel" height="380" align="right">

A 3-in, 3-out mixer. Each output has its own knob for each input. With one pattern per input and R, G, B on the outputs it is a colourizer.

Controls
- Nine knobs, -1 to 1. Row = output, column = input. The default passes A, B, C straight through.

Inputs
- **A, B, C**.

Outputs
- **1, 2, 3**.

<br clear="right">

#### Key

<img src="modules/Key.png" alt="Key panel" height="380" align="right">

Turns a signal into a key: white where the signal is above the threshold, black where it is below.

Controls
- **THRESH**
- **SOFT**: 0 gives a hard edge.

Inputs
- **IN**; **CV** for threshold and softness.

Outputs
- **KEY**, **INV**.

Tips
- Send KEY to Fader's CV input to cut between two pictures along that edge.

<br clear="right">

#### Keyer

<img src="modules/Keyer.png" alt="Keyer panel" height="380" align="right">

Places an RGB foreground over an RGB background.

Controls
- **MODE**: EXT uses the EXT KEY input, LUM keys on the foreground's brightness, CHR keys out a colour.
- **THRESH, SOFT**
- **HUE**: the colour removed in CHR mode.
- **INVERT**

Inputs
- **FG R, G, B**, **BG R, G, B**, **EXT KEY**; **CV** for threshold, softness and hue.

Outputs
- **KEY** (white = foreground), **R, G, B**.

<br clear="right">

#### Switcher

<img src="modules/Switcher.png" alt="Switcher panel" height="380" align="right">

Holds up to four complete colour pictures (scenes) and shows one at a time, cutting or crossfading between them on a clock or CV.

Controls
- **SCENE**: which scene shows.
- **LENGTH**: how many scenes the clock cycles through, 2 to 4.
- **FADE**: crossfade time, from a hard cut up to 4 seconds.

Inputs
- **R, G, B** for scenes 1 to 4. A scene with only R patched is monochrome.
- **CLOCK**: each pulse moves to the next scene. CV only.
- **RESET**: back to the scene set by the knob.
- **SEL CV**: picks a scene directly; 5 V spans all four.
- **FADE CV**: crossfade time. CV only.

Outputs
- **R, G, B**. The lights show which scene is on screen.

Tips
- Clock it from your sequencer to cut pictures on the beat.

<br clear="right">

#### Wipe

<img src="modules/Wipe.png" alt="Wipe panel" height="380" align="right">

Moves from one colour picture to another behind a shape, as a broadcast switcher does. Stop halfway and it is a split screen.

Controls
- **SHAPE**: sixteen shapes, from a plain edge to a circle, clock hand, blinds, star, spiral and random blocks. The readout shows the name.
- **WIPE**: how far the wipe has gone. Fully left is picture A, fully right is picture B.
- **REPEAT**: copies of the shape across and down.
- **X, Y**: the centre of the shape. Shapes without a centre ignore them.
- **SOFT**: softens the edge.
- **BORDER** and **COLOR**: a coloured line along the edge. COLOR is white when fully left.
- **GO**: wipes to the other picture by itself. **TIME** sets how long that takes, up to 4 seconds.
- **REV**: B closes in from the outside instead of opening from the inside.

Inputs
- A CV jack under each knob except TIME. SHAPE and REPEAT respond to CV only.
- The jack under **GO** takes a trigger. CV only.
- **A R, G, B** and **B R, G, B**: the two pictures. With only R patched a picture is monochrome.
- **SHAPE** (bottom row): your own wipe shape. Dark parts change first, bright parts last.

Outputs
- **R, G, B**: the result.
- **KEY**: white where B shows.
- **BORDER**: white on the border.

Tips
- Patch BAR from Hits into GO to change pictures every four beats.
- Patch Noise or the ANGLE output of Polar into the lower SHAPE jack for wipes of your own.
- Audio in the WIPE jack makes the edge ripple down the screen.

<br clear="right">

#### Layers

<img src="modules/Layers.png" alt="Layers panel" height="380" align="right">

Colours up to four shapes and stacks them, so that the ones in front cover the ones behind.

Controls
- Four rows, one for each layer. Layer 1 is in front and layer 4 at the back.
- **HUE, SAT, LEVEL**: the colour of the layer.
- **ADD**: up, the colours add where layers overlap, like coloured lights. Down, the front layer covers the others.

Inputs
- **1** to **4**: the shapes. White is solid, black is clear and grey is see-through.
- **SHADE**: multiplies the brightness of the layer, so a picture here shows as shading or texture.
- **HUES**: turns the hue of all four layers together.
- **BACK R, G, B**: the picture behind the layers. With only R patched it is monochrome.

Outputs
- **KEY** on each row: the part of that layer you can see.
- **R, G, B**: the result.

Tips
- Patch the GRAD output of a Shapes module into SHADE to make its shape look round.
- Soft edges on a shape give soft edges on the layer.
- Use a KEY output to put something else, such as a video, exactly where that layer shows.

<br clear="right">

#### Blend

<img src="modules/Blend.png" alt="Blend panel" height="380" align="right">

Puts one colour picture on top of another in fourteen ways, like the blend modes of a paint program. The readout shows the mode.

Controls
- **MODE**: Normal, Add, Subtract, Multiply, Screen, Overlay, Hard light, Soft light, Lighten, Darken, Difference, Exclusion, Dodge, Burn.
- **MIX**: how much of the blend you get. All the way left is picture A alone.

Inputs
- **A R, A G, A B**: the picture underneath.
- **B R, B G, B B**: the picture on top.
- **CV** under MODE and MIX. 5 V on MODE runs through all fourteen.

Outputs
- **R, G, B**.

Tips
- Multiply darkens and Screen lightens: they are the two to try first. Difference turns two similar pictures into bright outlines.
- Normal with a signal in the MIX jack is a keyer: white in the signal shows B, black shows A.
- Both pictures are limited to the range from black to white before they are blended.

<br clear="right">

### Shaping

#### Scale

<img src="modules/Scale.png" alt="Scale panel" height="380" align="right">

Converts ordinary Rack voltage ranges to the 0 to 5 V video range. Four channels.

Controls
- One switch per channel: **0-5** passes through, **+/-5** maps bipolar signals, **0-10** halves.

Inputs
- **IN** x4.

Outputs
- **OUT** x4.

Tips
- Use the middle position for audio and bipolar LFOs so their negative half is not lost.

<br clear="right">

#### Curves

<img src="modules/Curves.png" alt="Curves panel" height="380" align="right">

Three curve shapers: bend the mid-tones darker or lighter without moving black and white.

Controls
- One knob per channel, exponential to logarithmic.

Inputs
- **IN** and **CV** per channel.

Outputs
- **OUT** x3.

<br clear="right">

#### Folds

<img src="modules/Folds.png" alt="Folds panel" height="380" align="right">

Three wave folders. As gain rises the signal folds back on itself, so one ramp becomes many bands.

Controls
- **FOLD**: gain, 1 to 12.

Inputs
- **IN**, **CV**.

Outputs
- **OUT**.

<br clear="right">

#### Rectify

<img src="modules/Rectify.png" alt="Rectify panel" height="380" align="right">

Adds two signals and folds the result around mid grey. Three channels.

Inputs
- **A, B** per channel.

Outputs
- **OUT** per channel.

Tips
- Two sine VCOs into one channel give the classic plasma pattern.

<br clear="right">

#### Nonlinear

<img src="modules/Nonlinear.png" alt="Nonlinear panel" height="380" align="right">

Three fixed functions: logic that works on grey levels, a rectifier, and gamma. There are no knobs, only two NEG switches.

Controls
- **NEG A**: inverts input A before the logic.
- **NEG** (gamma): inverts the gamma input first, so the curves bend the other way.

Inputs
- **A, B**: the two signals for the logic section.
- **IN** (rectifier): the signal to fold or split.
- **IN** (gamma): the signal to reshape.

Outputs
- **MIN**: the darker of A and B at each point. **MAX**: the lighter. **ABS**: the difference between them, whichever is larger (an analog XOR: black where they match). **INTER**: A wherever A is lighter than B, black elsewhere. **CLIP**: only the amount by which A rises above B. Unlike Logic, nothing is forced to black or white, so gradients and soft edges survive.
- **MIRROR**: folded around mid grey. Black and white both become black and mid grey becomes white, so a triangle or ramp comes out as a triangle at twice the frequency. **DARKS**: the darker half of the range stretched to full range, with everything above mid grey white. **LIGHTS**: the lighter half stretched to full range, with everything below mid grey black.
- **SQUARE**: darkens the mid greys. **LOG**: brightens them. Black and white stay where they are.

Tips
- MIN and MAX of two gradients give soft-edged overlaps and unions; ABS of a horizontal and a vertical triangle gives a diamond lattice.
- DARKS and LIGHTS split one signal into two layers you can colour separately, for example through Matrix.
- Flip NEG A to turn MIN into a soft mask: B shows only where A is dark.
- MIN, MAX and MIRROR overlap with Combine and Rectify; this module collects the fixed versions in one place.

<br clear="right">

#### Compare

<img src="modules/Compare.png" alt="Compare panel" height="380" align="right">

Three comparators plus logic on their results.

Controls
- **THR** per channel.

Inputs
- **IN** and threshold **CV** per channel.

Outputs
- **OUT** x3, and **AND, OR, XOR** of the channels that are patched.

<br clear="right">

#### Slices

<img src="modules/Slices.png" alt="Slices panel" height="380" align="right">

Splits the brightness range into five bands. Each output is white only where the input falls in its band.

Controls
- **SHIFT**: slides the bands through the levels (wraps around).
- **SOFT**.

Inputs
- **IN**; **CV** for shift (left) and softness (right).

Outputs
- **1 to 5**.

Tips
- Feed three of the bands to Matrix for a different colour per band.

<br clear="right">

#### Poster

<img src="modules/Poster.png" alt="Poster panel" height="380" align="right">

Reduces smooth signals to a few flat levels. Three channels share one setting.

Controls
- **LEVELS**: 2 to 8.

Inputs
- **CV**, **IN** x3.

Outputs
- **OUT** x3.

<br clear="right">

#### Bits

<img src="modules/Bits.png" alt="Bits panel" height="380" align="right">

Splits a signal into three on/off bit signals, and builds a signal back from three bits.

Inputs
- **IN**; and **4, 2, 1** in the lower section.

Outputs
- **4, 2, 1** bit outputs; **OUT** (8 levels).

Tips
- Cross the bits over between the two sections to scramble a ramp's levels.

<br clear="right">

#### Screen

<img src="modules/Screen.png" alt="Screen panel" height="380" align="right">

Turns smooth brightness into print and pixel textures: dots that grow, lines that swell, or a dither pattern in a few levels.

Controls
- **SIZE**: size of the dots, lines or dither pixels.
- **ANGLE**: turns the grid of dots or lines.
- **DOTS / LINES / DITHER**: the kind of screen.
- **LEVELS**: for DITHER, how many brightness levels are left, from 2 to 8.

Inputs
- **R IN, G IN, B IN**.
- **CV** under SIZE and ANGLE.

Outputs
- **R, G, B**.

Tips
- Each colour gets its own dots, so a colour picture comes out like a comic-book print.
- DITHER with 2 levels and a small SIZE gives the look of early computer graphics. It is not affected by ANGLE.
- Put it after Soften or Glow: screens show soft gradients best.

<br clear="right">

### Colour

#### Proc Amp

<img src="modules/ProcAmp.png" alt="Proc Amp panel" height="380" align="right">

Brightness, contrast, saturation and hue for a whole RGB picture.

Controls
- **BRIGHT, CONTR, SAT, HUE**.

Inputs
- A CV for each; **R, G, B IN**.

Outputs
- **R, G, B**.

<br clear="right">

#### Palette

<img src="modules/Palette.png" alt="Palette panel" height="380" align="right">

Colours one grey signal through four colours of your choosing. Black to white runs from colour 1 through 2, 3 and 4 and back round to 1.

Controls
- **HUE 1 to 4** (top row) and **LVL 1 to 4** (second row): the hue and brightness of each colour.
- **SAT**: saturation of all four.
- **SHIFT**: slides the signal through the colours, wrapping around.
- **SMOOTH**: on blends from one colour to the next; off gives four flat bands.

Inputs
- **IN**: the signal to colour.
- A CV jack under every **HUE** and **LVL** knob, and one beside **SAT** and **SHIFT**. 5 V turns a hue once round the colour wheel, or raises a level from zero to full. 5 V on SHIFT goes once through all four colours.

Outputs
- **R, G, B**.

Tips
- A slow LFO into the SHIFT CV cycles the colours. Separate LFOs into the four HUE jacks make a palette that never quite repeats.
- Turn a LVL knob down and patch an envelope into its jack to make one colour flash with a drum.
- The jacks take video too: a ramp into a HUE jack makes that colour vary across the screen.
- Set a LVL to zero for a black band between colours.

<br clear="right">

#### Component

<img src="modules/Component.png" alt="Component panel" height="380" align="right">

Converts RGB to luma and two colour-difference signals, and back.

Inputs
- **R, G, B** (top section); **Y, Pb, Pr** (bottom).

Outputs
- **Y, Pb, Pr**; **R, G, B**.

Tips
- Process Y alone to change brightness without touching colour, or swap Pb and Pr for false colour.

<br clear="right">

#### Power

<img src="modules/Power.png" alt="Power panel" height="380" align="right">

Switches a colour picture on and off with a choice of effects, from a hard cut to an old TV collapsing to a dot. It also controls each colour separately and can turn the picture monochrome, so you can do with gates and CV what you would otherwise do by plugging and unplugging cables.

Controls
- **ON**: the main switch.
- **STYLE**: how the picture switches. The readout shows the name. Cut is instant. Fade goes through black. Line by line runs down from the top. Scattered lines drops lines out in random order. Old TV squashes the picture to a bright line, then to a dot, and plays backwards when it switches on.
- **TIME**: how long switching takes, up to 4 seconds. It has no effect on Cut.
- **R, G, B**: switch each colour on and off.
- **MONO**: turns the picture monochrome.
- **Right-click menu > GATE input**: Gate, where high is on and low is off, or Trigger, where each trigger flips the ON switch.
- **Right-click menu > Mono shows**: red only, which looks the same as unplugging G and B from Output, or the brightness of all three colours.

Inputs
- **GATE**: switches the picture. The ON switch must be on for a gate to work. CV only.
- **CV**: switching time. CV only.
- Jacks under **R, G** and **B**: the level of each colour, from off at 0 V to full at 5 V. With a cable here, the colour's switch must also be on.
- Jack under **MONO**: 0 V is colour, 5 V is monochrome, and anything between is a mix.
- **R IN, G IN, B IN**: with only R IN patched, all three outputs carry it.

Outputs
- **R, G, B**.

Tips
- Send your kick drum's trigger to GATE in Trigger mode, with a short TIME, for a picture that blinks with the beat.
- Put three gates from a sequencer into the R, G and B jacks for changing colours.
- Put Power before Delay and the switching itself is delayed. With a vertical ramp in Delay's TIME IN, the picture drains away down the screen.
- The jacks under R, G, B and MONO also take video. A shape into MONO makes only that part of the picture monochrome.
- Old TV reads the picture at other positions, as Warp does, so it costs more GPU time than the other styles.

<br clear="right">

#### Fringe

<img src="modules/Fringe.png" alt="Fringe panel" height="380" align="right">

Pulls the colours of a picture apart: red moves one way, blue the other and green stays put. Edges get coloured fringes, as through a cheap lens or on a worn tape.

Controls
- **AMOUNT**: how far apart.
- **ANGLE**: the direction.
- **STRAIGHT / FROM CENTRE**: the same shift everywhere, or none in the middle and more towards the edges. FROM CENTRE with the ANGLE turned gives a twist.

Inputs
- **R IN, G IN, B IN**.
- **CV** under AMOUNT and ANGLE.

Outputs
- **R, G, B**.

Tips
- A trigger from Hits, through Envelopes, into AMOUNT makes the colours jump apart on every drum hit.
- A picture signal into AMOUNT tears the colours apart in some places only.
- It needs colour or at least a black and white picture with edges: on a flat colour nothing happens.

<br clear="right">

#### Tube

<img src="modules/Tube.png" alt="Tube panel" height="380" align="right">

Makes the picture look as if it were on an old picture tube: curved glass, scan lines, stripes of coloured phosphor, colours that smear sideways and dark corners.

Controls
- **CURVE**: how much the glass bulges. The corners of the picture go black.
- **LINES**: how dark the gaps between scan lines are. **LINE COUNT**: how many scan lines, from 90 to 540.
- **MASK**: the red, green and blue stripes of the screen.
- **SMEAR**: red and blue drift apart and bleed into their neighbours.
- **CORNERS**: darkens the picture towards the corners.

Inputs
- **R IN, G IN, B IN**.
- **CV** under CURVE, LINES, MASK and SMEAR.

Outputs
- **R, G, B**.

Tips
- Put it last, just before Output.
- LINES and MASK darken the picture, and Tube makes up for part of that. Follow it with ProcAmp if you want it brighter.
- At 720p a LINE COUNT near 240 shows clear lines. Much higher counts turn into a pattern of their own.

<br clear="right">

### Spatial and memory

#### Rotate

<img src="modules/Rotate.png" alt="Rotate panel" height="380" align="right">

Rotates, zooms and shifts a pair of ramps.

Controls
- **ANGLE, ZOOM, X, Y**
- **WRAP**: tile the result.

Inputs
- A CV jack under each knob; **H IN, V IN** (optional).

Outputs
- **H, V**.

Tips
- Feed its outputs to Shapes or Grid to turn, scale or tile what they draw.

<br clear="right">

#### Warp

<img src="modules/Warp.png" alt="Warp panel" height="380" align="right">

Moves a whole picture, not just ramps. Two control signals push the picture sideways and up or down, a different amount at every point: ripples, scan-line displacement, melting.

Controls
- **X AMT, Y AMT**: how far the X WARP and Y WARP signals push the picture. At full amount, white moves it one whole screen.
- **X POS, Y POS**: a steady shift.
- **WRAP**: on, the picture wraps around at the edges; off, it is black outside.

Inputs
- **X WARP, Y WARP**: the control signals, video or CV.
- A CV jack under each knob. 5 V on X POS or Y POS shifts the picture by half a screen.
- **R IN, G IN, B IN**: the picture. With only R IN patched, all three outputs carry it.

Outputs
- **R, G, B**.

Tips
- A VCO in its V range into X WARP makes the picture wave like a flag. Noise into either makes it shatter.
- Patch an audio envelope into the X AMT CV jack so the ripple grows with the music.
- Each output re-draws everything patched into its input once more, so a long chain of Warp, Mirror, Soften and Edges modules gets expensive.

<br clear="right">

#### Mirror

<img src="modules/Mirror.png" alt="Mirror panel" height="380" align="right">

Mirrors any picture, or folds it into a kaleidoscope.

Controls
- **MODE**: left half mirrored to the right, top half mirrored to the bottom, top-left quarter mirrored four ways, or kaleidoscope.
- **SEGS**: kaleidoscope segments, 2 to 16.
- **SPIN**: turns the slice of picture that the kaleidoscope repeats.

Inputs
- A CV jack under each knob. MODE steps through its four positions over 0 to 5 V and responds to CV only.
- **R IN, G IN, B IN**: with only R IN patched, all three outputs carry it.

Outputs
- **R, G, B**.

Tips
- Quad or a Dual VCO in SECONDS into SPIN keeps a kaleidoscope turning.

<br clear="right">

#### Perspective

<img src="modules/Perspective.png" alt="Perspective panel" height="380" align="right">

Puts a picture on surfaces in 3D space: a card you can tilt, a floor running to the horizon, a corridor, a tunnel, a cube or a ball. With nothing patched it draws its own grid. It also puts out depth and position signals, so you can build other patterns in the same perspective.

Controls
- **SCENE**: Card, Floor, Floor and ceiling, Corridor, Tunnel, Cube or Ball. The readout shows the name.
- **TILT, TURN, ROLL**: rotate the card, cube or ball. In the other scenes they turn the viewer's head.
- **ZOOM**: moves closer or further away. In the floor, corridor and tunnel scenes it works like a zoom lens.
- **EDGES**: what lies outside the picture. From bottom to top: black, mirrored copies, repeated copies. Black with movement brings the picture round again every four lengths.
- **SIZE**: the size of the picture on the surface. On the tunnel and ball it moves in steps, so that a whole number of pictures fits around.
- **MOVE**: travels forwards or backwards through the scene. It spins the cube and ball, and scrolls the picture on the card.
- **FOG**: how much the picture darkens with distance.
- **RELIEF**: raises the bright parts of the picture off the surface. Card, Floor, and Floor and ceiling only.
- **Right-click menu > Relief detail**: Fast, Normal or Fine. Fast uses the least GPU time but can show steps on steep edges.

Inputs
- A CV jack under each knob except SCENE. MOVE responds to CV only; the others also take video. TILT covers 90 degrees over 0 to 5 V, TURN and ROLL 180 degrees.
- **R IN, G IN, B IN**: the picture. With only R IN patched it is monochrome.
- **HEIGHT**: raises the surface by this signal instead of the picture's brightness. RELIEF sets how far.

Outputs
- **R, G, B**: the scene.
- **X, Y**: ramps across and down each copy of the picture, following the surface.
- **DEPTH**: white near the viewer, black far away.
- **MASK**: white where there is a surface, black elsewhere.

Tips
- Patch X and Y into the H and V inputs of a module such as Shapes to draw its shape in perspective.
- DEPTH into Palette's IN colours the scene by distance. DEPTH into Delay's TIME IN makes far parts lag behind near ones.
- Use MASK as the key in Keyer to put the cube or ball over another picture.
- The picture arrives one frame late, so you can patch Output's THRU jacks or this module's own outputs back into its inputs for a room of screens within screens.
- RELIEF needs much more GPU time than the rest of the module. At 0 with nothing in its jack it costs nothing.

<br clear="right">

#### Soften

<img src="modules/Soften.png" alt="Soften panel" height="380" align="right">

Blurs or sharpens along one direction. Three channels share the controls.

Controls
- **SHARP / SOFT**: left of centre sharpens edges, right blurs.
- **WIDTH**: how wide the effect reaches.
- **V / H**: H works along each line (the original behaviour), V down each column.

Inputs
- A **CV** under each knob; **IN** x3.

Outputs
- **OUT** x3.

<br clear="right">

#### Edges

<img src="modules/Edges.png" alt="Edges panel" height="380" align="right">

Keeps only where the picture changes. Three channels.

Controls
- **WIDTH, GAIN**
- **V / H**: H compares along each line and finds vertical edges; V compares down each column and finds horizontal edges.
- **EDGE / HPF**: EDGE gives bright outlines on black; HPF gives a relief effect around mid grey.

Inputs
- **W CV**, **G CV** (width and gain); **IN** x3.

Outputs
- **OUT** x3.

<br clear="right">

#### Bent

<img src="modules/Bent.png" alt="Bent panel" height="380" align="right">

An enhancer pushed until it misbehaves: echoes, ringing and wrap-around at edges. Three channels.

Controls
- **DRIVE, DELAY, RING**.
- **V / H**: H works along each line, V down each column.

Inputs
- A **CV** under each knob; **IN** x3.

Outputs
- **OUT** x3.

<br clear="right">

#### Feedback

<img src="modules/Feedback.png" alt="Feedback panel" height="380" align="right">

Gives you the previous frame of the Output picture, optionally zoomed, rotated and shifted. Mixing it back into the picture makes video feedback.

Controls
- **ZOOM, ROTATE, X, Y**.

Inputs
- A CV for each.

Outputs
- **R, G, B, Y** (luma).

Tips
- Always lose a little brightness on the way round (Proc with gain below 1) or the screen fills up.
- To mix it back in, combine it with the new picture using Combine (MAX keeps the brighter of the two) or Fader, and send the result to Output. See Feedback comet.
- With more than one Output, Feedback returns the frames of the Output it leads to. If its signal reaches a second Output through the first one's THRU jacks, it still reads the first Output's picture.

<br clear="right">

#### Delay

<img src="modules/Delay.png" alt="Delay panel" height="380" align="right">

Shows the picture from a moment ago: up to 31 frames back, about half a second. With a video signal setting the delay, every point of the screen shows a different moment (slit-scan).

Controls
- **TIME**: the delay, 0 to 31 frames.
- **AMT**: amount for the TIME IN signal.
- **FREEZE**: stops storing new frames. The last half second stays in memory and TIME scrubs through it.

Inputs
- **TIME IN**: CV, or a video signal. With a vertical ramp here, the top of the screen is live and the bottom is half a second behind, so anything that moves is stretched and bent.
- **FRZ CV**: a gate that freezes.
- **R IN, G IN, B IN**: with only R IN patched the result is monochrome.

Outputs
- **R, G, B**.

Tips
- Mix the delayed picture back with the live one through Combine or Fader for echoes.
- The stored frames are kept at half size, so the delayed picture is a little softer than the live one. At 4K each Delay uses about 270 MB of graphics memory.

<br clear="right">

#### Store

<img src="modules/Store.png" alt="Store panel" height="380" align="right">

A frame buffer: a picture memory you can hold, paint into and scroll.

Controls
- **PERS**: how long stored picture lasts where nothing new is written.
- **MOSAIC**: pixelates playback.
- **SCRL X, SCRL Y**: slide the stored picture.
- **FREEZE**.

Inputs
- **R, G, B IN** (with only R IN patched the stored picture is monochrome); **WRITE**: a key that decides where the input is stored (unpatched = everywhere); **FRZ CV**; a CV jack under each knob.

Outputs
- **R, G, B, Y**.

Tips
- Its outputs are one frame late, so they can be patched back into its own inputs.

<br clear="right">

#### Lens

<img src="modules/Lens.png" alt="Lens panel" height="380" align="right">

Bends a picture the way a lens or a funhouse mirror does. Unlike Warp it needs no other signal.

Controls
- **LENS**: BULGE swells the picture inside a circle; to the left of the middle AMT pinches it instead. TWIRL winds it up like stirred paint. FISHEYE bends the whole picture outwards or inwards. WRAP bends the picture round the centre into a ring; with AMT left of the middle it does the opposite and unrolls a ring into a strip.
- **AMT**: how strong, and to the left of the middle the opposite effect.
- **SIZE**: how large the lens is.
- **X, Y**: where its centre is.

Inputs
- **R IN, G IN, B IN**.
- **CV** under AMT, SIZE, X and Y.

Outputs
- **R, G, B**.

Tips
- Move a BULGE around with Motion's X and Y outputs for a magnifying glass that travels over the picture.
- An audio envelope into AMT makes the picture pump with the music.
- WRAP after Drift's scrolling bars makes rings that grow out of the centre.
- Past its edges the picture is mirrored, so the lens never shows black.

<br clear="right">

#### Tiles

<img src="modules/Tiles.png" alt="Tiles panel" height="380" align="right">

Repeats a picture in a grid of smaller copies.

Controls
- **ACROSS, DOWN**: how many copies, from 1 to 16 each way.
- **SHIFT**: moves each row sideways against the one above. Half way gives brickwork.
- **MIRROR**: every other copy is flipped, so the copies join without seams.

Inputs
- **R IN, G IN, B IN**.
- **CV** under ACROSS, DOWN and SHIFT.

Outputs
- **R, G, B**.

Tips
- A slow LFO into SHIFT makes the rows slide against each other.
- Tiles after Mirror's kaleidoscope gives wallpaper.
- A picture signal into ACROSS or DOWN gives a different number of copies in different parts of the screen.

<br clear="right">

#### Glow

<img src="modules/Glow.png" alt="Glow panel" height="380" align="right">

Adds soft light around the bright parts of the picture, like lights seen through mist.

Controls
- **AMOUNT**: how strong the glow is.
- **SPREAD**: how far it reaches.
- **ABOVE**: only parts brighter than this glow. Turn it down and everything glows; turn it up and only the highlights do.

Inputs
- **R IN, G IN, B IN**.
- **CV** under each knob.

Outputs
- **R, G, B**: the picture with the glow added.

Tips
- It makes thin bright lines, such as Vector's figures and Edges' outlines, look like neon.
- The glow is taken from the frame before, so on fast movement it trails a little behind.
- The glow adds light, so bright pictures can reach white. Turn AMOUNT down or follow it with Proc.

<br clear="right">

### Digital logic

#### Logic

<img src="modules/Logic.png" alt="Logic panel" height="380" align="right">

Gates for two on/off signals.

Inputs
- **A, B** (on above 2.5 V).

Outputs
- **AND, OR, XOR, NAND, NOR, XNOR**.

<br clear="right">

#### Counter

<img src="modules/Counter.png" alt="Counter panel" height="380" align="right">

Counts clock pulses. With a clock from another Theia module it counts across each line (or down each column) and starts again at the edge. With an ordinary Rack clock it counts in time, and the whole picture steps together.

Controls
- **DOWN / UP**
- **SCAN**: H counts along lines, V down columns. It has no effect with an ordinary Rack clock.

Inputs
- **CLOCK**
- **RESET**: holds the count at zero while it is high.

Outputs
- **8, 4, 2, 1** bits; **STAIRS** (16 steps).

<br clear="right">

#### Shift

<img src="modules/Shift.png" alt="Shift panel" height="380" align="right">

Passes the data input along four stages, one stage per clock pulse. Stage 1 is the data at the last clock pulse, stage 2 the one before that, and so on.

Controls
- **SCAN**: H shifts along lines, V down columns. It has no effect with an ordinary Rack clock.
- **Right-click menu > With a video clock, each line**: starts empty, or carries on from the line before, as on hardware. Shift modules in patches from before 2.3.9 start empty.

Inputs
- **CLOCK**: bars from another Theia module, or an ordinary Rack clock.
- **DATA**: on above 2.5 V. It can be a picture or a gate.

Outputs
- **1 to 4**.
- **MIX**: all four as 16 grey levels.

Tips
- With a slow Rack clock and a picture as data, each stage holds a whole picture: a moving shape leaves four copies of itself behind.
- Clock bars should change along the SCAN direction. If they run the other way, Shift steps from bar to bar instead.

<br clear="right">

#### Latch

<img src="modules/Latch.png" alt="Latch panel" height="380" align="right">

Three sample-and-holds for on/off signals: each output takes the value of its data input at every clock pulse and holds it until the next. With an ordinary Rack clock and a picture as data, it holds the whole picture.

Controls
- **SCAN**: H works along lines, V down columns. It has no effect with an ordinary Rack clock.

Inputs
- **CLOCK**; **D** x3.

Outputs
- **Q** x3, **NOT** x3.

Tips
- Counter, Shift and Latch work on a grid of 96 steps (more with Logic detail in Output's menu) and use a little more GPU time than most modules. They see their inputs as they were one frame ago.

<br clear="right">

### Sound, rhythm and movement

#### Spectrum

<img src="modules/Spectrum.png" alt="Spectrum panel" height="380" align="right">

Listens to audio and puts out five envelopes, one per frequency band, for making a patch move with the music. Its outputs are ordinary CV.

Controls
- **GAIN**, **DECAY**.

Inputs
- **AUDIO**; a CV jack under each knob.

Outputs
- **SUB, BASS, MID, HIGH, AIR** and **ALL**, each 0 to 5 V.

Tips
- Patch SUB to Shapes' SIZE for a shape that pumps with the kick.

<br clear="right">

#### Hits

<img src="modules/Hits.png" alt="Hits panel" height="380" align="right">

Listens to a track and sends a trigger on each kick, snare and hi-hat. It also keeps time from a tapped tempo. The outputs are ordinary voltages, and it uses no GPU time.

Controls
- **KICK, SNARE, HAT**: sensitivity. Turn one up if hits are missed, down if there are too many. The lights show the hits.
- **TAP**: tap on the beat to set the tempo. The light blinks with the clock.
- **BPM**: the tempo, set by tapping or by hand.
- **RATE**: how often BEAT fires, from every 8 beats to 8 times a beat.

Inputs
- **AUDIO**: the track. The level hardly matters.
- **IN**: a trigger or clock, one pulse per beat, in place of tapping.

Outputs
- **TRIG** x3: kick, snare and hat, 10 V for 10 ms.
- **BEAT**: a trigger at the rate set by RATE.
- **BAR**: a trigger with every fourth BEAT.
- **RAMP**: rises from 0 to 5 V between BEAT triggers.

Tips
- It looks for sudden jumps in three frequency ranges: low, middle and high. Anything sharp in a range counts, so a plucked bass can fire KICK and a clap fires SNARE.
- Triggers are short. Send them to Envelopes for flashes and swells, to Switcher to change scenes, or to Wipe to change pictures.
- Triggers arrive about 10 ms after the hit, less than one video frame.

<br clear="right">

#### Envelopes

<img src="modules/Envelopes.png" alt="Envelopes panel" height="380" align="right">

Five envelope generators. Each one turns a gate or trigger into a voltage that rises and falls, for flashes, swells and movement that follow the music. The outputs are ordinary voltages, so they work with any Rack module.

Controls
- **Buttons** 1 to 5: start an envelope by hand. They light with its level.
- **MODE**: from bottom to top: Gate, Trigger, Loop. Gate rises, falls to the sustain level and stays there until the gate ends. Trigger rises and falls once, however long the gate is, and ignores S and R. Loop rises and falls over and over while the gate is high, or all the time if no gate is patched.
- **A, D, R**: attack, decay and release times, 1 ms to 10 s.
- **S**: the sustain level.
- **TIME**: makes all times shorter or longer, up to 8 times.
- **Right-click menu > Output level**: 0 to 5 V, which is black to white in Theia, or 0 to 10 V for modules that expect it.
- **Right-click menu > Shape**: curved, like most synthesizers, or straight lines.

Inputs
- **GATE**: starts the envelope. An unpatched GATE takes the one to its left, so one cable into GATE 1 fires all five. CV only.
- **TIME CV**: 1 V doubles all times and -1 V halves them. CV only.

Outputs
- **OUT** 1 to 5.
- **MAX**: the highest of the five at each moment.

Tips
- Fire all five from one drum trigger with different decay times, and send them to size, hue, zoom and brightness for one hit that moves the whole picture.
- Set envelope 1 to Loop and patch its OUT into GATE 2: it becomes a clock for the other four.
- Turn the times down below about 15 ms and the envelope runs its course within one video frame, so it shows as a gradient down the picture.

<br clear="right">

#### Motion

<img src="modules/Motion.png" alt="Motion panel" height="380" align="right">

Moves up to four points around the screen: circles, figure eights, bouncing off the edges and more. It can follow a clock. The outputs are ordinary voltages, and it uses no GPU time.

Controls
- **PATH**: Circle, Figure eight, Bounce, Square, Side to side, Star, Wander or Jump.
- **SPEED**: how long one trip takes, from 50 seconds to a fifth of a second. With a clock patched, it is the number of clocks per trip, from 64 to 1. The readout shows either.
- **WIDTH, HEIGHT**: the size of the path. At 100% it reaches the edges. Turn left of centre to flip it.
- **SPREAD**: spacing between the four points. Fully left they move together.
- **GLIDE**: smooths corners and jumps.

Inputs
- **CLOCK**: any clock or trigger.
- **RESET**: back to the start of the path.
- A CV jack under SPEED, WIDTH, HEIGHT and SPREAD.

Outputs
- **X 1** to **X 4** and **Y 1** to **Y 4**: the positions, -5 to 5 V.
- **EDGE**: a trigger when point 1 hits an edge (Bounce), turns a corner (Square, Star) or jumps (Jump), and once per trip on the other paths.

Tips
- Patch X 1 and Y 1 into the X and Y jacks of Shapes, with the X and Y knobs in the middle.
- Jump and Wander are random but repeatable: RESET plays the same places again.
- Patch EDGE into the trigger input of an envelope to flash on every bounce.

<br clear="right">

#### Scanner

<img src="modules/Scanner.png" alt="Scanner panel" height="380" align="right">

Turns picture into sound. It reads the brightness along a line or a circle in the picture and plays that as one cycle of an audio wave, at a pitch you set.

Controls
- **X, Y, SIZE, ANGLE**: where the path is and how big.
- **CIRCLE / LINE**: the shape of the path.
- **PITCH**.

Inputs
- **IN**: the picture signal to read.
- A CV jack under **X, Y, SIZE** and **ANGLE**. 5 V on ANGLE is a full turn.
- **V/OCT**.

Outputs
- **AUDIO**: an ordinary audio signal for Rack's audio modules.
- **PATH**: the path as a thin line, to mix into the picture so you can see what is being read.

Tips
- Move the path over a busy picture with two LFOs and the tone shifts with what it crosses.
- The wave has 64 points and is refreshed once per video frame, so the sound is deliberately rough.
- It needs an Output module in the patch, like everything else.

<br clear="right">

## Patches

Each patch below is a file in [`docs/patches`](patches). Download the `.vcv` file and open it in Rack with File > Open. The first image is the picture it makes; the second is the patch in Rack.

### First light

![First light output](patches/01-first-light-out.jpg)

![First light patch](patches/01-first-light-rack.png)

Patch file: [`01-first-light.vcv`](patches/01-first-light.vcv)

The smallest patch that makes a picture. One VCO in its H range with H sync draws vertical bars; with only R patched, Output shows them in black and white.

Things to try
- Turn FREQ for more or fewer bars.
- Flip RANGE and SYNC to V for horizontal bars.
- Set SYNC to FREE and the bars start to drift.

### Plaid

![Plaid output](patches/02-plaid-out.jpg)

![Plaid patch](patches/02-plaid-rack.png)

Patch file: [`02-plaid.vcv`](patches/02-plaid.vcv)

A different pattern on each colour channel: vertical bars on red, horizontal triangle bars on green, a left-to-right ramp on blue.

Things to try
- Swap which pattern feeds which colour.
- Run the patterns through Matrix first to choose your own colours.

### Wobble

![Wobble output](patches/03-wobble-out.jpg)

![Wobble patch](patches/03-wobble-rack.png)

Patch file: [`03-wobble.vcv`](patches/03-wobble.vcv)

One VCO bends another. The slow VCO (horizontal bars) goes into the fast VCO's FM input, which pushes its vertical bars sideways. Proc raises the contrast and supplies an inverted copy for blue.

Things to try
- FM AMT sets how far the bars bend.
- Change the slow VCO's wave or speed.

### Box wipe

![Box wipe output](patches/04-wipe-out.jpg)

![Box wipe patch](patches/04-wipe-rack.png)

Patch file: [`04-wipe.vcv`](patches/04-wipe.vcv)

Keying between two patterns. The two triangle ramps go through Combine's MIN output to make a box-shaped gradient, Key turns it into a hard-edged box, and that key drives Fader's CV to choose between two VCOs.

Things to try
- Key's THRESH sets the box size; SOFT blends the edge.
- Use a single ramp in place of Combine for a plain left-to-right wipe.
- Put an LFO into the CV jack under THRESH to animate it.

### Colorizer

![Colorizer output](patches/05-colorizer-out.jpg)

![Colorizer patch](patches/05-colorizer-rack.png)

Patch file: [`05-colorizer.vcv`](patches/05-colorizer.vcv)

Colour from a single grey signal. Polar's radius goes through Folds to become rings, Slices splits the rings into brightness bands, and Matrix gives each band its own colour mix.

Things to try
- Turn SHIFT on Slices to cycle the colours.
- The nine Matrix knobs are the palette.

### Tunnel

![Tunnel output](patches/06-tunnel-out.jpg)

![Tunnel patch](patches/06-tunnel-rack.png)

Patch file: [`06-tunnel.vcv`](patches/06-tunnel.vcv)

A VCO driven by Polar. The angle signal shifts the VCO's phase and the radius bends it, so the bars wrap into a flower. Color in HSB mode turns the result into hue.

Things to try
- REPEATS on Polar sets the number of petals.
- Put Quad into Polar's SPIN input to rotate it.

### Shape over background

![Shape over background output](patches/07-shape-key-out.jpg)

![Shape over background patch](patches/07-shape-key-rack.png)

Patch file: [`07-shape-key.vcv`](patches/07-shape-key.vcv)

A full foreground, background and key patch. Rotate turns the ramps that Shapes draws with, and the shape becomes Keyer's external key. The foreground is a colour wheel (Polar into Color); the background is Noise on red and a Drift triangle on blue.

Things to try
- Turn Rotate's ANGLE, or patch Quad into its CV.
- Switch Keyer's MODE to LUM or CHR to key from the foreground itself.

### Feedback comet

![Feedback comet output](patches/08-feedback-out.jpg)

![Feedback comet patch](patches/08-feedback-rack.png)

Patch file: [`08-feedback.vcv`](patches/08-feedback.vcv)

Video feedback. Quad moves a soft dot in a circle. Feedback returns the previous frame slightly zoomed and rotated, Proc dims it, and Combine's MAX lays the dot over it, so the dot leaves a fading tail.

Things to try
- Feedback's ZOOM and ROTATE shape the tail.
- Proc's GAIN sets how long it lasts; at 1.0 it never fades.

### Trails

![Trails output](patches/09-trails-out.jpg)

![Trails patch](patches/09-trails-rack.png)

Patch file: [`09-trails.vcv`](patches/09-trails.vcv)

Store used as a paint buffer. Drift carries a circle across the screen. The circle is both the picture going into Store and its WRITE key, so only the circle is written and PERS decides how slowly the rest fades.

Things to try
- Lower PERS for shorter trails.
- SCRL X and Y make the trail slide away.
- Turn up MOSAIC.

### Eight-bit

![Eight-bit output](patches/10-eight-bit-out.jpg)

![Eight-bit patch](patches/10-eight-bit-rack.png)

Patch file: [`10-eight-bit.vcv`](patches/10-eight-bit.vcv)

Grid's bit outputs straight into red and green give a blocky animated pattern. Its stepped X and Y ramps also feed Shapes, so the circle on blue is built from the same blocks.

Things to try
- Step through PATT and BITS.
- CELLS changes the resolution of everything at once.

### Logic and counting

![Logic and counting output](patches/11-logic-out.jpg)

![Logic and counting patch](patches/11-logic-rack.png)

Patch file: [`11-logic.vcv`](patches/11-logic.vcv)

Three VCO pulse outputs as digital signals. XOR of a vertical-bar and a horizontal-bar pulse makes a checkerboard (red). Counter counts the first VCO's pulses across each line and its STAIRS output makes stepped bars (green). Shift delays the checkerboard by four fast clock pulses (blue).

Things to try
- Flip the SCAN switches to V.
- Try the other gate outputs on Logic.

### Soft, sharp and bent

![Soft, sharp and bent output](patches/12-edges-out.jpg)

![Soft, sharp and bent patch](patches/12-edges-rack.png)

Patch file: [`12-edges.vcv`](patches/12-edges.vcv)

One rotated square through three spatial processors, one per colour: Soften blurs it on red, Edges outlines it on green, Bent distorts its gradient on blue.

Things to try
- These three only act horizontally, so vertical edges show the most.
- Push Bent's DRIVE and RING.

### Posterized plasma

![Posterized plasma output](patches/13-plasma-out.jpg)

![Posterized plasma patch](patches/13-plasma-rack.png)

Patch file: [`13-plasma.vcv`](patches/13-plasma.vcv)

Two sine VCOs, one across and one down, combined two ways. Rectify's output is posterized and becomes hue; Multiply's ring output becomes brightness. Quad slowly shifts both VCOs so the pattern flows.

Things to try
- LEVELS on Poster sets the number of colour steps.
- Speed up Quad.

### Chroma swap

![Chroma swap output](patches/14-chroma-swap-out.jpg)

![Chroma swap patch](patches/14-chroma-swap-rack.png)

Patch file: [`14-chroma-swap.vcv`](patches/14-chroma-swap.vcv)

Colour processing. The Plaid picture is converted to Y, Pb, Pr, the two colour signals are crossed over on the way back to RGB, and Proc Amp raises saturation and turns the hue.

Things to try
- Sweep HUE on Proc Amp.
- Patch something else into Y for a different brightness under the same colour.

### Trace and bits

![Trace and bits output](patches/15-trace-bits-out.jpg)

![Trace and bits patch](patches/15-trace-bits-rack.png)

Patch file: [`15-trace-bits.vcv`](patches/15-trace-bits.vcv)

Trace draws a VCO's sine as a line (red) and a fill (blue). Behind it, a ramp is split into bits and rebuilt with the outer two bits crossed over, which shuffles its eight steps (green).

Things to try
- Patch audio into Trace instead.
- Cross the bit cables differently.

### Two outputs

![Two outputs output](patches/16-two-outputs-out.jpg)

![Two outputs patch](patches/16-two-outputs-rack.png)

Patch file: [`16-two-outputs.vcv`](patches/16-two-outputs.vcv)

One patch, two pictures. The first Output shows the Plaid picture. Its THRU R, G and B jacks carry that finished picture into Proc Amp, which turns the hue; its B+W jack goes through Edges. The second Output shows the processed version, and each Output can have its own window or recording.

Things to try
- Press WINDOW on both Outputs and put them on different displays.
- Use B+W alone into the second Output's R input for a black-and-white copy.

### Clocked bars

![Clocked bars output](patches/17-clocked-bars-out.jpg)

![Clocked bars patch](patches/17-clocked-bars-rack.png)

Patch file: [`17-clocked-bars.vcv`](patches/17-clocked-bars.vcv)

Dual VCO and Sum. A VCO's pulse, three to a line, clocks oscillator A, which is in H LOCK: its double ramp restarts at every pulse, so the fine bars fall into three repeating groups (red). Oscillator B draws horizontal bars in V+ LOCK. Sum's A section adds A's triangle to B's parabola (green); its B section starts from that mix and subtracts the clock pulse (blue).

Things to try
- Turn the VCO's FREQ to change the size of the groups, and Dual VCO's left FREQ to change the bars inside them.
- Switch oscillator A to H FREE: the bars now only run where the clock is low.
- Set oscillator B to SECONDS and patch its sine into oscillator A's CV to make the bars breathe.

### Soft logic

![Soft logic output](patches/18-soft-logic-out.jpg)

![Soft logic patch](patches/18-soft-logic-rack.png)

Patch file: [`18-soft-logic.vcv`](patches/18-soft-logic.vcv)

Nonlinear on its own, fed by Ramps. The horizontal and vertical triangles go into the logic section. MIN gives a pyramid, which the rectifier folds into a box outline (MIRROR, red). ABS goes through the gamma section's LOG output (green). MAX is patched straight to blue.

Things to try
- Swap MIRROR for DARKS or LIGHTS to see the two halves of the pyramid.
- Use SQUARE in place of LOG, or flip the NEG switches.
- Replace one triangle with a VCO.

### One cable

![One cable output](patches/19-one-cable-out.jpg)

![One cable patch](patches/19-one-cable-rack.png)

Patch file: [`19-one-cable.vcv`](patches/19-one-cable.vcv)

Colour bars from Pattern go through Warp and Mirror to Output, with a single cable between each pair of modules. A VCO in its V range ripples the bars in Warp; Mirror folds the result into a six-way kaleidoscope.

Things to try
- Turn X AMT on Warp, or patch a second signal into Y WARP.
- Step Mirror's MODE through the plain mirrors.
- Right-click Output and switch One-cable colour off: the picture goes monochrome, because only R is patched.

### Slit-scan

![Slit-scan output](patches/20-slit-scan-out.jpg)

![Slit-scan patch](patches/20-slit-scan-rack.png)

Patch file: [`20-slit-scan.vcv`](patches/20-slit-scan.vcv)

Delay with a different delay at every height. A circle crosses the screen; a vertical ramp into TIME IN makes the bottom of the picture lag the top, so the circle leans and stretches as it moves (red). The live circle is on blue.

Things to try
- Swap the vertical ramp for a horizontal one, or for Polar's RADIUS.
- Flip FREEZE and turn TIME to scrub through the stored half second.

### Palette figure

![Palette figure output](patches/21-palette-figure-out.jpg)

![Palette figure patch](patches/21-palette-figure-rack.png)

Patch file: [`21-palette-figure.vcv`](patches/21-palette-figure.vcv)

Two VCOs draw a Lissajous figure in Vector. Polar's radius goes through Palette for a coloured background, and Sum subtracts the figure from each colour so the knot shows as a dark line.

Things to try
- Change either VCO's FREQ for a different knot.
- Turn SHIFT on Palette, or switch SMOOTH off.

### Power switch

![Power switch output](patches/22-power-switch-out.jpg)

![Power switch patch](patches/22-power-switch-rack.png)

Patch file: [`22-power-switch.vcv`](patches/22-power-switch.vcv)

Palette rings go through Power on their way to Output. A drifting shape in the jack under MONO turns the picture monochrome wherever it passes. Flip the ON switch to see the old TV effect in both directions.

Things to try
- T
- u
- r
- n
-  
- S
- T
- Y
- L
- E
-  
- a
- n
- d
-  
- T
- I
- M
- E
-  
- a
- n
- d
-  
- f
- l
- i
- p
-  
- O
- N
-  
- a
- g
- a
- i
- n
- .
-  
- P
- a
- t
- c
- h
-  
- a
-  
- c
- l
- o
- c
- k
-  
- o
- r
-  
- a
-  
- s
- e
- q
- u
- e
- n
- c
- e
- r
-  
- g
- a
- t
- e
-  
- i
- n
- t
- o
-  
- G
- A
- T
- E
- ,
-  
- a
- n
- d
-  
- s
- e
- t
-  
- G
- A
- T
- E
-  
- i
- n
- p
- u
- t
-  
- t
- o
-  
- T
- r
- i
- g
- g
- e
- r
-  
- i
- n
-  
- t
- h
- e
-  
- r
- i
- g
- h
- t
- -
- c
- l
- i
- c
- k
-  
- m
- e
- n
- u
-  
- i
- f
-  
- y
- o
- u
-  
- w
- a
- n
- t
-  
- e
- a
- c
- h
-  
- p
- u
- l
- s
- e
-  
- t
- o
-  
- s
- w
- i
- t
- c
- h
-  
- i
- t
- .

### Raised rings

![Raised rings output](patches/23-raised-rings-out.jpg)

![Raised rings patch](patches/23-raised-rings-rack.png)

Patch file: [`23-raised-rings.vcv`](patches/23-raised-rings.vcv)

Palette rings laid out on a floor by Perspective. RELIEF lifts the bright yellow band into ridges, and MOVE flies over them.

Things to try
- Turn SCENE through the other surfaces.
- Patch a different signal into HEIGHT.
- Try DEPTH into Palette's IN on a second Palette.

### Five envelopes

![Five envelopes output](patches/24-five-envelopes-out.jpg)

![Five envelopes patch](patches/24-five-envelopes-rack.png)

Patch file: [`24-five-envelopes.vcv`](patches/24-five-envelopes.vcv)

Runs by itself. Envelope 1 loops, and its output fires envelopes 2 to 5. Number 2 shifts the colours in Palette, number 3 grows the shape and number 4 zooms the corridor.

Things to try
- Unplug the cable from GATE 2 and use a drum trigger instead.
- Turn TIME to speed everything up.
- Patch envelope 5 into Perspective's ROLL.

### Four bouncers

![Four bouncers output](patches/25-four-bouncers-out.jpg)

![Four bouncers patch](patches/25-four-bouncers-rack.png)

Patch file: [`25-four-bouncers.vcv`](patches/25-four-bouncers.vcv)

Motion bounces four shapes around the screen, and Layers colours them and decides which is in front. EDGE fires an envelope that shifts all the colours each time the first shape hits an edge.

Things to try
- Turn PATH on Motion through the other paths.
- Turn SPREAD to bunch the shapes together.
- Flip ADD on Layers.

### Wipes on the beat

![Wipes on the beat output](patches/26-wipes-on-the-beat-out.jpg)

![Wipes on the beat patch](patches/26-wipes-on-the-beat-rack.png)

Patch file: [`26-wipes-on-the-beat.vcv`](patches/26-wipes-on-the-beat.vcv)

Hits runs as a clock, with nothing in its AUDIO jack. BAR starts a wipe every four beats, back and forth between Palette rings and a green and blue gradient, and Motion picks a new shape for each one.

Things to try
- Tap a tempo on Hits, or patch a track into AUDIO and use the kick trigger for GO.
- Turn TIME on Wipe for slower or faster changes.
- Turn BORDER down and SOFT up for dissolving edges.

### Neon knot

![Neon knot output](patches/27-neon-knot-out.jpg)

![Neon knot patch](patches/27-neon-knot-rack.png)

Patch file: [`27-neon-knot.vcv`](patches/27-neon-knot.vcv)

Two VCOs in their V range, three and two cycles per frame, go to Vector's X and Y and draw a knot. Glow spreads light around the line. Its output feeds red and blue, and the bare line feeds green, so the line itself comes out white and the glow around it pink.

Things to try
- Turn FREQ on either VCO to tie a different knot. Whole-number ratios stand still.
- Turn SPREAD and AMOUNT on Glow for a tighter or wider halo.
- Swap the two VCOs for audio oscillators: Vector then costs far less GPU time.

### Liquid marble

![Liquid marble output](patches/28-liquid-marble-out.jpg)

![Liquid marble patch](patches/28-liquid-marble-rack.png)

Patch file: [`28-liquid-marble.vcv`](patches/28-liquid-marble.vcv)

The first Clouds bends the second: its CLOUD output goes to the second one's X and its CELLS output to Y. Palette turns the result into colour. The picture flows slowly by itself.

Things to try
- Turn SIZE on the first Clouds: small values give long streaks, large ones tight curls.
- Turn SPEED on both to zero to freeze it, or left of the middle to run it backwards.
- Turn Palette's SHIFT to slide the colours through the pattern.

### Comic print

![Comic print output](patches/29-comic-print-out.jpg)

![Comic print patch](patches/29-comic-print-rack.png)

Patch file: [`29-comic-print.vcv`](patches/29-comic-print.vcv)

Polar's rings, coloured by Palette, go into Screen, which turns each colour into dots that grow with brightness. Blend multiplies the dots with the smooth picture, so the dots keep the colours of the original.

Things to try
- Turn SIZE and ANGLE on Screen.
- Switch Screen to LINES or DITHER.
- Step through Blend's modes: Screen lightens where Multiply darkens, and Difference gives a negative.

### Magnifying glass

![Magnifying glass output](patches/30-magnifying-glass-out.jpg)

![Magnifying glass patch](patches/30-magnifying-glass-rack.png)

Patch file: [`30-magnifying-glass.vcv`](patches/30-magnifying-glass.vcv)

Motion carries a Lens bulge over a checkerboard in a figure eight: its X 1 and Y 1 outputs go to the lens's X and Y jacks.

Things to try
- Turn AMT on Lens to the left of the middle for a pinch.
- Turn LENS to TWIRL.
- Choose another path on Motion, or patch a clock into it.

### Old television

![Old television output](patches/31-old-television-out.jpg)

![Old television patch](patches/31-old-television-rack.png)

Patch file: [`31-old-television.vcv`](patches/31-old-television.vcv)

Colour bars go through Fringe, which pulls red and blue apart, and then Tube, which adds the curved glass, scan lines and phosphor stripes. Monitor takes a second cable from the bars and shows their red, green and blue levels side by side.

Things to try
- Turn CURVE, LINES and MASK on Tube one at a time to see what each adds.
- Move Monitor's cable to Tube's output and compare: the scan lines show as a thick band.
- Switch Monitor to WHEEL: the six colours of the bars sit at six points round the middle.

### Wallpaper

![Wallpaper output](patches/32-wallpaper-out.jpg)

![Wallpaper patch](patches/32-wallpaper-rack.png)

Patch file: [`32-wallpaper.vcv`](patches/32-wallpaper.vcv)

The walls between Clouds' cells are coloured by Palette, folded into a kaleidoscope by Mirror and repeated four across and three down by Tiles. With MIRROR on, the copies join without seams. The pattern keeps changing, slowly.

Things to try
- Turn SHIFT on Tiles for brickwork.
- Turn SEGS and SPIN on Mirror.
- Patch CLOUD or CELLS into Palette in place of WALLS.

### Live input

![Live input patch](patches/33-live-input-rack.png)

Patch file: [`33-live-input.vcv`](patches/33-live-input.vcv)

Receive takes a picture from another program, Screen draws it as lines that swell with brightness, and Tube puts it on an old screen. There is no picture of the result here, because it depends on what you send. Until a sender appears the screen stays black.

Things to try
- Start a program that sends through Syphon (Mac) or Spout (Windows), then pick it under Sender in Receive's right-click menu.
- Replace Receive with Camera for a webcam.
- Put Keyer after Receive to lay the live picture over a pattern.

## If something looks wrong

- **Sound drops out or the picture stutters.** Look at Engine > Threads in Rack's menu bar and set it to 1. Extra audio threads fight with the picture for the same processor cores, and when they lose, sound and picture both suffer. If a big patch needs more than one, stay well below the number of cores in your computer. It also helps to raise the block size in the Audio module, to 512 for example, and to pick a smaller format in Sync.

- **Black screen and dark cables.** Check there is an Output module and that something is patched to its R input.
- **"SHADER ERROR" under the screen.** Theia could not build the picture for this patch. The details are in Rack's log.txt; please report them with the patch.
- **Whole screen slowly fading instead of a pattern.** A VCO or Quad is in its LO range. Switch RANGE to H or V.
- **CV seems to do nothing on a VCO.** Turn up FM AMT.
- **Low frame rate.** Lower the format on Sync, remove Counter, Shift or Latch modules, or raise View > Frame rate in Rack.
- **RECORD stops straight away.** ffmpeg was not found. Install it, or point to it from Output's right-click menu.

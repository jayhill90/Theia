#pragma once
#include "plugin.hpp"
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

/*
Theia core.

Video is not carried on Rack cables as samples (that would need a multi-MHz
engine). Instead every Theia module is a node in a shader graph. A cable
between two Theia modules means "this signal, evaluated at every pixel".
The Output module walks the cable graph, generates one GLSL fragment shader
for the whole patch and runs it on the GPU once per video frame.

Cables from ordinary Rack modules (LFOs, envelopes, audio) into Theia inputs
are sampled at audio rate and laid out down the frame, one frame's worth of
samples from top to bottom. An LFO therefore changes a whole frame, and an
audio-rate signal draws horizontal bars, as it does on analog hardware.

Signal level convention: 0..1 is black..white. Rack voltages map 5 V -> 1.0.
*/

namespace theia {

static const int HIST_COLS = 4, HIST_ROWS = 8;
static const int CV_ROWS = 64;      // max CV inputs per patch
static const int CV_COLS = 512;     // vertical resolution of CV signals
static const int TAP_SIZE = 16384;  // audio history per tapped input (power of 2)
static const int PROBE_N = 64;      // samples per frame of the voltage scan on video outputs
static const int PROBE_MAX = 64;    // max probed outputs per patch
static const float H_ACTIVE = 0.84f;   // active fraction of a scanline
static const float V_ACTIVE = 0.914f;  // active fraction of a frame (480/525)

struct VideoFormat {
	const char* name;
	int w, h;
	double fps;
};
const std::vector<VideoFormat>& formats();

struct PassHost;

struct FrameInfo {
	int64_t frame = 0;   // counts up from frame to frame, also across a change of format
	double fps = 60.0;
	int w = 1280, h = 720;
	double totalLines = 788.0;
	double lineRate = 47280.0; // Hz
	/** With "match patterns" on in Sync: factors that make line-rate and frame-rate oscillators draw as many
	bars as they do at 720p 60, and pixel-sized effects as large. All 1 otherwise. */
	double scaleH = 1.0, scaleV = 1.0;
	float pixelScale = 1.f;
	/** "Match patterns" is on. */
	bool match = false;
	/** The renderer drawing this frame, for modules that hand it something to draw. */
	PassHost* host = NULL;
	/** Frames of 60 per second that this one stands for, so that what happens once per frame keeps its speed. 1 when match is off. */
	double tempo = 1.0;
};

/** Implemented by the Sync module. The first one in the patch sets the format. */
struct SyncSource {
	virtual ~SyncSource() {}
	virtual int formatIndex() = 0;
	/** Patterns look the same in every format instead of keeping their frequency in Hz. */
	virtual bool matchPatterns() {
		return false;
	}
};

struct Builder;

struct CvTap {
	float buf[TAP_SIZE];
	std::atomic<uint32_t> pos{0};
};

struct TheiaModule : engine::Module {
	std::unique_ptr<CvTap[]> taps;
	/** Bit i set: input i is fed by a non-video cable and must be recorded. Set by the shader compiler. */
	std::atomic<uint32_t> tapMask{0};
	/** Engine frame of the most recent tap write. */
	std::atomic<int64_t> tapFrame{0};

	/** Bit i set: input i is fed by another Theia video node. Set by the shader compiler. */
	std::atomic<uint32_t> videoMask{0};
	/** Bit o set: output o has a voltage scan in `probe`. */
	std::atomic<uint32_t> probeMask{0};
	std::atomic<float> probeFps{60.f};
	/** Per output, PROBE_N samples of the signal along the frame diagonal, written by the renderer. */
	std::unique_ptr<float[]> probe;

	/** Colour groups, as flat triples of port ids (R, G, B). With `oneCable` on, a group of inputs that has
	only its R patched, from the R of an output group, takes G and B from the same module (see Graph::scan). */
	std::vector<int> rgbIns, rgbOuts;
	void rgbIn(int r, int g, int b) {
		rgbIns.push_back(r);
		rgbIns.push_back(g);
		rgbIns.push_back(b);
	}
	void rgbOut(int r, int g, int b) {
		rgbOuts.push_back(r);
		rgbOuts.push_back(g);
		rgbOuts.push_back(b);
	}
	/** On for modules added new; off for modules loaded from patches saved before the option existed. */
	bool oneCable = true;

	json_t* toJson() override {
		json_t* rootJ = engine::Module::toJson();
		if (!rgbIns.empty())
			json_object_set_new(rootJ, "theiaOneCable", json_boolean(oneCable));
		return rootJ;
	}
	void fromJson(json_t* rootJ) override {
		json_t* j = json_object_get(rootJ, "theiaOneCable");
		oneCable = j ? json_boolean_value(j) : false;
		engine::Module::fromJson(rootJ);
	}

	/** Call at the end of the constructor, after config(). */
	void initTaps() {
		taps.reset(new CvTap[inputs.size() ? inputs.size() : 1]());
		probe.reset(new float[(outputs.size() ? outputs.size() : 1) * PROBE_N]());
	}

	/** Voltage of an input as CV: 0 when the cable carries video from another Theia module. */
	float cvVoltage(int i) {
		if ((videoMask.load(std::memory_order_relaxed) >> i) & 1)
			return 0.f;
		return inputs[i].getVoltage();
	}

	/** Put an audio-rate picture of each video output on its port: the signal scanned
	corner to corner once per frame, 5 V = white. Lights the cables and feeds scopes and audio modules. */
	void probeOutputs(const ProcessArgs& args) {
		uint32_t m = probeMask.load(std::memory_order_relaxed);
		if (!m)
			return;
		double ph = (double) args.frame * (double) args.sampleTime * (double) probeFps.load(std::memory_order_relaxed);
		ph -= std::floor(ph);
		float x = (float) ph * (PROBE_N - 1);
		int i0 = (int) x;
		if (i0 > PROBE_N - 2)
			i0 = PROBE_N - 2;
		float fr = x - i0;
		for (int o = 0; m && o < (int) outputs.size(); o++, m >>= 1) {
			if (m & 1) {
				const float* d = &probe[o * PROBE_N];
				outputs[o].setVoltage(5.f * (d[i0] + (d[i0 + 1] - d[i0]) * fr));
			}
		}
	}

	void tapInputs(const ProcessArgs& args) {
		uint32_t m = tapMask.load(std::memory_order_relaxed);
		if (!m)
			return;
		for (int i = 0; m; i++, m >>= 1) {
			if (m & 1) {
				CvTap& t = taps[i];
				uint32_t p = t.pos.load(std::memory_order_relaxed);
				t.buf[p & (TAP_SIZE - 1)] = inputs[i].getVoltage();
				t.pos.store(p + 1, std::memory_order_relaxed);
			}
		}
		tapFrame.store(args.frame, std::memory_order_relaxed);
	}

	void process(const ProcessArgs& args) override {
		tapInputs(args);
		probeOutputs(args);
	}

	/** Settings that change the shader itself, not just its uniforms. A new value makes the Outputs rebuild. UI thread. */
	virtual int variant() {
		return 0;
	}

	/** True for outputs that are ordinary voltages made by process() (sound, say), not part of the picture.
	Other Theia modules then read them like a cable from any Rack module. */
	virtual bool isVoltageOutput(int outputId) {
		return false;
	}

	/** Return a GLSL float expression for the given output at pixel `p`. UI thread. */
	virtual std::string emit(Builder& b, int outputId) {
		return "0.0";
	}
	/** Called on the UI thread once per rendered video frame, before uniforms are read. */
	virtual void frame(const FrameInfo& fi) {}

	/** Modules that keep their own picture memory return true. The renderer then gives them a
	texture (`bufferTex`, the state from the previous frame) and redraws it every frame with emitBuffer(). */
	virtual bool hasBuffer() {
		return false;
	}
	/** GLSL vec3 expression for the buffer's new contents at pixel `p`. */
	virtual std::string emitBuffer(Builder& b) {
		return "vec3(0.0)";
	}
	/** GLSL float for the buffer's alpha channel, a fourth value the module can keep. */
	virtual std::string emitBufferAlpha(Builder& b) {
		return "1.0";
	}
	/** Keep smaller copies of the buffer, for modules that show it shrunk or at an angle. */
	/** Size of the picture memory, given the size of the picture. Leave both alone for the same size. */
	virtual void bufferSize(int& bw, int& bh) {}
	/** False: the picture memory does not wrap around at its edges. */
	virtual bool bufferRepeat() {
		return true;
	}
	/** True for modules that must run although nothing is patched to their outputs: their picture memory is
	kept up to date whenever there is an Output. */
	virtual bool isSink() {
		return false;
	}
	virtual bool bufferMipmaps() {
		return false;
	}
	unsigned bufferTex = 0;

	/** Modules that need the last few frames of their input return how many (at most HIST_COLS * HIST_ROWS).
	The renderer draws emitBuffer() at reduced size every frame into one tile of `historyTex`, a
	HIST_COLS x HIST_ROWS sheet, and reports which tile is newest in `historyLatest`. */
	virtual int historyFrames() {
		return 0;
	}
	unsigned historyTex = 0;
	float historyLatest = 0.f;
	bool historyFreeze = false;
};

struct Source {
	engine::Module* module = NULL;
	int outputId = -1;
};

/** The Theia module feeding this cable, if the cable carries picture signal; NULL for ordinary voltages. */
inline TheiaModule* videoSource(const Source& s) {
	TheiaModule* t = dynamic_cast<TheiaModule*>(s.module);
	return (t && !t->isVoltageOutput(s.outputId)) ? t : NULL;
}

/** Snapshot of the engine's cable graph. */
struct Graph {
	std::map<std::pair<int64_t, int>, Source> bySink;
	std::vector<TheiaModule*> theiaModules;
	SyncSource* sync = NULL;
	uint64_t signature = 0;

	void scan();
	Source source(engine::Module* m, int inputId) const {
		auto it = bySink.find(std::make_pair(m->id, inputId));
		if (it == bySink.end())
			return Source();
		return it->second;
	}
};

struct UniformBinding {
	std::string name;
	std::function<float()> get;
	int loc = -1;
};

struct SamplerBinding {
	std::string name;
	std::function<unsigned()> get;
	int loc = -1;
};

struct CvSlot {
	TheiaModule* module;
	int inputId;
	/** Straight from Sync: the signal runs once over each frame, so all of the frame is shown. */
	bool wholeFrame = false;
};

struct Builder;

/** Draws part of a patch into a texture of its own at the start of each frame (see Builder::func). */
struct PassHost {
	virtual ~PassHost() {}
	/** Expression for output `outputId` of `source` at pixel `p`, read from such a texture. Empty if that is not possible. */
	virtual std::string request(Builder& b, TheiaModule* source, int outputId) = 0;
	/** True if polyline() works here. */
	virtual bool canPolyline() {
		return false;
	}
	/** Draws n joined points into a texture kept for `m`, as the distance from each pixel to the line (in picture
	heights, at most 1), and returns the texture. `xy` is in picture heights from the centre, y up. Only pixels
	within `radius` of the line are worked out, which is what makes this fast. For frame(). 0 on failure. */
	virtual unsigned polyline(TheiaModule* m, const float* xy, int n, float radius) {
		return 0;
	}
	/** This frame's CV_COLS samples of an ordinary voltage input, as cv() reads them. NULL if no shader reads it. For frame(). */
	virtual const float* cvRow(TheiaModule* m, int inputId) {
		return NULL;
	}
	/** See Builder::scanned. Empty if that is not possible. */
	virtual std::string requestScan(Builder& b, TheiaModule* m, int slot, const std::function<std::string(Builder&)>& make, const std::function<float()>& axis) {
		return "";
	}
};

/** Generates the fragment shader. One instance per compile. */
struct Builder {
	struct Scope {
		std::string code;
		std::map<std::string, std::string> memo;
	};

	const Graph* graph = NULL;
	std::string uniformDecl;
	std::string funcDecl;
	std::vector<Scope> scopes;
	std::set<std::pair<int64_t, int>> inProgress;
	std::map<std::pair<int64_t, int>, std::string> paramUniforms;
	std::vector<UniformBinding> uniforms;
	std::vector<SamplerBinding> samplers;
	std::vector<CvSlot> cvSlots;
	std::set<TheiaModule*> modules;
	int counter = 0;
	/** Samples per line or column for Counter, Shift, Latch and clocked oscillators. */
	int scanSteps = 96;
	/** Work per pixel so far, in module evaluations. Loops add their own share. */
	double cost = 0.0;
	/** More work than this for one input is worth a texture of its own. */
	static constexpr double PASS_COST = 48.0;
	PassHost* host = NULL;
	/** Which picture Feedback reads: the rendering Output's previous frame ("uPrev") unless the signal
	path runs through another Output's THRU jacks, in which case it is that Output's picture. */
	std::vector<std::string> prevStack;
	std::map<int64_t, std::string> outputSamplers;
	std::map<std::string, std::string> namedSamplers;
	std::string prev() const {
		return prevStack.empty() ? std::string("uPrev") : prevStack.back();
	}

	Builder() {
		scopes.push_back(Scope());
	}

	bool isConnected(TheiaModule* m, int inputId) const;
	/** True if the input is fed by another Theia video node. */
	bool isVideo(TheiaModule* m, int inputId) const;
	/** Expression for an input: upstream video node, CV texture lookup, or `dflt`. */
	std::string in(TheiaModule* m, int inputId, const std::string& dflt = "0.0");
	/** Memoized evaluation of a node output in the current scope. */
	std::string out(TheiaModule* m, int outputId);
	/** New float uniform fed by `get` every frame. */
	std::string uni(std::function<float()> get);
	/** Uniform bound to a module parameter. */
	std::string par(TheiaModule* m, int paramId);
	/** New sampler2D uniform; `get` returns a GL texture name. */
	std::string sampler(std::function<unsigned()> get);
	/** The same, but shared by everything in this shader that asks for the same `key`: texture units are few. */
	std::string sampler(const std::string& key, std::function<unsigned()> get);
	/** A module's own picture memory. */
	std::string bufferSampler(TheiaModule* m) {
		return sampler(string::f("buf%lld", (long long) m->id), [m]() { return m->bufferTex; });
	}
	/** Append raw GLSL statements to the current scope. */
	void raw(const std::string& code) {
		scopes.back().code += code;
	}
	/** Declare a temporary in the current scope and return its name. */
	std::string tmp(const std::string& expr, const std::string& type = "float");
	/** A temporary shared between a module's outputs within the current scope. */
	std::string shared(TheiaModule* m, const std::string& tag, const std::string& type, std::function<std::string()> make);
	/** Wrap everything upstream of an input into `float f(vec2 p)` so it can be sampled at other positions.
	`taps` is how often the caller evaluates it per pixel. When that adds up to a lot of work, because the part
	upstream is itself full of such calls, it is drawn once into a texture instead and `f` reads that. */
	std::string func(TheiaModule* m, int inputId, int taps = 1);
	/** Assemble the final fragment shader given the three channel expressions. */
	std::string fragment(const std::string& r, const std::string& g, const std::string& b);
	/** Shader that evaluates the given signals along the frame diagonal: one column per signal, PROBE_N rows. */
	std::string probeFragment(const std::vector<std::string>& exprs);
	/** Shader that draws up to three signals as they are, without limiting them to black..white. */
	std::string passFragment(const std::vector<std::string>& exprs);
	/** For results of a walk along the line or column (Counter, Shift, Latch, clocked oscillators). Such a result
	only changes at the walk's samples, so it is worked out once per sample and line in a small texture, and
	every pixel reads its answer there instead of walking itself. `make` writes the result as a vec4, with the
	builder it is given; it may depend on `p` along the scan only through the number of samples passed.
	`axis` returns 0 for lines and 1 for columns. `slot` tells several results of one module apart.
	Returns the vec4 at this pixel. Without a host that can do this, `make` simply runs here. */
	std::string scanned(TheiaModule* m, int slot, const std::function<std::string(Builder&)>& make, const std::function<float()>& axis);
	/** Shader for such a texture. */
	std::string scanFragment(const std::string& expr, const std::string& axis);
	/** Shader that redraws a module's own picture buffer. */
	std::string bufferFragment(const std::string& rgb, const std::string& alpha = "1.0");
};

/** Which input feeds colour channel `ch` of a group starting at `base`: its own jack, or R when only R is patched. -1 = nothing. */
inline int rgbSource(Builder& b, TheiaModule* m, int base, int ch) {
	if (b.isConnected(m, base + ch))
		return base + ch;
	if (ch > 0 && b.isConnected(m, base) && !b.isConnected(m, base + 1) && !b.isConnected(m, base + 2))
		return base;
	return -1;
}

/** Free-running / synced oscillator phase bookkeeping, in double precision on the CPU. */
struct PhaseCore {
	double acc = 0.0;
	int64_t last = -1;
	float ph0 = 0.f, cf = 0.f, c = 0.f;

	/** mode: 0 free, 1 vertical (frame) sync, 2 horizontal (line) sync. `scale` is how much `f` was stretched to
	match other formats (FrameInfo::scaleH, scaleV or 1). */
	void advance(double f, const FrameInfo& fi, int mode, double scale = 1.0) {
		double dt = (last >= 0 && fi.frame > last) ? double(fi.frame - last) / fi.fps : 0.0;
		last = fi.frame;
		if (fi.match) {
			// Draw what 720p 60 draws. The eye sees only what is left over from whole cycles: per frame that is
			// how fast the pattern rolls, per line how much it slants. Both are kept, per second and per picture height.
			double f0 = f / scale;
			double perFrame = f0 / 60.0, perLine = f0 / 47280.0;
			acc += (perFrame - std::round(perFrame)) * 60.0 * dt;
			c = (float) perLine;
			cf = (float) ((perLine - std::round(perLine)) * 720.0 / fi.h);
		}
		else {
			acc += f * dt;
			double cpl = f / fi.lineRate;
			c = (float) cpl;
			cf = (float) (cpl - std::floor(cpl));
		}
		acc -= std::floor(acc);
		ph0 = mode == 0 ? (float) acc : 0.f;
		if (mode == 2)
			cf = 0.f;
	}

	/** GLSL phase expression in 0..1. `pm` is an extra phase offset expression in cycles. */
	std::string glsl(Builder& b, const std::string& pm) {
		std::string u0 = b.uni([this]() { return ph0; });
		std::string u1 = b.uni([this]() { return cf; });
		std::string u2 = b.uni([this]() { return c; });
		return "fract(" + u0 + " + fract(" + u1 + " * floor(p.y * uRes.y)) + " + u2 + " * p.x * uHAct + " + pm + ")";
	}
};

extern const char* VERTEX_SHADER;

} // namespace theia

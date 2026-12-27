#include "Theia.hpp"
#include "Widgets.hpp"

using namespace theia;

#define THEIA_ENUMS_END LIGHTS_LEN = 0

// defined in Digital.cpp
std::string scanInput(Builder& b, TheiaModule* m, int input, const std::string& axis);
std::string scanMemory(Builder& b, TheiaModule* m);
void scanLoop(Builder& b, const std::string& mem, const std::string& clk, const std::string& axis, const std::string& body);

// ---------------------------------------------------------------- Dual VCO (two wide-range oscillators with eight range / sync modes)

struct DualVCO : TheiaModule {
	enum ParamId { FREQ_A_PARAM, RANGE_A_PARAM, CVAMT_A_PARAM, FREQ_B_PARAM, RANGE_B_PARAM, CVAMT_B_PARAM, PARAMS_LEN };
	enum InputId { CV_A_INPUT, SYNC_A_INPUT, CV_B_INPUT, SYNC_B_INPUT, INPUTS_LEN };
	enum OutputId { SQR_A_OUTPUT, SIN_A_OUTPUT, PAR_A_OUTPUT, DRAMP_A_OUTPUT, TRI_A_OUTPUT, SQR_B_OUTPUT, SIN_B_OUTPUT, PAR_B_OUTPUT, DRAMP_B_OUTPUT, TRI_B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	struct Range {
		const char* name;
		/** Lowest frequency of the range in Hz; the range spans 100:1 above it. 0 = counted in frames. */
		double lo;
		/** PhaseCore mode: 0 free, 1 restart every frame, 2 restart every line. */
		int sync;
		/** An external clock is followed along the line (0) or down the column (1). */
		int axis;
	};
	static const Range& range(int r) {
		static const Range ranges[8] = {
			{"H LOCK", 20000.0, 2, 0},
			{"V+ LOCK", 300.0, 1, 1},
			{"V- LOCK", 6.0, 1, 1},
			{"SECONDS", 0.05, 0, 1},
			{"FRAMES", 0.0, 0, 1},
			{"V- FREE", 6.0, 0, 1},
			{"V+ FREE", 300.0, 0, 1},
			{"H FREE", 20000.0, 0, 0},
		};
		return ranges[clamp(r, 0, 7)];
	}

	PhaseCore core[2];
	double fps = 60.0;
	/** Set each frame: stretch of the H and V ranges to match other formats (see FrameInfo). */
	double scaleH = 1.0, scaleV = 1.0;
	bool match = false;
	/** Set by the engine while the SYNC input (as CV) is high, and latched so a short trigger between two video frames is not missed. */
	std::atomic<bool> gate[2];
	std::atomic<bool> sawHigh[2];

	DualVCO() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < 2; i++) {
			const char* n = i ? "B" : "A";
			gate[i] = false;
			sawHigh[i] = false;
			configParam(FREQ_A_PARAM + 3 * i, 0.f, 1.f, 0.35f, string::f("Oscillator %s frequency (100:1 within the range)", n));
			configSwitch(RANGE_A_PARAM + 3 * i, 0.f, 7.f, i ? 3.f : 0.f, string::f("Oscillator %s range", n), {
				"Locked horizontal (20 kHz-2 MHz, restarts every line: steady vertical bars)",
				"Locked upper vertical (300 Hz-30 kHz, restarts every frame: steady horizontal bars)",
				"Locked lower vertical (6-600 Hz, restarts every frame)",
				"Seconds (one cycle in 20 s to 0.2 s)",
				"Frames (one cycle in 100 frames to 1 frame)",
				"Free lower vertical (6-600 Hz)",
				"Free upper vertical (300 Hz-30 kHz)",
				"Free horizontal (20 kHz-2 MHz)"});
			configParam(CVAMT_A_PARAM + 3 * i, -1.f, 1.f, 0.5f, string::f("Oscillator %s CV amount", n));
			configInput(CV_A_INPUT + 2 * i, string::f("Oscillator %s frequency (CV: exponential, 5 V = 100:1 at full amount; video: phase)", n));
			configInput(SYNC_A_INPUT + 2 * i, string::f("Oscillator %s clock (locked ranges: restart on each rising edge; other ranges: held at the start while high)", n));
			static const char* waves[5] = {"square", "sine", "parabola", "double ramp", "triangle"};
			for (int w = 0; w < 5; w++)
				configOutput(SQR_A_OUTPUT + 5 * i + w, string::f("Oscillator %s %s", n, waves[w]));
		}
		initTaps();
	}

	int rangeIndex(int i) {
		return clamp((int) std::round(params[RANGE_A_PARAM + 3 * i].getValue()), 0, 7);
	}

	/** Position in the range, 0..1 for the knob alone; CV can push a little past the top. */
	float tune(int i) {
		return clamp(params[FREQ_A_PARAM + 3 * i].getValue() + params[CVAMT_A_PARAM + 3 * i].getValue() * 0.2f * cvVoltage(CV_A_INPUT + 2 * i), 0.f, 1.15f);
	}

	/** Length of one cycle in frames, for the Frames range. */
	int framesPerCycle(int i) {
		return clamp((int) std::round(std::pow(100.0, 1.0 - (double) tune(i))), 1, 100);
	}

	double formatScale(int i) {
		// the SECONDS range is real time in every format
		double lo = range(rangeIndex(i)).lo;
		return lo >= 20000.0 ? scaleH : (lo >= 1.0 ? scaleV : 1.0);
	}

	double currentFreq(int i) {
		const Range& r = range(rangeIndex(i));
		if (r.lo <= 0.0) {
			int n = framesPerCycle(i);
			// matched formats count frames of 60 per second, but nothing can blink faster than every other frame
			return (match && n > 1) ? std::min(60.0 / n, 0.5 * fps) : fps / n;
		}
		return formatScale(i) * r.lo * std::pow(100.0, (double) tune(i));
	}

	std::string readout(int i) {
		int ri = rangeIndex(i);
		const Range& r = range(ri);
		double f = currentFreq(i);
		std::string v;
		if (r.lo <= 0.0)
			v = string::f("%d fr", framesPerCycle(i));
		else if (ri == 3)
			v = string::f("%.2f s", 1.0 / f);
		else if (f >= 1e6)
			v = string::f("%.2f MHz", f / 1e6);
		else if (f >= 1e3)
			v = string::f("%.2f kHz", f / 1e3);
		else
			v = string::f("%.1f Hz", f);
		return std::string(r.name) + "  " + v;
	}

	void process(const ProcessArgs& args) override {
		TheiaModule::process(args);
		for (int i = 0; i < 2; i++) {
			bool high = cvVoltage(SYNC_A_INPUT + 2 * i) >= 1.f;
			gate[i].store(high, std::memory_order_relaxed);
			if (high)
				sawHigh[i].store(true, std::memory_order_relaxed);
		}
	}

	void frame(const FrameInfo& fi) override {
		fps = fi.fps;
		scaleH = fi.scaleH;
		scaleV = fi.scaleV;
		match = fi.match;
		for (int i = 0; i < 2; i++) {
			const Range& r = range(rangeIndex(i));
			core[i].advance(currentFreq(i), fi, r.sync, formatScale(i));
			// A clock patched as CV. Locked ranges already restart every line or frame, so there it has nothing to add.
			bool trig = sawHigh[i].exchange(false);
			bool high = gate[i].load(std::memory_order_relaxed);
			if (r.sync == 0 && (trig || high)) {
				core[i].acc = 0.0;
				core[i].ph0 = 0.f;
				if (high) {
					// held at the start of the cycle for as long as the gate is high
					core[i].cf = 0.f;
					core[i].c = 0.f;
				}
			}
		}
	}

	// a clock from another Theia module is stored, see scanLoop()
	bool hasBuffer() override {
		return videoClock;
	}
	// red and green: the two clocks at the sample points of the walk; blue and alpha: the same at every pixel
	std::string clockAt(Builder& b, int i, bool samples) {
		int in = SYNC_A_INPUT + 2 * i;
		if (!b.isVideo(this, in))
			return "0.0";
		if (samples)
			return scanInput(b, this, in, b.uni([this, i]() { return (float) range(rangeIndex(i)).axis; }));
		return "step(0.5, " + b.in(this, in) + ")";
	}
	std::string emitBuffer(Builder& b) override {
		return "vec3(" + clockAt(b, 0, true) + ", " + clockAt(b, 1, true) + ", " + clockAt(b, 0, false) + ")";
	}
	std::string emitBufferAlpha(Builder& b) override {
		return clockAt(b, 1, false);
	}
	bool videoClock = false;

	std::string emit(Builder& b, int o) override {
		int i = clamp(o / 5, 0, 1);
		videoClock = b.isVideo(this, SYNC_A_INPUT) || b.isVideo(this, SYNC_B_INPUT);
		std::string ph = b.shared(this, i ? "phB" : "phA", "float", [&]() {
			int cvIn = CV_A_INPUT + 2 * i, syncIn = SYNC_A_INPUT + 2 * i;
			std::string pm = "0.0";
			if (b.isVideo(this, cvIn))
				pm += " + 4.0 * " + b.par(this, CVAMT_A_PARAM + 3 * i) + " * " + b.in(this, cvIn);
			PhaseCore* c = &core[i];
			std::string u0 = b.uni([c]() { return c->ph0; });
			std::string u1 = b.uni([c]() { return c->cf; });
			std::string u2 = b.uni([c]() { return c->c; });
			// phase in cycles at picture position q, before wrapping
			auto at = [&](const std::string& q) {
				return "(" + u0 + " + fract(" + u1 + " * floor(" + q + ".y * uRes.y)) + " + u2 + " * " + q + ".x * uHAct)";
			};
			if (!b.isVideo(this, syncIn))
				return "fract(" + at("p") + " + " + pm + ")";
			// A video clock: walk along the line (or column) to find where the cycle last restarted.
			// Locked ranges restart at each rising edge; the others are held wherever the clock is high.
			std::string mem = scanMemory(b, this);
			std::string locked = b.uni([this, i]() { return range(rangeIndex(i)).sync ? 1.f : 0.f; });
			std::function<float()> axisOf = [this, i]() { return (float) range(rangeIndex(i)).axis; };
			std::string axis = b.uni(axisOf);
			// the sample where the cycle last restarted, and whether there was one
			std::string found = b.tmp(b.scanned(this, i, [this, i, axisOf](Builder& sb) {
				std::string locked = sb.uni([this, i]() { return range(rangeIndex(i)).sync ? 1.f : 0.f; });
				std::string k = sb.tmp("0.0"), has = sb.tmp("0.0");
				scanLoop(sb, scanMemory(sb, this), i ? "m.g" : "m.r", sb.uni(axisOf),
					"    float g = mix(c, e, " + locked + ");\n"
					"    " + k + " = mix(" + k + ", float(i), g);\n"
					"    " + has + " = max(" + has + ", g);\n");
				return "vec4(" + k + ", " + has + ", 0.0, 1.0)";
			}, axisOf), "vec4");
			std::string sx = b.tmp("(" + found + string::f(".x + 0.5) / %d.0", b.scanSteps));
			std::string ep = b.tmp("mix(vec2(" + sx + ", p.y), vec2(p.x, " + sx + "), " + axis + ")", "vec2");
			std::string has = found + ".y";
			std::string held = b.tmp("step(0.5, " + mem + "(p)." + (i ? "a" : "b") + ") * (1.0 - " + locked + ")");
			return "fract(" + at("p") + " - " + has + " * " + at(ep) + " + " + pm + ") * (1.0 - " + held + ")";
		});
		switch (o % 5) {
			case 0: return "step(" + ph + ", 0.5)";
			case 1: return "0.5 + 0.5 * sin(6.2831853 * " + ph + ")";
			case 2: return "1.0 - (2.0 * " + ph + " - 1.0) * (2.0 * " + ph + " - 1.0)";
			case 3: return "fract(2.0 * " + ph + ")";
			default: return "1.0 - abs(2.0 * " + ph + " - 1.0)";
		}
	}
};

struct DualVCOWidget : TheiaWidget {
	DualVCOWidget(DualVCO* module) {
		begin(module, 14, "DUAL VCO", ACC_GEN);
		const float hw = W / 2.f;
		for (int i = 0; i < 2; i++) {
			const float x0 = i * hw;
			auto cx = [&](int k, int n) { return x0 + 1.2f + (hw - 2.4f) * (k + 0.5f) / n; };
			TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(x0 + 2.f, 12.5f)));
			d->box.size = mm2px(Vec(hw - 4.f, 6.f));
			d->color = ACC_GEN;
			d->size = 7.5f;
			d->text = [module, i]() {
				return module ? module->readout(i) : std::string(i ? "SECONDS  4.00 s" : "H LOCK  100.2 kHz");
			};
			addChild(d);
			knob(cx(0, 2), 34.f, DualVCO::FREQ_A_PARAM + 3 * i, "FREQ");
			smallKnob(cx(1, 2), 34.f, DualVCO::RANGE_A_PARAM + 3 * i, "RANGE");
			smallKnob(cx(0, 3), 55.f, DualVCO::CVAMT_A_PARAM + 3 * i, "CV AMT");
			in(cx(1, 3), 55.f, DualVCO::CV_A_INPUT + 2 * i, "CV");
			in(cx(2, 3), 55.f, DualVCO::SYNC_A_INPUT + 2 * i, "CLOCK");
			out(cx(0, 3), 82.f, DualVCO::SQR_A_OUTPUT + 5 * i, "SQR");
			out(cx(1, 3), 82.f, DualVCO::SIN_A_OUTPUT + 5 * i, "SIN");
			out(cx(2, 3), 82.f, DualVCO::PAR_A_OUTPUT + 5 * i, "PARAB");
			out(cx(0, 2), 104.f, DualVCO::DRAMP_A_OUTPUT + 5 * i, "2 RAMP");
			out(cx(1, 2), 104.f, DualVCO::TRI_A_OUTPUT + 5 * i, "TRI");
		}
		divider(66.f);
		// line between the two oscillators
		pd->lines.push_back(Rect(mm2px(Vec(hw - 0.125f, 21.f)), mm2px(Vec(0.25f, 92.f))));
	}
};

Model* modelDualVCO = createModel<DualVCO, DualVCOWidget>("DualVCO");

// ---------------------------------------------------------------- Sum (dual summing and distribution amplifier)

struct Sum : TheiaModule {
	enum ParamId { PARAMS_LEN };
	enum InputId { A1_INPUT, A2_INPUT, A3_INPUT, AM_INPUT, B1_INPUT, B2_INPUT, B3_INPUT, BM_INPUT, INPUTS_LEN };
	enum OutputId { A1_OUTPUT, A2_OUTPUT, A3_OUTPUT, B1_OUTPUT, B2_OUTPUT, B3_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Sum() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int s = 0; s < 2; s++) {
			const char* n = s ? "B" : "A";
			for (int k = 0; k < 3; k++)
				configInput(A1_INPUT + 4 * s + k, string::f("%s add %d", n, k + 1));
			configInput(AM_INPUT + 4 * s, string::f("%s subtract", n));
			for (int k = 0; k < 3; k++) {
				configOutput(A1_OUTPUT + 3 * s + k, string::f("%s sum (copy %d)", n, k + 1));
				configBypass(A1_INPUT + 4 * s, A1_OUTPUT + 3 * s + k);
			}
		}
		inputInfos[B1_INPUT]->description = "With nothing patched here, B starts from A's sum";
		initTaps();
	}

	std::string sum(Builder& b, int s) {
		return b.shared(this, s ? "sB" : "sA", "float", [&]() {
			int base = A1_INPUT + 4 * s;
			// B's first input takes A's sum when it is empty, so one signal can reach all six outputs
			std::string first = (s == 1) ? b.in(this, base, sum(b, 0)) : b.in(this, base);
			return first + " + " + b.in(this, base + 1) + " + " + b.in(this, base + 2) + " - " + b.in(this, base + 3);
		});
	}

	std::string emit(Builder& b, int o) override {
		return sum(b, o >= B1_OUTPUT ? 1 : 0);
	}
};

struct SumWidget : TheiaWidget {
	SumWidget(Sum* module) {
		begin(module, 8, "SUM", ACC_PROC);
		static const char* names[4] = {"+", "+", "+", "-"};
		for (int s = 0; s < 2; s++) {
			float y = 28.f + 47.f * s;
			label(col(0, 1), y - 12.5f, s ? "B   FIRST + TAKES A IF EMPTY" : "A", 6.5f, COL_DIM);
			for (int k = 0; k < 4; k++)
				in(colM(k, 4), y, Sum::A1_INPUT + 4 * s + k, names[k]);
			for (int k = 0; k < 3; k++)
				out(col(k, 3), y + 20.f, Sum::A1_OUTPUT + 3 * s + k, "OUT");
		}
		divider(59.f);
	}
};

Model* modelSum = createModel<Sum, SumWidget>("Sum");

// ---------------------------------------------------------------- Nonlinear (analog logic, rectifier, gamma)

struct Nonlinear : TheiaModule {
	enum ParamId { NEG_A_PARAM, NEG_GAMMA_PARAM, PARAMS_LEN };
	enum InputId { A_INPUT, B_INPUT, RECT_INPUT, GAMMA_INPUT, INPUTS_LEN };
	enum OutputId { MIN_OUTPUT, MAX_OUTPUT, ABS_OUTPUT, INTER_OUTPUT, CLIP_OUTPUT, MIRROR_OUTPUT, DARKS_OUTPUT, LIGHTS_OUTPUT, SQUARE_OUTPUT, LOG_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Nonlinear() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(NEG_A_PARAM, 0.f, 1.f, 0.f, "Logic input A", {"As patched", "Negative (inverted)"});
		configSwitch(NEG_GAMMA_PARAM, 0.f, 1.f, 0.f, "Gamma input", {"As patched", "Negative (inverted)"});
		configInput(A_INPUT, "Logic A");
		configInput(B_INPUT, "Logic B");
		configInput(RECT_INPUT, "Rectifier");
		configInput(GAMMA_INPUT, "Gamma");
		configOutput(MIN_OUTPUT, "Minimum: the darker of A and B");
		configOutput(MAX_OUTPUT, "Maximum: the lighter of A and B");
		configOutput(ABS_OUTPUT, "Absolute difference of A and B (analog XOR)");
		configOutput(INTER_OUTPUT, "Intersection: A where it is lighter than B, black elsewhere");
		configOutput(CLIP_OUTPUT, "Clip: how far A rises above B");
		configOutput(MIRROR_OUTPUT, "Mirror: folded around mid grey (double frequency)");
		configOutput(DARKS_OUTPUT, "Darks: the darker half stretched to the full range");
		configOutput(LIGHTS_OUTPUT, "Lights: the lighter half stretched to the full range");
		configOutput(SQUARE_OUTPUT, "Square (darker mid greys)");
		configOutput(LOG_OUTPUT, "Log (lighter mid greys)");
		configBypass(A_INPUT, MIN_OUTPUT);
		configBypass(A_INPUT, MAX_OUTPUT);
		configBypass(RECT_INPUT, MIRROR_OUTPUT);
		configBypass(RECT_INPUT, DARKS_OUTPUT);
		configBypass(RECT_INPUT, LIGHTS_OUTPUT);
		configBypass(GAMMA_INPUT, SQUARE_OUTPUT);
		configBypass(GAMMA_INPUT, LOG_OUTPUT);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		if (o <= CLIP_OUTPUT) {
			// logic on grey levels, so anything between black and white survives
			std::string a = b.shared(this, "a", "float", [&]() {
				std::string v = b.tmp("clamp(" + b.in(this, A_INPUT) + ", 0.0, 1.0)");
				return "mix(" + v + ", 1.0 - " + v + ", " + b.par(this, NEG_A_PARAM) + ")";
			});
			std::string c = b.shared(this, "b", "float", [&]() { return "clamp(" + b.in(this, B_INPUT) + ", 0.0, 1.0)"; });
			switch (o) {
				case MIN_OUTPUT: return "min(" + a + ", " + c + ")";
				case MAX_OUTPUT: return "max(" + a + ", " + c + ")";
				case ABS_OUTPUT: return "abs(" + a + " - " + c + ")";
				case INTER_OUTPUT: return a + " * step(" + c + ", " + a + ")";
				default: return "max(" + a + " - " + c + ", 0.0)";
			}
		}
		if (o <= LIGHTS_OUTPUT) {
			std::string r = b.shared(this, "r", "float", [&]() { return "clamp(" + b.in(this, RECT_INPUT) + ", 0.0, 1.0)"; });
			switch (o) {
				// full wave: black and white both go to black, mid grey to white, so a triangle comes out at twice the frequency
				case MIRROR_OUTPUT: return "1.0 - abs(2.0 * " + r + " - 1.0)";
				// half wave, each half stretched to the full range
				case DARKS_OUTPUT: return "min(2.0 * " + r + ", 1.0)";
				default: return "max(2.0 * " + r + " - 1.0, 0.0)";
			}
		}
		std::string g = b.shared(this, "g", "float", [&]() {
			std::string v = b.tmp("clamp(" + b.in(this, GAMMA_INPUT) + ", 0.0, 1.0)");
			return "mix(" + v + ", 1.0 - " + v + ", " + b.par(this, NEG_GAMMA_PARAM) + ")";
		});
		if (o == SQUARE_OUTPUT)
			return g + " * " + g;
		// log curve through black and white
		return "log(1.0 + 15.0 * " + g + ") * 0.36067376";
	}
};

struct NonlinearWidget : TheiaWidget {
	NonlinearWidget(Nonlinear* module) {
		begin(module, 8, "NONLINEAR", ACC_SHAPE);
		label(col(0, 1), 15.5f, "ANALOG LOGIC", 6.5f, COL_DIM);
		in(colM(0, 4), 28.f, Nonlinear::A_INPUT, "A");
		sw2(colM(1, 4), 28.f, Nonlinear::NEG_A_PARAM, "NEG A");
		in(colM(2, 4), 28.f, Nonlinear::B_INPUT, "B");
		out(colM(3, 4), 28.f, Nonlinear::MIN_OUTPUT, "MIN");
		out(colM(0, 4), 46.f, Nonlinear::MAX_OUTPUT, "MAX");
		out(colM(1, 4), 46.f, Nonlinear::ABS_OUTPUT, "ABS");
		out(colM(2, 4), 46.f, Nonlinear::INTER_OUTPUT, "INTER");
		out(colM(3, 4), 46.f, Nonlinear::CLIP_OUTPUT, "CLIP");
		divider(56.f);
		label(col(0, 1), 59.5f, "RECTIFIER", 6.5f, COL_DIM);
		in(colM(0, 4), 72.f, Nonlinear::RECT_INPUT, "IN");
		out(colM(1, 4), 72.f, Nonlinear::MIRROR_OUTPUT, "MIRROR");
		out(colM(2, 4), 72.f, Nonlinear::DARKS_OUTPUT, "DARKS");
		out(colM(3, 4), 72.f, Nonlinear::LIGHTS_OUTPUT, "LIGHTS");
		divider(82.f);
		label(col(0, 1), 85.5f, "GAMMA", 6.5f, COL_DIM);
		in(colM(0, 4), 98.f, Nonlinear::GAMMA_INPUT, "IN");
		sw2(colM(1, 4), 98.f, Nonlinear::NEG_GAMMA_PARAM, "NEG");
		out(colM(2, 4), 98.f, Nonlinear::SQUARE_OUTPUT, "SQUARE");
		out(colM(3, 4), 98.f, Nonlinear::LOG_OUTPUT, "LOG");
	}
};

Model* modelNonlinear = createModel<Nonlinear, NonlinearWidget>("Nonlinear");

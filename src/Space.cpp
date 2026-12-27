#include "Theia.hpp"
#include "Widgets.hpp"
#include <osdialog.h>

using namespace theia;

#define THEIA_ENUMS_END LIGHTS_LEN = 0

static const std::string ASPECT_RATIO = "(uRes.x / uRes.y)";

// ---------------------------------------------------------------- Warp (moves any picture by two control signals)

struct Warp : TheiaModule {
	enum ParamId { XAMT_PARAM, YAMT_PARAM, XPOS_PARAM, YPOS_PARAM, WRAP_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, X_INPUT, Y_INPUT, XAMT_INPUT, YAMT_INPUT, XPOS_INPUT, YPOS_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Warp() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(XAMT_PARAM, -1.f, 1.f, 0.2f, "Horizontal warp amount");
		configParam(YAMT_PARAM, -1.f, 1.f, 0.f, "Vertical warp amount");
		configParam(XPOS_PARAM, -1.f, 1.f, 0.f, "Horizontal shift");
		configParam(YPOS_PARAM, -1.f, 1.f, 0.f, "Vertical shift");
		configSwitch(WRAP_PARAM, 0.f, 1.f, 1.f, "Edges", {"Black outside the picture", "Wrap around"});
		configInput(R_INPUT, "Red (alone: all three outputs)");
		configInput(G_INPUT, "Green");
		configInput(B_INPUT, "Blue");
		configInput(X_INPUT, "Horizontal warp signal (white pushes the picture one screen at full amount)");
		configInput(Y_INPUT, "Vertical warp signal");
		configInput(XAMT_INPUT, "Horizontal warp amount");
		configInput(YAMT_INPUT, "Vertical warp amount");
		configInput(XPOS_INPUT, "Horizontal shift (5 V = half a screen)");
		configInput(YPOS_INPUT, "Vertical shift (5 V = half a screen)");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		for (int i = 0; i < 3; i++)
			configBypass(R_INPUT + i, R_OUTPUT + i);
		rgbIn(R_INPUT, G_INPUT, B_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int src = rgbSource(b, this, R_INPUT, clamp(o, 0, 2));
		if (src < 0)
			return "0.0";
		std::string f = b.func(this, src);
		std::string q = b.shared(this, "q", "vec2", [&]() {
			return "p - vec2(0.5 * (" + b.par(this, XPOS_PARAM) + " + " + b.in(this, XPOS_INPUT) + ") + (" + b.par(this, XAMT_PARAM) + " + " + b.in(this, XAMT_INPUT) + ") * " + b.in(this, X_INPUT)
				+ ", 0.5 * (" + b.par(this, YPOS_PARAM) + " + " + b.in(this, YPOS_INPUT) + ") + (" + b.par(this, YAMT_PARAM) + " + " + b.in(this, YAMT_INPUT) + ") * " + b.in(this, Y_INPUT) + ")";
		});
		std::string inside = b.shared(this, "in", "float", [&]() {
			return "max(" + b.par(this, WRAP_PARAM) + ", step(0.0, " + q + ".x) * step(" + q + ".x, 1.0) * step(0.0, " + q + ".y) * step(" + q + ".y, 1.0))";
		});
		return f + "(fract(" + q + ")) * " + inside;
	}
};

struct WarpWidget : TheiaWidget {
	WarpWidget(Warp* module) {
		begin(module, 10, "WARP", ACC_SPACE);
		smallKnob(col(0, 4), 26.f, Warp::XAMT_PARAM, "X AMT");
		smallKnob(col(1, 4), 26.f, Warp::YAMT_PARAM, "Y AMT");
		smallKnob(col(2, 4), 26.f, Warp::XPOS_PARAM, "X POS");
		smallKnob(col(3, 4), 26.f, Warp::YPOS_PARAM, "Y POS");
		in(col(0, 4), 42.f, Warp::XAMT_INPUT, "");
		in(col(1, 4), 42.f, Warp::YAMT_INPUT, "");
		in(col(2, 4), 42.f, Warp::XPOS_INPUT, "");
		in(col(3, 4), 42.f, Warp::YPOS_INPUT, "");
		in(col(0, 3), 62.f, Warp::X_INPUT, "X WARP");
		in(col(1, 3), 62.f, Warp::Y_INPUT, "Y WARP");
		sw2(col(2, 3), 62.f, Warp::WRAP_PARAM, "WRAP");
		divider(71.f);
		in(col(0, 3), 84.f, Warp::R_INPUT, "R IN");
		in(col(1, 3), 84.f, Warp::G_INPUT, "G IN");
		in(col(2, 3), 84.f, Warp::B_INPUT, "B IN");
		out(col(0, 3), 104.f, Warp::R_OUTPUT, "R");
		out(col(1, 3), 104.f, Warp::G_OUTPUT, "G");
		out(col(2, 3), 104.f, Warp::B_OUTPUT, "B");
	}
};

Model* modelWarp = createModel<Warp, WarpWidget>("Warp");

// ---------------------------------------------------------------- Mirror (mirrors and kaleidoscope for any picture)

struct Mirror : TheiaModule {
	enum ParamId { MODE_PARAM, SEGMENTS_PARAM, SPIN_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, SEGMENTS_INPUT, SPIN_INPUT, MODE_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Mirror() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(MODE_PARAM, 0.f, 3.f, 3.f, "Mode", {"Left half mirrored to the right", "Top half mirrored to the bottom", "Top-left quarter mirrored four ways", "Kaleidoscope"});
		configParam(SEGMENTS_PARAM, 2.f, 16.f, 6.f, "Kaleidoscope segments");
		getParamQuantity(SEGMENTS_PARAM)->snapEnabled = true;
		configParam(SPIN_PARAM, 0.f, 1.f, 0.f, "Kaleidoscope: turn the slice of picture being repeated");
		configInput(R_INPUT, "Red (alone: all three outputs)");
		configInput(G_INPUT, "Green");
		configInput(B_INPUT, "Blue");
		configInput(SEGMENTS_INPUT, "Segments");
		configInput(SPIN_INPUT, "Spin (5 V = full turn)");
		configInput(MODE_INPUT, "Mode (CV, 5 V spans all four)");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		for (int i = 0; i < 3; i++)
			configBypass(R_INPUT + i, R_OUTPUT + i);
		rgbIn(R_INPUT, G_INPUT, B_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int src = rgbSource(b, this, R_INPUT, clamp(o, 0, 2));
		if (src < 0)
			return "0.0";
		std::string f = b.func(this, src);
		std::string q = b.shared(this, "q", "vec2", [&]() {
			std::string m = b.uni([this]() { return clamp(std::round(params[MODE_PARAM].getValue() + 0.6f * cvVoltage(MODE_INPUT)), 0.f, 3.f); });
			std::string seg = b.tmp("clamp(floor(" + b.par(this, SEGMENTS_PARAM) + " + 14.0 * " + b.in(this, SEGMENTS_INPUT) + " + 0.5), 2.0, 32.0)");
			std::string spin = b.tmp("6.2831853 * (" + b.par(this, SPIN_PARAM) + " + " + b.in(this, SPIN_INPUT) + ")");
			std::string t = b.tmp("p", "vec2");
			b.raw("  if (" + m + " < 0.5) " + t + ".x = 0.5 - abs(p.x - 0.5);\n"
				"  else if (" + m + " < 1.5) " + t + ".y = 0.5 - abs(p.y - 0.5);\n"
				"  else if (" + m + " < 2.5) " + t + " = 0.5 - abs(p - 0.5);\n"
				"  else {\n"
				"    vec2 kc = (p - 0.5) * vec2(" + ASPECT_RATIO + ", 1.0);\n"
				"    float ks = 3.14159265 / " + seg + ";\n"
				"    float ka = abs(mod(atan(kc.y, kc.x) + 3.14159265, 2.0 * ks) - ks) + " + spin + ";\n"
				"    " + t + " = 0.5 + length(kc) * vec2(cos(ka), sin(ka)) / vec2(" + ASPECT_RATIO + ", 1.0);\n"
				"  }\n");
			// mirror at the picture edges so a kaleidoscope slice never runs out of picture
			return "1.0 - abs(1.0 - mod(" + t + ", 2.0))";
		});
		return f + "(" + q + ")";
	}
};

struct MirrorWidget : TheiaWidget {
	MirrorWidget(Mirror* module) {
		begin(module, 8, "MIRROR", ACC_SPACE);
		smallKnob(col(0, 3), 26.f, Mirror::MODE_PARAM, "MODE");
		smallKnob(col(1, 3), 26.f, Mirror::SEGMENTS_PARAM, "SEGS");
		smallKnob(col(2, 3), 26.f, Mirror::SPIN_PARAM, "SPIN");
		in(col(1, 3), 42.f, Mirror::SEGMENTS_INPUT, "");
		in(col(2, 3), 42.f, Mirror::SPIN_INPUT, "");
		in(col(0, 3), 42.f, Mirror::MODE_INPUT, "");
		label(col(0, 1), 51.f, "L-R  T-B  4-WAY  KALEIDO", 5.5f, COL_DIM);
		divider(56.f);
		in(col(0, 3), 72.f, Mirror::R_INPUT, "R IN");
		in(col(1, 3), 72.f, Mirror::G_INPUT, "G IN");
		in(col(2, 3), 72.f, Mirror::B_INPUT, "B IN");
		out(col(0, 3), 98.f, Mirror::R_OUTPUT, "R");
		out(col(1, 3), 98.f, Mirror::G_OUTPUT, "G");
		out(col(2, 3), 98.f, Mirror::B_OUTPUT, "B");
	}
};

Model* modelMirror = createModel<Mirror, MirrorWidget>("Mirror");

// ---------------------------------------------------------------- Palette (gradient colourizer with four colour stops)

struct Palette : TheiaModule {
	enum ParamId { HUE_PARAM, LEVEL_PARAM = HUE_PARAM + 4, SAT_PARAM = LEVEL_PARAM + 4, SHIFT_PARAM, SMOOTH_PARAM, PARAMS_LEN };
	enum InputId { IN_INPUT, SHIFT_INPUT, HUE_INPUT, LEVEL_INPUT = HUE_INPUT + 4, SAT_INPUT = LEVEL_INPUT + 4, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Palette() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		static const float hues[4] = {0.65f, 0.86f, 0.07f, 0.15f};
		static const float levels[4] = {0.2f, 0.75f, 1.f, 1.f};
		for (int i = 0; i < 4; i++) {
			configParam(HUE_PARAM + i, 0.f, 1.f, hues[i], string::f("Colour %d hue", i + 1));
			configParam(LEVEL_PARAM + i, 0.f, 1.f, levels[i], string::f("Colour %d brightness", i + 1));
		}
		configParam(SAT_PARAM, 0.f, 1.f, 0.9f, "Saturation of all four colours");
		configParam(SHIFT_PARAM, 0.f, 1.f, 0.f, "Slide the signal through the colours (wraps around)");
		configSwitch(SMOOTH_PARAM, 0.f, 1.f, 1.f, "Between colours", {"Hard steps", "Smooth blend"});
		configInput(IN_INPUT, "Signal to colour");
		configInput(SHIFT_INPUT, "Shift (5 V = once through all the colours)");
		for (int i = 0; i < 4; i++) {
			configInput(HUE_INPUT + i, string::f("Colour %d hue (5 V = full turn)", i + 1));
			configInput(LEVEL_INPUT + i, string::f("Colour %d brightness", i + 1));
		}
		configInput(SAT_INPUT, "Saturation");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string c = b.shared(this, "c", "vec3", [&]() {
			std::string col[4];
			std::string sat = b.tmp("clamp(" + b.par(this, SAT_PARAM) + " + " + b.in(this, SAT_INPUT) + ", 0.0, 1.0)");
			for (int i = 0; i < 4; i++)
				col[i] = b.tmp("hsv2rgb(vec3(fract(" + b.par(this, HUE_PARAM + i) + " + " + b.in(this, HUE_INPUT + i) + "), " + sat + ", clamp(" + b.par(this, LEVEL_PARAM + i) + " + " + b.in(this, LEVEL_INPUT + i) + ", 0.0, 1.0)))", "vec3");
			// four colours a quarter apart around a loop: black-to-white runs 1, 2, 3, 4 and back to 1
			std::string x = b.tmp("4.0 * fract(clamp(" + b.in(this, IN_INPUT) + ", 0.0, 1.0) * 0.9999 + " + b.par(this, SHIFT_PARAM) + " + " + b.in(this, SHIFT_INPUT) + ")");
			std::string a = b.tmp("vec3(0.0)", "vec3"), n = b.tmp("vec3(0.0)", "vec3");
			b.raw("  if (" + x + " < 1.0) { " + a + " = " + col[0] + "; " + n + " = " + col[1] + "; }\n"
				"  else if (" + x + " < 2.0) { " + a + " = " + col[1] + "; " + n + " = " + col[2] + "; }\n"
				"  else if (" + x + " < 3.0) { " + a + " = " + col[2] + "; " + n + " = " + col[3] + "; }\n"
				"  else { " + a + " = " + col[3] + "; " + n + " = " + col[0] + "; }\n");
			return "mix(" + a + ", " + n + ", fract(" + x + ") * " + b.par(this, SMOOTH_PARAM) + ")";
		});
		static const char* ch[3] = {".r", ".g", ".b"};
		return c + ch[clamp(o, 0, 2)];
	}
};

struct PaletteWidget : TheiaWidget {
	PaletteWidget(Palette* module) {
		begin(module, 10, "PALETTE", ACC_COL);
		// each knob has its CV jack directly below
		label(4.f, 23.f, "HUE", 6.f, COL_DIM);
		label(4.f, 45.f, "LVL", 6.f, COL_DIM);
		for (int i = 0; i < 4; i++) {
			float x = 8.f + (W - 10.f) * (i + 0.5f) / 4.f;
			smallKnob(x, 23.f, Palette::HUE_PARAM + i, string::f("%d", i + 1));
			in(x, 33.5f, Palette::HUE_INPUT + i, "");
			addParam(createParamCentered<RoundSmallBlackKnob>(mm2px(Vec(x, 45.f)), module, Palette::LEVEL_PARAM + i));
			in(x, 55.5f, Palette::LEVEL_INPUT + i, "");
		}
		divider(62.f);
		smallKnob(colM(0, 5), 73.f, Palette::SAT_PARAM, "SAT");
		in(colM(1, 5), 73.f, Palette::SAT_INPUT, "CV");
		smallKnob(colM(2, 5), 73.f, Palette::SHIFT_PARAM, "SHIFT");
		in(colM(3, 5), 73.f, Palette::SHIFT_INPUT, "CV");
		sw2(colM(4, 5), 73.f, Palette::SMOOTH_PARAM, "SMOOTH");
		divider(83.f);
		in(col(0, 4), 100.f, Palette::IN_INPUT, "IN");
		out(col(1, 4), 100.f, Palette::R_OUTPUT, "R");
		out(col(2, 4), 100.f, Palette::G_OUTPUT, "G");
		out(col(3, 4), 100.f, Palette::B_OUTPUT, "B");
	}
};

Model* modelPalette = createModel<Palette, PaletteWidget>("Palette");

// ---------------------------------------------------------------- Switcher (four RGB scenes, stepped by a clock or CV, with crossfade)

struct Switcher : TheiaModule {
	enum ParamId { SEL_PARAM, LENGTH_PARAM, FADE_PARAM, PARAMS_LEN };
	enum InputId { SCENE_INPUT, CLOCK_INPUT = SCENE_INPUT + 12, RESET_INPUT, SEL_INPUT, FADE_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum LightId { SCENE_LIGHT, LIGHTS_LEN = SCENE_LIGHT + 4 };

	dsp::SchmittTrigger clockTrigger, resetTrigger;
	std::atomic<int> count{0};
	float weight[4] = {1.f, 0.f, 0.f, 0.f};
	int64_t last = -1;

	Switcher() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(SEL_PARAM, 0.f, 3.f, 0.f, "Scene", {"1", "2", "3", "4"});
		configSwitch(LENGTH_PARAM, 0.f, 2.f, 2.f, "Scenes in the cycle", {"2", "3", "4"});
		configParam(FADE_PARAM, 0.f, 1.f, 0.f, "Crossfade time (0 = cut, up to 4 s)");
		static const char* chn[3] = {"red (alone: monochrome)", "green", "blue"};
		for (int s = 0; s < 4; s++) {
			for (int c = 0; c < 3; c++)
				configInput(SCENE_INPUT + 3 * s + c, string::f("Scene %d %s", s + 1, chn[c]));
			rgbIn(SCENE_INPUT + 3 * s, SCENE_INPUT + 3 * s + 1, SCENE_INPUT + 3 * s + 2);
			configLight(SCENE_LIGHT + s, string::f("Scene %d showing", s + 1));
		}
		configInput(CLOCK_INPUT, "Clock: each pulse moves to the next scene (CV)");
		configInput(RESET_INPUT, "Reset to the scene set by the knob (CV)");
		configInput(SEL_INPUT, "Scene select (CV, 5 V spans all four, added to the knob)");
		configInput(FADE_INPUT, "Crossfade time (CV)");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		for (int c = 0; c < 3; c++)
			configBypass(SCENE_INPUT + c, R_OUTPUT + c);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	void process(const ProcessArgs& args) override {
		TheiaModule::process(args);
		if (clockTrigger.process(cvVoltage(CLOCK_INPUT), 0.1f, 1.f))
			count.fetch_add(1, std::memory_order_relaxed);
		if (resetTrigger.process(cvVoltage(RESET_INPUT), 0.1f, 1.f))
			count.store(0, std::memory_order_relaxed);
		for (int s = 0; s < 4; s++)
			lights[SCENE_LIGHT + s].setBrightness(weight[s]);
	}

	void frame(const FrameInfo& fi) override {
		int len = 2 + clamp((int) std::round(params[LENGTH_PARAM].getValue()), 0, 2);
		int sel = (int) std::round(params[SEL_PARAM].getValue()) + (int) std::floor(clamp(cvVoltage(SEL_INPUT), 0.f, 4.99f) * 0.8f);
		int target = ((count.load(std::memory_order_relaxed) + sel) % len + len) % len;
		float fade = clamp(params[FADE_PARAM].getValue() + 0.2f * cvVoltage(FADE_INPUT), 0.f, 1.f);
		float secs = 4.f * fade * fade;
		float dt = (last >= 0 && fi.frame > last) ? float(fi.frame - last) / (float) fi.fps : 0.f;
		last = fi.frame;
		float step = secs < 0.001f ? 1.f : dt / secs;
		for (int s = 0; s < 4; s++) {
			float goal = (s == target) ? 1.f : 0.f;
			weight[s] += clamp(goal - weight[s], -step, step);
		}
	}

	std::string emit(Builder& b, int o) override {
		int ch = clamp(o, 0, 2);
		std::string e;
		for (int s = 0; s < 4; s++) {
			int src = rgbSource(b, this, SCENE_INPUT + 3 * s, ch);
			if (src < 0)
				continue;
			if (!e.empty())
				e += " + ";
			e += b.uni([this, s]() { return weight[s]; }) + " * " + b.in(this, src);
		}
		return e.empty() ? "0.0" : e;
	}
};

struct SwitcherWidget : TheiaWidget {
	SwitcherWidget(Switcher* module) {
		begin(module, 12, "SWITCHER", ACC_PROC);
		smallKnob(col(0, 4), 26.f, Switcher::SEL_PARAM, "SCENE");
		smallKnob(col(1, 4), 26.f, Switcher::LENGTH_PARAM, "LENGTH");
		smallKnob(col(3, 4), 26.f, Switcher::FADE_PARAM, "FADE");
		in(col(0, 4), 43.f, Switcher::SEL_INPUT, "SEL CV");
		in(col(1, 4), 43.f, Switcher::CLOCK_INPUT, "CLOCK");
		in(col(2, 4), 43.f, Switcher::RESET_INPUT, "RESET");
		in(col(3, 4), 43.f, Switcher::FADE_INPUT, "FADE CV");
		divider(51.f);
		static const char* chn[3] = {"R", "G", "B"};
		const float xs[3] = {15.f, 26.5f, 38.f};
		for (int c = 0; c < 3; c++)
			label(xs[c], 55.f, chn[c], 7.f, COL_DIM);
		for (int s = 0; s < 4; s++) {
			float y = 62.f + 12.5f * s;
			label(5.f, y, string::f("%d", s + 1), 8.f, COL_DIM);
			addChild(createLightCentered<SmallLight<YellowLight>>(mm2px(Vec(8.5f, y)), module, Switcher::SCENE_LIGHT + s));
			for (int c = 0; c < 3; c++)
				in(xs[c], y, Switcher::SCENE_INPUT + 3 * s + c, "");
		}
		for (int c = 0; c < 3; c++)
			out(52.5f, 66.f + 16.f * c, Switcher::R_OUTPUT + c, chn[c]);
	}
};

Model* modelSwitcher = createModel<Switcher, SwitcherWidget>("Switcher");

// ---------------------------------------------------------------- Vector (draws two signals against each other)

struct Vector : TheiaModule {
	enum ParamId { GAIN_PARAM, THICK_PARAM, RANGE_PARAM, PARAMS_LEN };
	enum InputId { X_INPUT, Y_INPUT, GAIN_INPUT, THICK_INPUT, INPUTS_LEN };
	enum OutputId { LINE_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Vector() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(GAIN_PARAM, 0.f, 4.f, 1.f, "Size");
		configParam(THICK_PARAM, 0.f, 1.f, 0.2f, "Line thickness");
		configSwitch(RANGE_PARAM, 0.f, 1.f, 1.f, "Signals are", {"0 to 5 V (video, envelopes)", "-5 to +5 V (audio, LFOs)"});
		configInput(X_INPUT, "Horizontal: audio, CV or video");
		configInput(Y_INPUT, "Vertical: audio, CV or video");
		configInput(GAIN_INPUT, "Size");
		configInput(THICK_INPUT, "Line thickness");
		configOutput(LINE_OUTPUT, "Figure");
		initTaps();
	}

	/** Set by emit(): the line can be drawn as shapes (see below); which jacks are in use. */
	bool asShapes = false, lineX = false, lineY = false, lineThick = false, lineGain = false;
	/** Set by frame(): this frame's line was drawn as shapes. */
	bool shapesNow = false;
	unsigned lineTex = 0;

	void frame(const FrameInfo& fi) override {
		shapesNow = false;
		if (!asShapes || !fi.host)
			return;
		const float* rx = lineX ? fi.host->cvRow(this, X_INPUT) : NULL;
		const float* ry = lineY ? fi.host->cvRow(this, Y_INPUT) : NULL;
		const float* rg = lineGain ? fi.host->cvRow(this, GAIN_INPUT) : NULL;
		float off = 0.5f * (1.f - params[RANGE_PARAM].getValue());
		float xy[97 * 2];
		float far = 0.f;
		for (int i = 0; i <= 96; i++) {
			// what cv() gives at this moment of the frame: between two samples, a mix of both
			float c = clamp(i / 96.f, 0.f, 1.f) * CV_COLS - 0.5f;
			int c0 = (int) std::floor(c);
			float f = c - c0;
			int a = clamp(c0, 0, CV_COLS - 1), z = clamp(c0 + 1, 0, CV_COLS - 1);
			xy[2 * i] = (rx ? rx[a] + (rx[z] - rx[a]) * f : 0.f) - off;
			xy[2 * i + 1] = (ry ? ry[a] + (ry[z] - ry[a]) * f : 0.f) - off;
			far = std::max(far, std::max(std::fabs(xy[2 * i]), std::fabs(xy[2 * i + 1])));
		}
		// A voltage at SIZE is read line by line down the picture. As long as it moves the figure by less
		// than a pixel or two within one frame, one size for the whole frame looks the same.
		float lo = params[GAIN_PARAM].getValue(), hi = lo;
		if (rg) {
			lo = INFINITY;
			hi = -INFINITY;
			for (int c = 0; c < CV_COLS; c++) {
				lo = std::min(lo, params[GAIN_PARAM].getValue() + 4.f * rg[c]);
				hi = std::max(hi, params[GAIN_PARAM].getValue() + 4.f * rg[c]);
			}
		}
		lo = 0.5f * std::max(lo, 0.f);
		hi = 0.5f * std::max(hi, 0.f);
		if (!((hi - lo) * far <= 1.5f / 720.f))
			return;
		float gain = 0.5f * (lo + hi);
		for (int i = 0; i < 97 * 2; i++)
			xy[i] *= gain;
		float tk = lineThick ? 1.f : clamp(params[THICK_PARAM].getValue(), 0.f, 1.f);
		lineTex = fi.host->polyline(this, xy, 97, 1.8f * (0.002f + 0.03f * tk * tk) + 2.5f / fi.h);
		shapesNow = lineTex != 0;
	}

	std::string emit(Builder& b, int o) override {
		if (!b.isConnected(this, X_INPUT) && !b.isConnected(this, Y_INPUT))
			return "0.0";
		std::string tk = b.tmp("clamp(" + b.par(this, THICK_PARAM) + " + " + b.in(this, THICK_INPUT) + ", 0.0, 1.0)");
		std::string th = "(0.002 + 0.03 * " + tk + " * " + tk + ")";
		// Ordinary voltages at X and Y, which is nearly always the case, are the same for every pixel: then the
		// renderer draws the 96 pieces of the line as shapes, and a pixel only reads how far away the line is.
		lineX = b.isConnected(this, X_INPUT);
		lineY = b.isConnected(this, Y_INPUT);
		lineThick = b.isConnected(this, THICK_INPUT);
		lineGain = b.isConnected(this, GAIN_INPUT);
		asShapes = b.host && b.host->canPolyline() && !b.isVideo(this, X_INPUT) && !b.isVideo(this, Y_INPUT) && !b.isVideo(this, GAIN_INPUT);
		std::string drawn;
		if (asShapes) {
			// asked for so that the voltages are recorded
			b.in(this, X_INPUT);
			b.in(this, Y_INPUT);
			drawn = "texture2D(" + b.sampler(string::f("line%lld", (long long) id), [this]() { return lineTex; }) + ", vec2(p.x, 1.0 - p.y)).r";
			if (!lineGain) {
				b.cost += 1.0;
				return "1.0 - smoothstep(" + th + ", " + th + " * 1.8, " + drawn + ")";
			}
		}
		// Otherwise every pixel measures its distance to all 96 pieces of the line itself.
		std::string fx = b.isConnected(this, X_INPUT) ? b.func(this, X_INPUT, 97) : "";
		std::string fy = b.isConnected(this, Y_INPUT) ? b.func(this, Y_INPUT, 97) : "";
		std::string gain = b.tmp("0.5 * max(" + b.par(this, GAIN_PARAM) + " + 4.0 * " + b.in(this, GAIN_INPUT) + ", 0.0)");
		std::string off = b.tmp("0.5 * (1.0 - " + b.par(this, RANGE_PARAM) + ")");
		std::string d = b.tmp("1000.0");
		int id = b.counter++;
		b.cost += 24.0;
		std::string s = string::f("  vec2 vq%d = (p - 0.5) * vec2(", id) + ASPECT_RATIO + ", -1.0);\n";
		s += string::f("  vec2 vp%d = vec2(0.0);\n  for (int i = 0; i <= 96; i++) {\n    float vt = float(i) / 96.0;\n", id);
		s += "    vec2 vv = (vec2(" + (fx.empty() ? std::string("0.0") : fx + "(vec2(vt, vt))") + ", " + (fy.empty() ? std::string("0.0") : fy + "(vec2(vt, vt))") + ") - " + off + ") * " + gain + ";\n";
		s += string::f("    if (i > 0) {\n      vec2 va = vq%d - vp%d, vb = vv - vp%d;\n", id, id, id);
		s += "      float vh = clamp(dot(va, vb) / max(dot(vb, vb), 0.0000001), 0.0, 1.0);\n";
		s += "      " + d + " = min(" + d + ", length(va - vb * vh));\n    }\n";
		s += string::f("    vp%d = vv;\n  }\n", id);
		if (asShapes) {
			// both ways are in the shader, and frame() says which one this frame takes
			std::string now = b.uni([this]() { return shapesNow ? 1.f : 0.f; });
			s = "  if (" + now + " > 0.5) {\n    " + d + " = " + drawn + ";\n  }\n  else {\n" + s + "  }\n";
		}
		b.raw(s);
		return "1.0 - smoothstep(" + th + ", " + th + " * 1.8, " + d + ")";
	}
};

struct VectorWidget : TheiaWidget {
	VectorWidget(Vector* module) {
		begin(module, 6, "VECTOR", ACC_GEN);
		smallKnob(col(0, 2), 26.f, Vector::GAIN_PARAM, "SIZE");
		smallKnob(col(1, 2), 26.f, Vector::THICK_PARAM, "THK");
		in(col(0, 2), 42.f, Vector::GAIN_INPUT, "");
		in(col(1, 2), 42.f, Vector::THICK_INPUT, "");
		sw2(col(0, 1), 57.f, Vector::RANGE_PARAM, "+/-5");
		label(col(0, 1), 63.f, "0-5", 6.f, COL_DIM);
		in(col(0, 2), 75.f, Vector::X_INPUT, "X");
		in(col(1, 2), 75.f, Vector::Y_INPUT, "Y");
		divider(84.f);
		out(col(0, 1), 100.f, Vector::LINE_OUTPUT, "OUT");
	}
};

Model* modelVector = createModel<Vector, VectorWidget>("Vector");

// ---------------------------------------------------------------- Pattern (test patterns)

struct Pattern : TheiaModule {
	enum ParamId { PATTERN_PARAM, SIZE_PARAM, PARAMS_LEN };
	enum InputId { SIZE_INPUT, PATTERN_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Pattern() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(PATTERN_PARAM, 0.f, 4.f, 0.f, "Pattern", {"Colour bars", "Grey steps", "Grid with circle and centre cross", "Checkerboard", "Ramps (red across, green down, blue diagonal)"});
		configParam(SIZE_PARAM, 0.f, 1.f, 0.3f, "Size of the grid and checkerboard squares");
		configInput(SIZE_INPUT, "Size");
		configInput(PATTERN_INPUT, "Pattern (CV, 5 V spans all five)");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string c = b.shared(this, "c", "vec3", [&]() {
			std::string m = b.uni([this]() { return clamp(std::round(params[PATTERN_PARAM].getValue() + 0.8f * cvVoltage(PATTERN_INPUT)), 0.f, 4.f); });
			std::string sz = b.tmp("clamp(" + b.par(this, SIZE_PARAM) + " + " + b.in(this, SIZE_INPUT) + ", 0.0, 1.0)");
			std::string t = b.tmp("vec3(0.0)", "vec3");
			b.raw("  if (" + m + " < 0.5) {\n"
				// white, yellow, cyan, green, magenta, red, blue, black
				"    float pi = min(floor(p.x * 8.0), 7.0);\n"
				"    " + t + " = vec3(step(mod(pi, 4.0), 1.5), step(pi, 3.5), step(mod(pi, 2.0), 0.5));\n"
				"  }\n"
				"  else if (" + m + " < 1.5) " + t + " = vec3(min(floor(p.x * 11.0), 10.0) / 10.0);\n"
				"  else if (" + m + " < 3.5) {\n"
				"    float pn = floor(4.0 + 28.0 * (1.0 - " + sz + "));\n"
				"    vec2 pq = (p - 0.5) * vec2(" + ASPECT_RATIO + ", 1.0) * pn;\n"
				"    if (" + m + " < 2.5) {\n"
				"      vec2 pg = abs(fract(pq + 0.5) - 0.5);\n"
				"      float pl = 1.0 - step(0.04, min(pg.x, pg.y));\n"
				"      float pr = length(pq) / pn;\n"
				"      pl = max(pl, 1.0 - step(0.004, abs(pr - 0.4)));\n"
				"      pl = max(pl, (1.0 - step(0.003 * pn, min(abs(pq.x), abs(pq.y)))) * step(pr, 0.06));\n"
				"      " + t + " = vec3(pl);\n"
				"    }\n"
				"    else " + t + " = vec3(mod(floor(pq.x) + floor(pq.y), 2.0));\n"
				"  }\n"
				"  else " + t + " = vec3(p.x, p.y, 0.5 * (p.x + 1.0 - p.y));\n");
			return t;
		});
		static const char* ch[3] = {".r", ".g", ".b"};
		return c + ch[clamp(o, 0, 2)];
	}
};

struct PatternWidget : TheiaWidget {
	PatternWidget(Pattern* module) {
		begin(module, 6, "PATTERN", ACC_GEN);
		knob(col(0, 2), 27.f, Pattern::PATTERN_PARAM, "PATTERN");
		in(col(1, 2), 27.f, Pattern::PATTERN_INPUT, "CV", BIG_DY);
		label(col(0, 1), 36.5f, "BARS  STEPS  GRID", 5.5f, COL_DIM);
		label(col(0, 1), 39.5f, "CHECK  RAMPS", 5.5f, COL_DIM);
		smallKnob(col(0, 2), 54.f, Pattern::SIZE_PARAM, "SIZE");
		in(col(1, 2), 54.f, Pattern::SIZE_INPUT, "CV");
		divider(64.f);
		out(col(0, 2), 80.f, Pattern::R_OUTPUT, "R");
		out(col(1, 2), 80.f, Pattern::G_OUTPUT, "G");
		out(col(0, 1), 100.f, Pattern::B_OUTPUT, "B");
	}
};

Model* modelPattern = createModel<Pattern, PatternWidget>("Pattern");

// ---------------------------------------------------------------- Scanner (reads the picture along a path and plays it as sound)

struct Scanner : TheiaModule {
	enum ParamId { X_PARAM, Y_PARAM, SIZE_PARAM, ANGLE_PARAM, SHAPE_PARAM, FREQ_PARAM, PARAMS_LEN };
	enum InputId { IN_INPUT, X_INPUT, Y_INPUT, VOCT_INPUT, SIZE_INPUT, ANGLE_INPUT, INPUTS_LEN };
	enum OutputId { AUDIO_OUTPUT, PATH_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	float phase = 0.f;
	float dc = 0.f;

	Scanner() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(X_PARAM, -1.f, 1.f, 0.f, "Path centre X");
		configParam(Y_PARAM, -1.f, 1.f, 0.f, "Path centre Y");
		configParam(SIZE_PARAM, 0.f, 1.f, 0.5f, "Length of the line or width of the circle");
		configParam(ANGLE_PARAM, 0.f, 1.f, 0.f, "Angle of the line, or where the circle starts");
		configSwitch(SHAPE_PARAM, 0.f, 1.f, 1.f, "Path", {"Line", "Circle"});
		configParam(FREQ_PARAM, -4.f, 4.f, -1.f, "Pitch", " Hz", 2.f, dsp::FREQ_C4);
		configInput(IN_INPUT, "Picture signal to read");
		configInput(X_INPUT, "Path centre X");
		configInput(Y_INPUT, "Path centre Y");
		configInput(VOCT_INPUT, "1 V/oct (CV)");
		configInput(SIZE_INPUT, "Path size");
		configInput(ANGLE_INPUT, "Path angle (5 V = full turn)");
		configOutput(AUDIO_OUTPUT, "Audio: the brightness along the path, played as one cycle of a wave");
		configOutput(PATH_OUTPUT, "The path as a line, to overlay on the picture");
		initTaps();
	}

	/** Position on the path for t = 0..1, as a GLSL vec2 in picture coordinates. */
	std::string path(Builder& b, const std::string& t) {
		std::string c = b.shared(this, "c", "vec2", [&]() {
			return "0.5 + 0.5 * vec2(" + b.par(this, X_PARAM) + " + " + b.in(this, X_INPUT) + ", " + b.par(this, Y_PARAM) + " + " + b.in(this, Y_INPUT) + ")";
		});
		std::string ang = b.shared(this, "a", "float", [&]() { return "6.2831853 * (" + b.par(this, ANGLE_PARAM) + " + " + b.in(this, ANGLE_INPUT) + ")"; });
		std::string sz = b.shared(this, "sz", "float", [&]() { return "max(" + b.par(this, SIZE_PARAM) + " + " + b.in(this, SIZE_INPUT) + ", 0.0)"; });
		std::string sh = b.par(this, SHAPE_PARAM);
		// in units of picture height, then squeezed back so circles are round
		return "(" + c + " + " + sz + " * mix((" + t + " - 0.5) * vec2(cos(" + ang + "), sin(" + ang + ")), 0.5 * vec2(cos(6.2831853 * " + t + " + " + ang + "), sin(6.2831853 * " + t + " + " + ang + ")), " + sh + ") / vec2(" + ASPECT_RATIO + ", 1.0))";
	}

	std::string emit(Builder& b, int o) override {
		if (o == AUDIO_OUTPUT) {
			if (!b.isConnected(this, IN_INPUT))
				return "0.0";
			// Along the frame diagonal p.x runs 0..1, so the voltage scan of this output is exactly the path.
			std::string f = b.func(this, IN_INPUT);
			return f + "(" + path(b, "p.x") + ")";
		}
		// distance from this pixel to the path
		std::string c = b.shared(this, "c", "vec2", [&]() {
			return "0.5 + 0.5 * vec2(" + b.par(this, X_PARAM) + " + " + b.in(this, X_INPUT) + ", " + b.par(this, Y_PARAM) + " + " + b.in(this, Y_INPUT) + ")";
		});
		std::string ang = b.shared(this, "a", "float", [&]() { return "6.2831853 * (" + b.par(this, ANGLE_PARAM) + " + " + b.in(this, ANGLE_INPUT) + ")"; });
		std::string sz = b.shared(this, "sz", "float", [&]() { return "max(" + b.par(this, SIZE_PARAM) + " + " + b.in(this, SIZE_INPUT) + ", 0.0)"; });
		std::string d = b.tmp("pathDist((" + c + " - p) * vec2(" + ASPECT_RATIO + ", 1.0), " + sz + ", " + ang + ", " + b.par(this, SHAPE_PARAM) + ")");
		b.cost += 1.0;
		return "1.0 - smoothstep(0.003, 0.007, " + d + ")";
	}

	void process(const ProcessArgs& args) override {
		TheiaModule::process(args);
		// The renderer leaves PROBE_N samples of the path here each video frame. Play them as a wavetable.
		if (!outputs[AUDIO_OUTPUT].isConnected())
			return;
		if (!((probeMask.load(std::memory_order_relaxed) >> AUDIO_OUTPUT) & 1)) {
			outputs[AUDIO_OUTPUT].setVoltage(0.f);
			return;
		}
		float pitch = params[FREQ_PARAM].getValue() + cvVoltage(VOCT_INPUT);
		float freq = dsp::FREQ_C4 * std::pow(2.f, clamp(pitch, -8.f, 8.f));
		phase += freq * args.sampleTime;
		phase -= std::floor(phase);
		const float* d = &probe[AUDIO_OUTPUT * PROBE_N];
		float x = phase * PROBE_N;
		int i0 = (int) x;
		float fr = x - i0;
		i0 %= PROBE_N;
		float v = d[i0] + (d[(i0 + 1) % PROBE_N] - d[i0]) * fr;
		// remove the average brightness so the output swings around 0 V
		dc += (v - dc) * 20.f * args.sampleTime;
		outputs[AUDIO_OUTPUT].setVoltage(clamp(10.f * (v - dc), -10.f, 10.f));
	}
};

struct ScannerWidget : TheiaWidget {
	ScannerWidget(Scanner* module) {
		begin(module, 8, "SCANNER", ACC_SYS);
		smallKnob(colM(0, 4), 26.f, Scanner::X_PARAM, "X");
		smallKnob(colM(1, 4), 26.f, Scanner::Y_PARAM, "Y");
		smallKnob(colM(2, 4), 26.f, Scanner::SIZE_PARAM, "SIZE");
		smallKnob(colM(3, 4), 26.f, Scanner::ANGLE_PARAM, "ANGLE");
		in(colM(0, 4), 42.f, Scanner::X_INPUT, "");
		in(colM(1, 4), 42.f, Scanner::Y_INPUT, "");
		in(colM(2, 4), 42.f, Scanner::SIZE_INPUT, "");
		in(colM(3, 4), 42.f, Scanner::ANGLE_INPUT, "");
		sw2(col(0, 3), 60.f, Scanner::SHAPE_PARAM, "CIRCLE");
		label(col(0, 3), 66.f, "LINE", 6.f, COL_DIM);
		smallKnob(col(1, 3), 60.f, Scanner::FREQ_PARAM, "PITCH");
		in(col(2, 3), 60.f, Scanner::VOCT_INPUT, "V/OCT");
		divider(72.f);
		in(col(0, 3), 96.f, Scanner::IN_INPUT, "IN");
		out(col(1, 3), 96.f, Scanner::AUDIO_OUTPUT, "AUDIO");
		out(col(2, 3), 96.f, Scanner::PATH_OUTPUT, "PATH");
	}
};

Model* modelScanner = createModel<Scanner, ScannerWidget>("Scanner");

// ---------------------------------------------------------------- Delay (frame delay and slit-scan)

struct Delay : TheiaModule {
	enum ParamId { TIME_PARAM, AMT_PARAM, FREEZE_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, TIME_INPUT, FREEZE_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Delay() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(TIME_PARAM, 0.f, 1.f, 0.25f, "Delay", " frames", 0.f, HIST_COLS * HIST_ROWS - 1, 1.f);
		configParam(AMT_PARAM, -1.f, 1.f, 1.f, "Amount for the TIME input");
		configSwitch(FREEZE_PARAM, 0.f, 1.f, 0.f, "Freeze", {"Off", "On (stop storing: the last half second loops)"});
		configInput(R_INPUT, "Red (alone: monochrome)");
		configInput(G_INPUT, "Green");
		configInput(B_INPUT, "Blue");
		configInput(TIME_INPUT, "Delay: CV, or a video signal for a different delay at every point (slit-scan)");
		configInput(FREEZE_INPUT, "Freeze (CV gate)");
		configOutput(R_OUTPUT, "Delayed red");
		configOutput(G_OUTPUT, "Delayed green");
		configOutput(B_OUTPUT, "Delayed blue");
		for (int i = 0; i < 3; i++)
			configBypass(R_INPUT + i, R_OUTPUT + i);
		rgbIn(R_INPUT, G_INPUT, B_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	int historyFrames() override {
		return HIST_COLS * HIST_ROWS;
	}

	/** In matched formats the delay is in frames of 60 per second. */
	float tempo = 1.f;
	void frame(const FrameInfo& fi) override {
		tempo = (float) fi.tempo;
		historyFreeze = params[FREEZE_PARAM].getValue() > 0.5f || cvVoltage(FREEZE_INPUT) > 1.f;
	}

	std::string emitBuffer(Builder& b) override {
		std::string r = b.in(this, R_INPUT);
		std::string g = r, bl = r;
		if (b.isConnected(this, G_INPUT) || b.isConnected(this, B_INPUT)) {
			g = b.in(this, G_INPUT);
			bl = b.in(this, B_INPUT);
		}
		return "vec3(" + r + ", " + g + ", " + bl + ")";
	}

	std::string emit(Builder& b, int o) override {
		std::string c = b.shared(this, "c", "vec3", [&]() {
			std::string s = b.sampler([this]() { return historyTex; });
			std::string latest = b.uni([this]() { return historyLatest; });
			int n = HIST_COLS * HIST_ROWS;
			std::string d = b.tmp(string::f("clamp(", n) + b.par(this, TIME_PARAM) + " + " + b.par(this, AMT_PARAM) + " * " + b.in(this, TIME_INPUT) + string::f(", 0.0, 1.0) * min(%d.0 / ", n - 1) + b.uni([this]() { return tempo; }) + string::f(", %d.0)", n - 1));
			std::string q = b.tmp("clamp(vec2(p.x, 1.0 - p.y), vec2(0.003, 0.005), vec2(0.997, 0.995))", "vec2");
			// frame `k` frames ago: one tile of the sheet
			auto tile = [&](const std::string& k) {
				std::string i = b.tmp(string::f("mod(", n) + latest + " - " + k + string::f(" + %d.0, %d.0)", n, n));
				return "texture2D(" + s + ", (vec2(mod(" + i + string::f(", %d.0), floor(", HIST_COLS) + i + string::f(" / %d.0)) + ", HIST_COLS) + q + string::f(") / vec2(%d.0, %d.0)).rgb", HIST_COLS, HIST_ROWS);
			};
			std::string k0 = b.tmp("floor(" + d + ")");
			std::string a = b.tmp(tile(k0), "vec3");
			std::string c1 = b.tmp(tile("min(" + k0 + string::f(" + 1.0, %d.0)", n - 1)), "vec3");
			return "mix(" + a + ", " + c1 + ", fract(" + d + "))";
		});
		static const char* ch[3] = {".r", ".g", ".b"};
		return c + ch[clamp(o, 0, 2)];
	}
};

struct DelayWidget : TheiaWidget {
	DelayWidget(Delay* module) {
		begin(module, 8, "DELAY", ACC_SPACE);
		knob(col(0, 2), 27.f, Delay::TIME_PARAM, "TIME");
		smallKnob(col(1, 2), 27.f, Delay::AMT_PARAM, "AMT");
		in(col(1, 2), 44.f, Delay::TIME_INPUT, "TIME IN");
		sw2(col(0, 2), 44.f, Delay::FREEZE_PARAM, "FREEZE");
		in(col(0, 2), 62.f, Delay::FREEZE_INPUT, "FRZ CV");
		divider(71.f);
		in(col(0, 3), 84.f, Delay::R_INPUT, "R IN");
		in(col(1, 3), 84.f, Delay::G_INPUT, "G IN");
		in(col(2, 3), 84.f, Delay::B_INPUT, "B IN");
		out(col(0, 3), 104.f, Delay::R_OUTPUT, "R");
		out(col(1, 3), 104.f, Delay::G_OUTPUT, "G");
		out(col(2, 3), 104.f, Delay::B_OUTPUT, "B");
	}
};

Model* modelDelay = createModel<Delay, DelayWidget>("Delay");

// ---------------------------------------------------------------- Titles (text as a key signal)

struct Titles : TheiaModule {
	enum ParamId { X_PARAM, Y_PARAM, SIZE_PARAM, PARAMS_LEN };
	enum InputId { X_INPUT, Y_INPUT, SIZE_INPUT, INPUTS_LEN };
	enum OutputId { TEXT_OUTPUT, INV_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	// UI thread
	std::string text = "THEIA";
	/** One of the three fonts that come with Rack... */
	int font = 0;
	/** ...or, when not empty, a font file on this computer. */
	std::string fontPath;
	/** The chosen font file is missing or could not be read, so a built-in font is showing. */
	bool fontMissing = false;
	bool dirty = true;
	unsigned tex = 0;

	Titles() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(X_PARAM, -1.f, 1.f, 0.f, "X position");
		configParam(Y_PARAM, -1.f, 1.f, 0.f, "Y position");
		configParam(SIZE_PARAM, 0.f, 1.f, 0.5f, "Size");
		configInput(X_INPUT, "X position");
		configInput(Y_INPUT, "Y position");
		configInput(SIZE_INPUT, "Size");
		configOutput(TEXT_OUTPUT, "Text (white letters on black)");
		configOutput(INV_OUTPUT, "Inverted text");
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string v = b.shared(this, "v", "float", [&]() {
			std::string s = b.sampler([this]() { return tex; });
			std::string have = b.uni([this]() { return tex ? 1.f : 0.f; });
			// the text sits in a 4:1 box whose width is 5% to 150% of the picture width
			std::string w = b.tmp("0.05 + 1.45 * clamp(" + b.par(this, SIZE_PARAM) + " + " + b.in(this, SIZE_INPUT) + ", 0.0, 1.0)");
			std::string uv = b.tmp("(p - 0.5 - 0.5 * vec2(" + b.par(this, X_PARAM) + " + " + b.in(this, X_INPUT) + ", " + b.par(this, Y_PARAM) + " + " + b.in(this, Y_INPUT) + ")) / vec2(" + w + ", " + w + " * 0.25 * " + ASPECT_RATIO + ") + 0.5", "vec2");
			return have + " * step(0.0, " + uv + ".x) * step(" + uv + ".x, 1.0) * step(0.0, " + uv + ".y) * step(" + uv + ".y, 1.0) * texture2D(" + s + ", vec2(" + uv + ".x, 1.0 - " + uv + ".y)).r";
		});
		return o == TEXT_OUTPUT ? v : "1.0 - " + v;
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "text", json_string(text.c_str()));
		json_object_set_new(rootJ, "font", json_integer(font));
		json_object_set_new(rootJ, "fontPath", json_string(fontPath.c_str()));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		json_t* j;
		if ((j = json_object_get(rootJ, "text")))
			text = json_string_value(j);
		if ((j = json_object_get(rootJ, "font")))
			font = clamp((int) json_integer_value(j), 0, 2);
		if ((j = json_object_get(rootJ, "fontPath")))
			fontPath = json_string_value(j);
		dirty = true;
	}
};

/** Font files installed on this computer, as (name, path), sorted by name. Scanned once, the first time it is asked for. */
static const std::vector<std::pair<std::string, std::string>>& systemFonts() {
	static std::vector<std::pair<std::string, std::string>> fonts;
	static bool scanned = false;
	if (scanned)
		return fonts;
	scanned = true;
	std::vector<std::string> dirs;
#if defined ARCH_MAC
	dirs.push_back("/System/Library/Fonts");
	dirs.push_back("/Library/Fonts");
	if (const char* home = std::getenv("HOME"))
		dirs.push_back(std::string(home) + "/Library/Fonts");
#elif defined ARCH_WIN
	if (const char* win = std::getenv("WINDIR"))
		dirs.push_back(std::string(win) + "\\Fonts");
	if (const char* local = std::getenv("LOCALAPPDATA"))
		dirs.push_back(std::string(local) + "\\Microsoft\\Windows\\Fonts");
#else
	dirs.push_back("/usr/share/fonts");
	dirs.push_back("/usr/local/share/fonts");
	if (const char* home = std::getenv("HOME")) {
		dirs.push_back(std::string(home) + "/.fonts");
		dirs.push_back(std::string(home) + "/.local/share/fonts");
	}
#endif
	std::set<std::string> seen;
	for (const std::string& dir : dirs) {
		if (!system::isDirectory(dir))
			continue;
		std::vector<std::string> entries;
		try {
			entries = system::getEntries(dir, 4);
		}
		catch (std::exception& e) {
			continue;
		}
		for (const std::string& path : entries) {
			std::string ext = string::lowercase(system::getExtension(path));
			if (ext != ".ttf" && ext != ".otf" && ext != ".ttc")
				continue;
			std::string name = system::getStem(path);
			if (name.empty() || name[0] == '.' || !seen.insert(string::lowercase(name)).second)
				continue;
			fonts.push_back(std::make_pair(name, path));
		}
	}
	std::sort(fonts.begin(), fonts.end(), [](const std::pair<std::string, std::string>& a, const std::pair<std::string, std::string>& b) {
		return string::lowercase(a.first) < string::lowercase(b.first);
	});
	return fonts;
}

struct TitlesField : ui::TextField {
	Titles* m = NULL;
	void onChange(const ChangeEvent& e) override {
		if (m) {
			m->text = getText();
			m->dirty = true;
		}
	}
	void onSelectKey(const SelectKeyEvent& e) override {
		if (e.action == GLFW_PRESS && (e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER)) {
			ui::MenuOverlay* overlay = getAncestorOfType<ui::MenuOverlay>();
			if (overlay)
				overlay->requestDelete();
			e.consume(this);
			return;
		}
		ui::TextField::onSelectKey(e);
	}
};

struct TitlesWidget : TheiaWidget {
	static const int TW = 2048, TH = 512;
	NVGLUframebuffer* fb = NULL;

	TitlesWidget(Titles* module) {
		begin(module, 6, "TITLES", ACC_GEN);
		TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(2.f, 12.5f)));
		d->box.size = mm2px(Vec(W - 4.f, 6.f));
		d->color = ACC_GEN;
		d->size = 7.5f;
		d->text = [module]() {
			if (!module)
				return std::string("THEIA");
			return module->text.size() > 14 ? module->text.substr(0, 13) + "~" : module->text;
		};
		addChild(d);
		smallKnob(col(0, 2), 32.f, Titles::X_PARAM, "X");
		smallKnob(col(1, 2), 32.f, Titles::Y_PARAM, "Y");
		in(col(0, 2), 47.f, Titles::X_INPUT, "");
		in(col(1, 2), 47.f, Titles::Y_INPUT, "");
		smallKnob(col(0, 2), 65.f, Titles::SIZE_PARAM, "SIZE");
		in(col(1, 2), 65.f, Titles::SIZE_INPUT, "CV");
		divider(76.f);
		out(col(0, 2), 98.f, Titles::TEXT_OUTPUT, "TEXT");
		out(col(1, 2), 98.f, Titles::INV_OUTPUT, "INV");
	}

	~TitlesWidget() {
		Titles* m = dynamic_cast<Titles*>(module);
		if (m)
			m->tex = 0;
		if (fb)
			nvgluDeleteFramebuffer(fb);
	}

	/** Draw the text into a texture the shaders can read. */
	void renderText(Titles* m) {
		NVGcontext* vg = APP->window->fbVg;
		if (!vg)
			return;
		if (!fb)
			fb = nvgluCreateFramebuffer(vg, TW, TH, 0);
		if (!fb)
			return;
		static const char* files[3] = {"res/fonts/DejaVuSans.ttf", "res/fonts/Nunito-Bold.ttf", "res/fonts/ShareTechMono-Regular.ttf"};
		std::shared_ptr<window::Font> font;
		m->fontMissing = false;
		if (!m->fontPath.empty()) {
			// A font file from this computer. It may be missing (a patch from another machine) or in a
			// format Rack cannot read; either way fall back to a built-in font and keep the text showing.
			try {
				if (system::isFile(m->fontPath))
					font = APP->window->loadFont(m->fontPath);
			}
			catch (std::exception& e) {
				font = NULL;
			}
			if (!font || font->handle < 0) {
				font = NULL;
				m->fontMissing = true;
			}
		}
		if (!font)
			font = APP->window->loadFont(asset::system(files[clamp(m->font, 0, 2)]));
		std::vector<std::string> lines = string::split(m->text, "|");
		if (lines.empty())
			lines.push_back("");
		nvgluBindFramebuffer(fb);
		glViewport(0, 0, TW, TH);
		glClearColor(0.f, 0.f, 0.f, 0.f);
		glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
		nvgBeginFrame(vg, TW, TH, 1.f);
		if (font && font->handle >= 0) {
			nvgFontFaceId(vg, font->handle);
			nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
			// the largest size at which every line fits
			nvgFontSize(vg, 100.f);
			float widest = 1.f;
			for (const std::string& l : lines) {
				float bounds[4] = {};
				nvgTextBounds(vg, 0.f, 0.f, l.c_str(), NULL, bounds);
				widest = std::max(widest, bounds[2] - bounds[0]);
			}
			float lineH = 120.f;
			float scale = std::min(0.94f * TW / widest, 0.94f * TH / (lineH * lines.size()));
			nvgFontSize(vg, 100.f * scale);
			nvgFillColor(vg, nvgRGB(255, 255, 255));
			for (size_t i = 0; i < lines.size(); i++) {
				float y = TH * 0.5f + (i - 0.5f * (lines.size() - 1)) * lineH * scale;
				nvgText(vg, TW * 0.5f, y, lines[i].c_str(), NULL);
			}
		}
		nvgEndFrame(vg);
		nvgluBindFramebuffer(NULL);
		m->tex = fb->texture;
	}

	void step() override {
		Titles* m = dynamic_cast<Titles*>(module);
		if (m && (m->dirty || !fb)) {
			m->dirty = false;
			renderText(m);
		}
		TheiaWidget::step();
	}

	void appendContextMenu(ui::Menu* menu) override {
		Titles* m = dynamic_cast<Titles*>(module);
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("Text (use | for a new line)"));
		TitlesField* field = new TitlesField;
		field->box.size.x = 260.f;
		field->m = m;
		field->setText(m->text);
		menu->addChild(field);
		std::string current = m->fontPath.empty() ? std::string(m->font == 1 ? "Bold" : (m->font == 2 ? "Mono" : "Sans")) : system::getStem(m->fontPath) + (m->fontMissing ? " (not found)" : "");
		menu->addChild(createSubmenuItem("Font", current, [m](ui::Menu* sub) {
			static const char* builtin[3] = {"Sans", "Bold", "Mono"};
			for (int i = 0; i < 3; i++) {
				sub->addChild(createCheckMenuItem(builtin[i], "",
					[m, i]() { return m->fontPath.empty() && m->font == i; },
					[m, i]() { m->font = i; m->fontPath = ""; m->dirty = true; }));
			}
			sub->addChild(new ui::MenuSeparator);
			sub->addChild(createMenuItem("Choose a font file...", "", [m]() {
				osdialog_filters* filters = osdialog_filters_parse("Font:ttf,otf,ttc");
				char* p = osdialog_file(OSDIALOG_OPEN, NULL, NULL, filters);
				osdialog_filters_free(filters);
				if (p) {
					m->fontPath = p;
					m->dirty = true;
					std::free(p);
				}
			}));
			// Fonts installed on this computer, grouped by first letter so the list stays usable.
			const std::vector<std::pair<std::string, std::string>>& fonts = systemFonts();
			sub->addChild(createMenuLabel(string::f("Installed fonts (%d)", (int) fonts.size())));
			std::string groups = "ABCDEFGHIJKLMNOPQRSTUVWXYZ#";
			for (char g : groups) {
				std::vector<std::pair<std::string, std::string>> in;
				for (const std::pair<std::string, std::string>& f : fonts) {
					char c = (char) std::toupper((unsigned char) f.first[0]);
					bool letter = c >= 'A' && c <= 'Z';
					if ((letter && c == g) || (!letter && g == '#'))
						in.push_back(f);
				}
				if (in.empty())
					continue;
				sub->addChild(createSubmenuItem(std::string(1, g), string::f("%d", (int) in.size()), [m, in](ui::Menu* letterMenu) {
					for (const std::pair<std::string, std::string>& f : in) {
						std::string path = f.second;
						letterMenu->addChild(createCheckMenuItem(f.first, "",
							[m, path]() { return m->fontPath == path; },
							[m, path]() { m->fontPath = path; m->dirty = true; }));
					}
				}));
			}
		}));
	}
};

Model* modelTitles = createModel<Titles, TitlesWidget>("Titles");

// ---------------------------------------------------------------- Power (switches the picture, its colours and monochrome on and off)

struct Power : TheiaModule {
	enum ParamId { POWER_PARAM, STYLE_PARAM, TIME_PARAM, R_PARAM, G_PARAM, B_PARAM, MONO_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, POWER_INPUT, TIME_INPUT, RLEVEL_INPUT, GLEVEL_INPUT, BLEVEL_INPUT, MONO_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };
	enum Style { CUT, FADE, LINES, SCATTER, TUBE, STYLES_LEN };

	/** The POWER jack flips the switch on each trigger instead of following a gate. */
	bool toggleMode = false;
	/** Monochrome shows the brightness of all three colours instead of red alone. */
	bool monoLuma = false;
	dsp::SchmittTrigger powerTrigger;

	// UI thread
	float x = 1.f; // 0 = off, 1 = on, in between while switching
	bool falling = false;
	int64_t last = -1;

	static const char* styleName(int s) {
		static const char* names[STYLES_LEN] = {"Cut", "Fade", "Line by line", "Scattered lines", "Old TV"};
		return names[clamp(s, 0, STYLES_LEN - 1)];
	}
	int style() {
		return clamp((int) std::round(params[STYLE_PARAM].getValue()), 0, STYLES_LEN - 1);
	}

	Power() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(POWER_PARAM, 0.f, 1.f, 1.f, "Picture", {"Off", "On"});
		std::vector<std::string> names;
		for (int i = 0; i < STYLES_LEN; i++)
			names.push_back(styleName(i));
		configSwitch(STYLE_PARAM, 0.f, STYLES_LEN - 1, TUBE, "Switching style", names);
		configParam(TIME_PARAM, 0.f, 1.f, 0.4f, "Switching time (up to 4 s)");
		static const char* colours[3] = {"Red", "Green", "Blue"};
		for (int i = 0; i < 3; i++) {
			configSwitch(R_PARAM + i, 0.f, 1.f, 1.f, colours[i], {"Off", "On"});
			configInput(R_INPUT + i, i ? colours[i] : "Red (alone: all three outputs)");
			configInput(RLEVEL_INPUT + i, std::string(colours[i]) + " level (0 V = off, 5 V and up = full)");
			configOutput(R_OUTPUT + i, colours[i]);
			configBypass(R_INPUT + i, R_OUTPUT + i);
		}
		configSwitch(MONO_PARAM, 0.f, 1.f, 0.f, "Monochrome", {"Off", "On"});
		configInput(POWER_INPUT, "Picture on / off (CV gate: high = on; trigger mode in the menu)");
		configInput(TIME_INPUT, "Switching time (CV)");
		configInput(MONO_INPUT, "Monochrome (0 V = colour, 5 V and up = monochrome)");
		rgbIn(R_INPUT, G_INPUT, B_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	void process(const ProcessArgs& args) override {
		TheiaModule::process(args);
		if (powerTrigger.process(cvVoltage(POWER_INPUT), 0.1f, 1.f) && toggleMode)
			params[POWER_PARAM].setValue(params[POWER_PARAM].getValue() > 0.5f ? 0.f : 1.f);
	}

	bool isOn() {
		if (params[POWER_PARAM].getValue() < 0.5f)
			return false;
		// a gate follows ordinary CV only; a video cable here is ignored
		bool video = (videoMask.load(std::memory_order_relaxed) >> POWER_INPUT) & 1;
		if (toggleMode || video || !inputs[POWER_INPUT].isConnected())
			return true;
		return inputs[POWER_INPUT].getVoltage() >= 1.f;
	}

	void frame(const FrameInfo& fi) override {
		float goal = isOn() ? 1.f : 0.f;
		float t = clamp(params[TIME_PARAM].getValue() + 0.2f * cvVoltage(TIME_INPUT), 0.f, 1.f);
		float secs = 4.f * t * t;
		if (last < 0 || style() == CUT || secs < 0.001f) {
			// a patch that is just loading opens in its saved state, without a switch-on effect
			x = goal;
		}
		else if (fi.frame > last) {
			// the lines always run from the top; the direction only changes from rest, so turning back midway does not jump
			if (x >= 1.f && goal < 0.5f)
				falling = true;
			if (x <= 0.f && goal > 0.5f)
				falling = false;
			float step = float(fi.frame - last) / (float) fi.fps / secs;
			x += clamp(goal - x, -step, step);
		}
		last = fi.frame;
	}

	int variant() override {
		return style() * 2 + (monoLuma ? 1 : 0) + 1;
	}

	/** Colour channel before the power effect: the input times its switch and level. */
	std::string channel(Builder& b, int c) {
		return b.shared(this, string::f("v%d", c), "float", [&]() {
			int src = rgbSource(b, this, R_INPUT, c);
			if (src < 0)
				return std::string("0.0");
			std::string v = b.par(this, R_PARAM + c);
			if (b.isConnected(this, RLEVEL_INPUT + c))
				v += " * clamp(" + b.in(this, RLEVEL_INPUT + c) + ", 0.0, 1.0)";
			if (style() != TUBE)
				return v + " * " + b.in(this, src);
			// Old TV: squash to a bright line, then to a dot, then go out.
			std::string f = b.func(this, src);
			std::string X = b.shared(this, "x", "float", [&]() { return b.uni([this]() { return x; }); });
			std::string sz = b.shared(this, "sz", "vec2", [&]() {
				return "vec2(mix(0.004, 1.0, smoothstep(0.12, 0.4, " + X + ")), mix(0.006, 1.0, smoothstep(0.4, 1.0, " + X + ")))";
			});
			std::string q = b.shared(this, "q", "vec2", [&]() { return "(p - 0.5) / " + sz + " + 0.5"; });
			std::string in = b.shared(this, "in", "float", [&]() {
				return "step(0.0, " + q + ".x) * step(" + q + ".x, 1.0) * step(0.0, " + q + ".y) * step(" + q + ".y, 1.0) * smoothstep(0.0, 0.12, " + X + ")";
			});
			return v + " * " + in + " * mix(" + f + "(clamp(" + q + ", 0.0, 1.0)) * (3.0 - 2.0 * " + sz + ".y), 1.0, 0.8 * (1.0 - smoothstep(0.0, 0.25, " + sz + ".y)))";
		});
	}

	std::string emit(Builder& b, int o) override {
		int c = clamp(o, 0, 2);
		std::string mono = b.shared(this, "m", "float", [&]() {
			return monoLuma ? "dot(vec3(" + channel(b, 0) + ", " + channel(b, 1) + ", " + channel(b, 2) + "), vec3(0.299, 0.587, 0.114))" : channel(b, 0);
		});
		std::string amt = b.shared(this, "ma", "float", [&]() {
			return "clamp(" + b.par(this, MONO_PARAM) + " + " + b.in(this, MONO_INPUT) + ", 0.0, 1.0)";
		});
		std::string v = "mix(" + channel(b, c) + ", " + mono + ", " + amt + ")";
		if (style() == TUBE)
			return v;
		std::string on = b.shared(this, "on", "float", [&]() {
			std::string X = b.uni([this]() { return x; });
			if (style() == LINES) {
				std::string y = b.tmp("(floor(p.y * 240.0) + 0.5) / 240.0");
				return "mix(step(" + y + ", " + X + "), step(1.0 - " + X + ", " + y + "), " + b.uni([this]() { return falling ? 1.f : 0.f; }) + ")";
			}
			if (style() == SCATTER)
				return "step(0.001 + 0.998 * fract(sin(floor(p.y * 240.0) * 12.9898) * 43758.5453), " + X + ")";
			return X + " * " + X + " * (3.0 - 2.0 * " + X + ")";
		});
		return "(" + v + ") * " + on;
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "toggleMode", json_boolean(toggleMode));
		json_object_set_new(rootJ, "monoLuma", json_boolean(monoLuma));
		return rootJ;
	}
	void dataFromJson(json_t* rootJ) override {
		json_t* j;
		if ((j = json_object_get(rootJ, "toggleMode")))
			toggleMode = json_boolean_value(j);
		if ((j = json_object_get(rootJ, "monoLuma")))
			monoLuma = json_boolean_value(j);
	}
};

struct PowerWidget : TheiaWidget {
	PowerWidget(Power* module) {
		begin(module, 8, "POWER", ACC_COL);
		TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(2.5f, 12.5f)));
		d->box.size = mm2px(Vec(W - 5.f, 6.f));
		d->color = ACC_COL;
		d->size = 7.5f;
		d->text = [module]() {
			return std::string(Power::styleName(module ? module->style() : (int) Power::TUBE));
		};
		addChild(d);
		sw2(col(0, 3), 31.f, Power::POWER_PARAM, "ON");
		smallKnob(col(1, 3), 31.f, Power::STYLE_PARAM, "STYLE");
		smallKnob(col(2, 3), 31.f, Power::TIME_PARAM, "TIME");
		in(col(0, 3), 46.f, Power::POWER_INPUT, "GATE");
		in(col(2, 3), 46.f, Power::TIME_INPUT, "CV");
		divider(54.f);
		static const char* names[4] = {"R", "G", "B", "MONO"};
		for (int i = 0; i < 4; i++) {
			sw2(colM(i, 4), 65.f, Power::R_PARAM + i, names[i]);
			in(colM(i, 4), 76.f, Power::RLEVEL_INPUT + i, "");
		}
		divider(83.f);
		static const char* ins[3] = {"R IN", "G IN", "B IN"};
		for (int i = 0; i < 3; i++) {
			in(col(i, 3), 94.f, Power::R_INPUT + i, ins[i]);
			out(col(i, 3), 111.f, Power::R_OUTPUT + i, names[i]);
		}
	}

	void appendContextMenu(ui::Menu* menu) override {
		Power* m = dynamic_cast<Power*>(module);
		if (!m)
			return;
		TheiaWidget::appendContextMenu(menu);
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createIndexSubmenuItem("GATE input", {"Gate: high = on", "Trigger: each one switches"},
			[m]() { return (size_t) m->toggleMode; },
			[m](size_t i) { m->toggleMode = i == 1; }));
		menu->addChild(createIndexSubmenuItem("Mono shows", {"Red only (like unplugging G and B)", "Brightness of all three"},
			[m]() { return (size_t) m->monoLuma; },
			[m](size_t i) { m->monoLuma = i == 1; }));
	}
};

Model* modelPower = createModel<Power, PowerWidget>("Power");

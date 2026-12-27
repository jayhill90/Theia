#include "Theia.hpp"
#include "Widgets.hpp"

using namespace theia;

#define THEIA_ENUMS_END LIGHTS_LEN = 0

static const std::string ASPECT = "(uRes.x / uRes.y)";

/** Adds a GLSL helper to the shader, once. `marker` is a piece of its text that nothing else contains. */
static void helper(Builder& b, const char* marker, const char* code) {
	if (b.funcDecl.find(marker) == std::string::npos)
		b.funcDecl += code;
}

/** The usual three colour jacks in and out. */
template <class T>
static void rgbJacks(T* m) {
	m->configInput(T::R_INPUT, "Red (alone: all three outputs)");
	m->configInput(T::G_INPUT, "Green");
	m->configInput(T::B_INPUT, "Blue");
	m->configOutput(T::R_OUTPUT, "Red");
	m->configOutput(T::G_OUTPUT, "Green");
	m->configOutput(T::B_OUTPUT, "Blue");
	for (int i = 0; i < 3; i++)
		m->configBypass(T::R_INPUT + i, T::R_OUTPUT + i);
	m->rgbIn(T::R_INPUT, T::G_INPUT, T::B_INPUT);
	m->rgbOut(T::R_OUTPUT, T::G_OUTPUT, T::B_OUTPUT);
}

template <class T>
static void rgbRows(TheiaWidget* w, float yIn, float yOut) {
	w->in(w->col(0, 3), yIn, T::R_INPUT, "R IN");
	w->in(w->col(1, 3), yIn, T::G_INPUT, "G IN");
	w->in(w->col(2, 3), yIn, T::B_INPUT, "B IN");
	w->out(w->col(0, 3), yOut, T::R_OUTPUT, "R");
	w->out(w->col(1, 3), yOut, T::G_OUTPUT, "G");
	w->out(w->col(2, 3), yOut, T::B_OUTPUT, "B");
}

// ---------------------------------------------------------------- Lens (bulge, twirl, barrel, polar)

struct Lens : TheiaModule {
	enum ParamId { MODE_PARAM, AMOUNT_PARAM, SIZE_PARAM, X_PARAM, Y_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, AMOUNT_INPUT, SIZE_INPUT, X_INPUT, Y_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Lens() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(MODE_PARAM, 0.f, 3.f, 0.f, "Lens", {"Bulge (left: pinch)", "Twirl", "Fisheye (left: pincushion)", "Wrap around the centre (left: unwrap)"});
		configParam(AMOUNT_PARAM, -1.f, 1.f, 0.5f, "Amount");
		configParam(SIZE_PARAM, 0.f, 1.f, 0.5f, "Size of the lens");
		configParam(X_PARAM, -1.f, 1.f, 0.f, "Centre X");
		configParam(Y_PARAM, -1.f, 1.f, 0.f, "Centre Y");
		configInput(AMOUNT_INPUT, "Amount");
		configInput(SIZE_INPUT, "Size");
		configInput(X_INPUT, "Centre X");
		configInput(Y_INPUT, "Centre Y");
		rgbJacks(this);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int src = rgbSource(b, this, R_INPUT, clamp(o, 0, 2));
		if (src < 0)
			return "0.0";
		std::string f = b.func(this, src);
		std::string q = b.shared(this, "q", "vec2", [&]() {
			std::string m = b.par(this, MODE_PARAM);
			std::string a = b.tmp("clamp(" + b.par(this, AMOUNT_PARAM) + " + " + b.in(this, AMOUNT_INPUT) + ", -1.0, 1.0)");
			std::string s = b.tmp("max(" + b.par(this, SIZE_PARAM) + " + " + b.in(this, SIZE_INPUT) + ", 0.02)");
			std::string c = b.tmp("0.5 + 0.5 * vec2(" + b.par(this, X_PARAM) + " + " + b.in(this, X_INPUT) + ", " + b.par(this, Y_PARAM) + " + " + b.in(this, Y_INPUT) + ")", "vec2");
			std::string t = b.tmp("p", "vec2");
			std::string d = string::f("ld%d", b.counter++), r = string::f("lr%d", b.counter++);
			b.raw("  vec2 " + d + " = (p - " + c + ") * vec2(" + ASPECT + ", 1.0);\n"
				"  float " + r + " = length(" + d + ") / " + s + ";\n"
				// bulge: inside the lens, points are fetched from nearer the centre
				"  if (" + m + " < 0.5) {\n    if (" + r + " < 1.0) " + d + " *= pow(max(" + r + ", 0.0001), exp2(2.0 * " + a + ") - 1.0);\n"
				"    " + t + " = " + c + " + " + d + " / vec2(" + ASPECT + ", 1.0);\n  }\n"
				"  else if (" + m + " < 1.5) {\n    float w = 1.0 - min(" + r + ", 1.0);\n    float g = 6.2831853 * " + a + " * w * w;\n"
				"    " + t + " = " + c + " + vec2(" + d + ".x * cos(g) - " + d + ".y * sin(g), " + d + ".x * sin(g) + " + d + ".y * cos(g)) / vec2(" + ASPECT + ", 1.0);\n  }\n"
				"  else if (" + m + " < 2.5) {\n    " + t + " = " + c + " + " + d + " * (1.0 + 0.7 * " + a + " * " + r + " * " + r + ") / (1.0 + 0.7 * " + a + ") / vec2(" + ASPECT + ", 1.0);\n  }\n"
				// wrap: across becomes the angle round the centre, down becomes the distance from it
				"  else {\n    vec2 w = " + a + " > 0.0 ? vec2(atan(" + d + ".y, " + d + ".x + step(abs(" + d + ".x) + abs(" + d + ".y), 0.0)) / 6.2831853 + 0.5, " + r + ")\n"
				"      : " + c + " + p.y * " + s + " * vec2(cos(6.2831853 * p.x), sin(6.2831853 * p.x)) / vec2(" + ASPECT + ", 1.0);\n"
				"    " + t + " = mix(p, w, abs(" + a + "));\n  }\n");
			// past the edges the picture is mirrored, so the lens never runs out of it
			return "1.0 - abs(1.0 - mod(" + t + ", 2.0))";
		});
		return f + "(" + q + ")";
	}
};

struct LensWidget : TheiaWidget {
	LensWidget(Lens* module) {
		begin(module, 10, "LENS", ACC_SPACE);
		smallKnob(col(0, 4), 26.f, Lens::AMOUNT_PARAM, "AMT");
		smallKnob(col(1, 4), 26.f, Lens::SIZE_PARAM, "SIZE");
		smallKnob(col(2, 4), 26.f, Lens::X_PARAM, "X");
		smallKnob(col(3, 4), 26.f, Lens::Y_PARAM, "Y");
		in(col(0, 4), 42.f, Lens::AMOUNT_INPUT, "");
		in(col(1, 4), 42.f, Lens::SIZE_INPUT, "");
		in(col(2, 4), 42.f, Lens::X_INPUT, "");
		in(col(3, 4), 42.f, Lens::Y_INPUT, "");
		smallKnob(col(0, 1), 61.f, Lens::MODE_PARAM, "LENS");
		label(col(0, 1), 67.5f, "BULGE  TWIRL  FISHEYE  WRAP", 5.5f, COL_DIM);
		divider(71.f);
		rgbRows<Lens>(this, 84.f, 104.f);
	}
};

Model* modelLens = createModel<Lens, LensWidget>("Lens");

// ---------------------------------------------------------------- Tiles (repeat in a grid)

struct Tiles : TheiaModule {
	enum ParamId { COLS_PARAM, ROWS_PARAM, OFFSET_PARAM, MIRROR_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, COLS_INPUT, ROWS_INPUT, OFFSET_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Tiles() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(COLS_PARAM, 1.f, 16.f, 3.f, "Tiles across");
		configParam(ROWS_PARAM, 1.f, 16.f, 3.f, "Tiles down");
		getParamQuantity(COLS_PARAM)->snapEnabled = true;
		getParamQuantity(ROWS_PARAM)->snapEnabled = true;
		configParam(OFFSET_PARAM, 0.f, 1.f, 0.f, "Shift of each row against the one above (0.5 = brickwork)");
		configSwitch(MIRROR_PARAM, 0.f, 1.f, 0.f, "Every other tile", {"The same way round", "Mirrored"});
		configInput(COLS_INPUT, "Tiles across");
		configInput(ROWS_INPUT, "Tiles down");
		configInput(OFFSET_INPUT, "Row shift");
		rgbJacks(this);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int src = rgbSource(b, this, R_INPUT, clamp(o, 0, 2));
		if (src < 0)
			return "0.0";
		std::string f = b.func(this, src);
		std::string q = b.shared(this, "q", "vec2", [&]() {
			std::string n = b.tmp("clamp(floor(vec2(" + b.par(this, COLS_PARAM) + " + 15.0 * " + b.in(this, COLS_INPUT) + ", " + b.par(this, ROWS_PARAM) + " + 15.0 * " + b.in(this, ROWS_INPUT) + ") + 0.5), 1.0, 32.0)", "vec2");
			std::string g = b.tmp("p * " + n, "vec2");
			b.raw("  " + g + ".x += (" + b.par(this, OFFSET_PARAM) + " + " + b.in(this, OFFSET_INPUT) + ") * floor(" + g + ".y);\n");
			std::string t = b.tmp("fract(" + g + ")", "vec2");
			return "mix(" + t + ", 1.0 - " + t + ", " + b.par(this, MIRROR_PARAM) + " * mod(floor(" + g + "), 2.0))";
		});
		return f + "(" + q + ")";
	}
};

struct TilesWidget : TheiaWidget {
	TilesWidget(Tiles* module) {
		begin(module, 8, "TILES", ACC_SPACE);
		smallKnob(col(0, 3), 26.f, Tiles::COLS_PARAM, "ACROSS");
		smallKnob(col(1, 3), 26.f, Tiles::ROWS_PARAM, "DOWN");
		smallKnob(col(2, 3), 26.f, Tiles::OFFSET_PARAM, "SHIFT");
		in(col(0, 3), 42.f, Tiles::COLS_INPUT, "");
		in(col(1, 3), 42.f, Tiles::ROWS_INPUT, "");
		in(col(2, 3), 42.f, Tiles::OFFSET_INPUT, "");
		sw2(col(0, 1), 61.f, Tiles::MIRROR_PARAM, "MIRROR");
		divider(71.f);
		rgbRows<Tiles>(this, 84.f, 104.f);
	}
};

Model* modelTiles = createModel<Tiles, TilesWidget>("Tiles");

// ---------------------------------------------------------------- Fringe (colours pulled apart)

struct Fringe : TheiaModule {
	enum ParamId { AMOUNT_PARAM, ANGLE_PARAM, MODE_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, AMOUNT_INPUT, ANGLE_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Fringe() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(AMOUNT_PARAM, 0.f, 1.f, 0.2f, "How far red and blue move apart");
		configParam(ANGLE_PARAM, 0.f, 1.f, 0.f, "Direction", "°", 0.f, 360.f);
		configSwitch(MODE_PARAM, 0.f, 1.f, 0.f, "Shape", {"Straight: the same everywhere", "From the centre: more towards the edges"});
		configInput(AMOUNT_INPUT, "Amount");
		configInput(ANGLE_INPUT, "Direction (5 V = full turn)");
		rgbJacks(this);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		o = clamp(o, 0, 2);
		int src = rgbSource(b, this, R_INPUT, o);
		if (src < 0)
			return "0.0";
		std::string f = b.func(this, src);
		if (o == 1)
			return f + "(p)";
		std::string off = b.shared(this, "off", "vec2", [&]() {
			std::string a = b.tmp("max(" + b.par(this, AMOUNT_PARAM) + " + " + b.in(this, AMOUNT_INPUT) + ", 0.0)");
			std::string g = b.tmp("6.2831853 * (" + b.par(this, ANGLE_PARAM) + " + " + b.in(this, ANGLE_INPUT) + ")");
			std::string c = b.tmp("(p - 0.5) * vec2(" + ASPECT + ", 1.0)", "vec2");
			// straight: up to a twentieth of the picture height. From the centre: turned by the angle, for a twist.
			return "mix(0.05 * " + a + " * vec2(cos(" + g + "), sin(" + g + ")), 0.25 * " + a + " * vec2(" + c + ".x * cos(" + g + ") - " + c + ".y * sin(" + g + "), " + c + ".x * sin(" + g + ") + " + c + ".y * cos(" + g + ")), "
				+ b.par(this, MODE_PARAM) + ") / vec2(" + ASPECT + ", 1.0)";
		});
		return f + "(p " + (o == 0 ? "+ " : "- ") + off + ")";
	}
};

struct FringeWidget : TheiaWidget {
	FringeWidget(Fringe* module) {
		begin(module, 8, "FRINGE", ACC_COL);
		smallKnob(col(0, 2), 26.f, Fringe::AMOUNT_PARAM, "AMOUNT");
		smallKnob(col(1, 2), 26.f, Fringe::ANGLE_PARAM, "ANGLE");
		in(col(0, 2), 42.f, Fringe::AMOUNT_INPUT, "");
		in(col(1, 2), 42.f, Fringe::ANGLE_INPUT, "");
		sw2(col(0, 1), 61.f, Fringe::MODE_PARAM, "FROM CENTRE");
		label(col(0, 1), 67.5f, "STRAIGHT", 6.f, COL_DIM);
		divider(71.f);
		rgbRows<Fringe>(this, 84.f, 104.f);
	}
};

Model* modelFringe = createModel<Fringe, FringeWidget>("Fringe");

// ---------------------------------------------------------------- Blend (blend modes for two colour pictures)

struct Blend : TheiaModule {
	enum ParamId { MODE_PARAM, MIX_PARAM, PARAMS_LEN };
	enum InputId { AR_INPUT, AG_INPUT, AB_INPUT, BR_INPUT, BG_INPUT, BB_INPUT, MIX_INPUT, MODE_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };
	static const int MODES = 14;

	static const char* modeName(int i) {
		static const char* names[MODES] = {"Normal", "Add", "Subtract", "Multiply", "Screen", "Overlay", "Hard light", "Soft light", "Lighten", "Darken", "Difference", "Exclusion", "Dodge", "Burn"};
		return names[clamp(i, 0, MODES - 1)];
	}

	Blend() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		std::vector<std::string> names;
		for (int i = 0; i < MODES; i++)
			names.push_back(modeName(i));
		configSwitch(MODE_PARAM, 0.f, MODES - 1, 4.f, "Blend mode", names);
		configParam(MIX_PARAM, 0.f, 1.f, 1.f, "How much of the blend (0 = picture A alone)");
		static const char* ch[3] = {"red", "green", "blue"};
		for (int i = 0; i < 3; i++) {
			configInput(AR_INPUT + i, string::f("Picture A (underneath) %s", ch[i]));
			configInput(BR_INPUT + i, string::f("Picture B (on top) %s", ch[i]));
			configOutput(R_OUTPUT + i, string::f("%c%s", std::toupper(ch[i][0]), ch[i] + 1));
			configBypass(AR_INPUT + i, R_OUTPUT + i);
		}
		configInput(MIX_INPUT, "Mix");
		configInput(MODE_INPUT, "Blend mode (CV, 5 V spans all of them)");
		rgbIn(AR_INPUT, AG_INPUT, AB_INPUT);
		rgbIn(BR_INPUT, BG_INPUT, BB_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	int mode() {
		return clamp((int) std::round(params[MODE_PARAM].getValue() + 2.6f * cvVoltage(MODE_INPUT)), 0, MODES - 1);
	}

	std::string emit(Builder& b, int o) override {
		o = clamp(o, 0, 2);
		int sa = rgbSource(b, this, AR_INPUT, o), sb = rgbSource(b, this, BR_INPUT, o);
		std::string a = sa < 0 ? "0.0" : b.in(this, sa);
		if (sb < 0)
			return a;
		helper(b, "float blendOp(",
			"float blendOp(float a, float b, float m) {\n"
			"  if (m < 0.5) return b;\n  if (m < 1.5) return a + b;\n  if (m < 2.5) return a - b;\n  if (m < 3.5) return a * b;\n"
			"  if (m < 4.5) return 1.0 - (1.0 - a) * (1.0 - b);\n"
			"  if (m < 5.5) return a < 0.5 ? 2.0 * a * b : 1.0 - 2.0 * (1.0 - a) * (1.0 - b);\n"
			"  if (m < 6.5) return b < 0.5 ? 2.0 * a * b : 1.0 - 2.0 * (1.0 - a) * (1.0 - b);\n"
			"  if (m < 7.5) return (1.0 - 2.0 * b) * a * a + 2.0 * b * a;\n"
			"  if (m < 8.5) return max(a, b);\n  if (m < 9.5) return min(a, b);\n  if (m < 10.5) return abs(a - b);\n"
			"  if (m < 11.5) return a + b - 2.0 * a * b;\n"
			"  if (m < 12.5) return min(a / max(1.0 - b, 0.001), 1.0);\n"
			"  return 1.0 - min((1.0 - a) / max(b, 0.001), 1.0);\n}\n");
		std::string m = b.shared(this, "m", "float", [&]() { return b.uni([this]() { return (float) mode(); }); });
		std::string k = b.shared(this, "k", "float", [&]() { return "clamp(" + b.par(this, MIX_PARAM) + " + " + b.in(this, MIX_INPUT) + ", 0.0, 1.0)"; });
		std::string x = b.tmp("clamp(" + a + ", 0.0, 1.0)");
		return "mix(" + x + ", blendOp(" + x + ", clamp(" + b.in(this, sb) + ", 0.0, 1.0), " + m + "), " + k + ")";
	}
};

struct BlendWidget : TheiaWidget {
	BlendWidget(Blend* module) {
		begin(module, 10, "BLEND", ACC_PROC);
		TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(2.5f, 12.f)));
		d->box.size = mm2px(Vec(W - 5.f, 6.f));
		d->color = ACC_PROC;
		d->text = [module]() { return std::string(Blend::modeName(module ? module->mode() : 4)); };
		addChild(d);
		smallKnob(col(0, 2), 31.f, Blend::MODE_PARAM, "MODE");
		smallKnob(col(1, 2), 31.f, Blend::MIX_PARAM, "MIX");
		in(col(0, 2), 46.f, Blend::MODE_INPUT, "");
		in(col(1, 2), 46.f, Blend::MIX_INPUT, "");
		divider(55.f);
		for (int i = 0; i < 3; i++) {
			static const char* la[3] = {"A R", "A G", "A B"};
			static const char* lb[3] = {"B R", "B G", "B B"};
			static const char* lo[3] = {"R", "G", "B"};
			in(col(i, 3), 67.f, Blend::AR_INPUT + i, la[i]);
			in(col(i, 3), 84.f, Blend::BR_INPUT + i, lb[i]);
			out(col(i, 3), 104.f, Blend::R_OUTPUT + i, lo[i]);
		}
	}
};

Model* modelBlend = createModel<Blend, BlendWidget>("Blend");

// ---------------------------------------------------------------- Screen (halftone dots, lines, ordered dither)

struct Screen : TheiaModule {
	enum ParamId { MODE_PARAM, SIZE_PARAM, ANGLE_PARAM, LEVELS_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, SIZE_INPUT, ANGLE_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Screen() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(MODE_PARAM, 0.f, 2.f, 2.f, "Screen", {"Dither: a pattern of coarse pixels in a few levels", "Lines that swell with brightness", "Dots that grow with brightness"});
		configParam(SIZE_PARAM, 0.f, 1.f, 0.3f, "Size of the dots, lines or pixels");
		configParam(ANGLE_PARAM, 0.f, 1.f, 0.125f, "Angle of the dots or lines", "°", 0.f, 180.f);
		configParam(LEVELS_PARAM, 2.f, 8.f, 2.f, "Dither: brightness levels");
		getParamQuantity(LEVELS_PARAM)->snapEnabled = true;
		configInput(SIZE_INPUT, "Size");
		configInput(ANGLE_INPUT, "Angle (5 V = half a turn)");
		rgbJacks(this);
		initTaps();
	}

	float pixelScale = 1.f;
	void frame(const FrameInfo& fi) override {
		pixelScale = fi.pixelScale;
	}

	std::string emit(Builder& b, int o) override {
		int src = rgbSource(b, this, R_INPUT, clamp(o, 0, 2));
		if (src < 0)
			return "0.0";
		std::string f = b.func(this, src);
		helper(b, "float bayer4(",
			"float bayer2(vec2 a) {\n  a = floor(a);\n  return fract(a.x / 2.0 + a.y * a.y * 0.75);\n}\n"
			"float bayer4(vec2 a) {\n  return bayer2(0.5 * a) * 0.25 + bayer2(a);\n}\n");
		std::string m = b.par(this, MODE_PARAM);
		// the same grid for all three colours
		std::string cell = b.shared(this, "cell", "float", [&]() {
			std::string s = b.tmp("clamp(" + b.par(this, SIZE_PARAM) + " + " + b.in(this, SIZE_INPUT) + ", 0.0, 1.0)");
			return "max((3.0 + 37.0 * " + s + " * " + s + ") * " + b.uni([this]() { return pixelScale; }) + ", 2.0)";
		});
		std::string rot = b.shared(this, "rot", "vec2", [&]() {
			std::string g = b.tmp("3.14159265 * (" + b.par(this, ANGLE_PARAM) + " + " + b.in(this, ANGLE_INPUT) + ")");
			return "vec2(cos(" + g + "), sin(" + g + "))";
		});
		std::string uv = b.shared(this, "uv", "vec2", [&]() {
			return "vec2(" + rot + ".x * p.x * uRes.x + " + rot + ".y * p.y * uRes.y, " + rot + ".x * p.y * uRes.y - " + rot + ".y * p.x * uRes.x) / " + cell;
		});
		// the middle of this pixel's dot, back in the picture
		std::string mid = b.shared(this, "mid", "vec2", [&]() {
			std::string c = b.tmp("(floor(" + uv + ") + 0.5) * " + cell, "vec2");
			return "vec2(" + rot + ".x * " + c + ".x - " + rot + ".y * " + c + ".y, " + rot + ".y * " + c + ".x + " + rot + ".x * " + c + ".y) / uRes";
		});
		// dither works on upright blocks a third of that size
		std::string blk = b.shared(this, "blk", "vec2", [&]() { return "floor(p * uRes / max(floor(" + cell + " / 3.0), 1.0))"; });
		// one look at the picture, at the place this kind of screen wants
		std::string w = b.shared(this, "w", "float", [&]() { return "max(floor(" + cell + " / 3.0), 1.0)"; });
		std::string s = b.tmp("clamp(" + f + "(" + m + " < 0.5 ? (" + blk + " + 0.5) * " + w + " / uRes : (" + m + " < 1.5 ? p : " + mid + ")), 0.0, 1.0)");
		std::string v = b.tmp("0.0");
		b.raw("  if (" + m + " < 0.5) {\n    float n = floor(" + b.par(this, LEVELS_PARAM) + " + 0.5) - 1.0;\n"
			"    " + v + " = floor(" + s + " * n + bayer4(" + blk + ") + 0.03) / n;\n  }\n"
			"  else if (" + m + " < 1.5) {\n    float e = 1.4 / " + cell + ";\n"
			// black leaves no line at all and white no gap
			"    float t = " + s + " * (1.0 + 2.0 * e) - e;\n"
			"    " + v + " = 1.0 - smoothstep(t - e, t + e, abs(fract(" + uv + ".y) - 0.5) * 2.0);\n  }\n"
			"  else {\n    float e = 0.7 / " + cell + ", r = sqrt(" + s + ") * (0.71 + 2.0 * e) - e;\n"
			"    " + v + " = 1.0 - smoothstep(r - e, r + e, length(fract(" + uv + ") - 0.5));\n  }\n");
		return v;
	}
};

struct ScreenWidget : TheiaWidget {
	ScreenWidget(Screen* module) {
		begin(module, 8, "SCREEN", ACC_SHAPE);
		smallKnob(col(0, 2), 26.f, Screen::SIZE_PARAM, "SIZE");
		smallKnob(col(1, 2), 26.f, Screen::ANGLE_PARAM, "ANGLE");
		in(col(0, 2), 42.f, Screen::SIZE_INPUT, "");
		in(col(1, 2), 42.f, Screen::ANGLE_INPUT, "");
		sw3(col(0, 2), 61.f, Screen::MODE_PARAM, "DOTS");
		label(col(0, 2) + 7.f, 61.f, "LINES", 6.f, COL_DIM);
		label(col(0, 2), 67.5f, "DITHER", 6.f, COL_DIM);
		smallKnob(col(1, 2) + 3.f, 61.f, Screen::LEVELS_PARAM, "LEVELS");
		divider(71.f);
		rgbRows<Screen>(this, 84.f, 104.f);
	}
};

Model* modelScreen = createModel<Screen, ScreenWidget>("Screen");

// ---------------------------------------------------------------- Clouds (moving noise and cells)

struct Clouds : TheiaModule {
	enum ParamId { SCALE_PARAM, DETAIL_PARAM, SPEED_PARAM, PARAMS_LEN };
	enum InputId { SCALE_INPUT, SPEED_INPUT, X_INPUT, Y_INPUT, INPUTS_LEN };
	enum OutputId { CLOUD_OUTPUT, CELLS_OUTPUT, WALLS_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	double t = 0.0;
	int64_t last = -1;

	Clouds() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(SCALE_PARAM, 0.f, 1.f, 0.35f, "Size of the pattern (left: large)");
		configParam(DETAIL_PARAM, 0.f, 1.f, 0.6f, "Fine detail in the clouds");
		configParam(SPEED_PARAM, -1.f, 1.f, 0.3f, "How fast the pattern changes");
		configInput(SCALE_INPUT, "Size");
		configInput(SPEED_INPUT, "Speed (CV)");
		configInput(X_INPUT, "Sideways shift: a voltage moves the pattern, a picture bends it");
		configInput(Y_INPUT, "Up and down shift: a voltage moves the pattern, a picture bends it");
		configOutput(CLOUD_OUTPUT, "Clouds");
		configOutput(CELLS_OUTPUT, "Cells, bright in the middle");
		configOutput(WALLS_OUTPUT, "The walls between the cells");
		initTaps();
	}

	void frame(const FrameInfo& fi) override {
		if (last >= 0 && fi.frame > last) {
			float k = clamp(params[SPEED_PARAM].getValue() + 0.2f * cvVoltage(SPEED_INPUT), -1.f, 1.f);
			t += double(fi.frame - last) / fi.fps * 1.5 * k * std::fabs(k);
			// far from zero the pattern would lose its fine steps
			if (std::fabs(t) > 4096.0)
				t = 0.0;
		}
		last = fi.frame;
	}

	std::string emit(Builder& b, int o) override {
		helper(b, "float cloudHash(",
			"float cloudHash(vec3 q) {\n  q = fract(q * 0.1031);\n  q += dot(q, q.zyx + 31.32);\n  return fract((q.x + q.y) * q.z);\n}\n"
			"float cloudNoise(vec3 x) {\n  vec3 i = floor(x), f = fract(x);\n  f = f * f * (3.0 - 2.0 * f);\n"
			"  return mix(mix(mix(cloudHash(i), cloudHash(i + vec3(1.0, 0.0, 0.0)), f.x), mix(cloudHash(i + vec3(0.0, 1.0, 0.0)), cloudHash(i + vec3(1.0, 1.0, 0.0)), f.x), f.y),\n"
			"    mix(mix(cloudHash(i + vec3(0.0, 0.0, 1.0)), cloudHash(i + vec3(1.0, 0.0, 1.0)), f.x), mix(cloudHash(i + vec3(0.0, 1.0, 1.0)), cloudHash(i + vec3(1.0, 1.0, 1.0)), f.x), f.y), f.z);\n}\n"
			"float cloudSum(vec2 q, float t, float gain) {\n  float v = 0.0, a = 0.5, n = 0.0;\n"
			"  for (int i = 0; i < 5; i++) {\n    v += a * cloudNoise(vec3(q, t));\n    n += a;\n    q = q * 2.03 + 17.7;\n    t = t * 1.31 + 3.1;\n    a *= gain;\n  }\n  return v / n;\n}\n"
			"vec2 cloudCells(vec2 q, float t) {\n  vec2 i = floor(q), f = fract(q);\n  float d1 = 8.0, d2 = 8.0;\n"
			"  for (int y = -1; y <= 1; y++) {\n    for (int x = -1; x <= 1; x++) {\n      vec2 g = vec2(float(x), float(y));\n"
			"      vec3 h = fract(vec3(i.xyx + g.xyx) * vec3(0.1031, 0.1030, 0.0973));\n      h += dot(h, h.yzx + 33.33);\n"
			"      vec2 c = 0.5 + 0.4 * sin(6.2831853 * (t + fract((h.xx + h.yz) * h.zy)));\n"
			"      float d = length(g + c - f);\n      if (d < d1) {\n        d2 = d1;\n        d1 = d;\n      }\n      else if (d < d2) d2 = d;\n    }\n  }\n  return vec2(d1, d2);\n}\n");
		std::string q = b.shared(this, "q", "vec2", [&]() {
			std::string s = b.tmp("1.5 * pow(27.0, clamp(" + b.par(this, SCALE_PARAM) + " + " + b.in(this, SCALE_INPUT) + ", 0.0, 1.3))");
			return "((p - 0.5) * vec2(" + ASPECT + ", 1.0) + vec2(" + b.in(this, X_INPUT) + ", " + b.in(this, Y_INPUT) + ")) * " + s + " + 40.0";
		});
		std::string time = b.shared(this, "t", "float", [&]() { return b.uni([this]() { return (float) t; }); });
		if (o == CLOUD_OUTPUT) {
			b.cost += 6.0;
			return "clamp((cloudSum(" + q + ", " + time + ", 0.15 + 0.55 * " + b.par(this, DETAIL_PARAM) + ") - 0.5) * 2.2 + 0.5, 0.0, 1.0)";
		}
		std::string c = b.shared(this, "c", "vec2", [&]() {
			b.cost += 3.0;
			return "cloudCells(" + q + ", 0.3 * " + time + ")";
		});
		if (o == CELLS_OUTPUT)
			return "clamp(1.0 - " + c + ".x, 0.0, 1.0)";
		return "1.0 - smoothstep(0.0, 0.12, " + c + ".y - " + c + ".x)";
	}
};

struct CloudsWidget : TheiaWidget {
	CloudsWidget(Clouds* module) {
		begin(module, 8, "CLOUDS", ACC_GEN);
		smallKnob(col(0, 3), 26.f, Clouds::SCALE_PARAM, "SIZE");
		smallKnob(col(1, 3), 26.f, Clouds::DETAIL_PARAM, "DETAIL");
		smallKnob(col(2, 3), 26.f, Clouds::SPEED_PARAM, "SPEED");
		in(col(0, 3), 42.f, Clouds::SCALE_INPUT, "");
		in(col(2, 3), 42.f, Clouds::SPEED_INPUT, "");
		in(col(0, 2), 62.f, Clouds::X_INPUT, "X");
		in(col(1, 2), 62.f, Clouds::Y_INPUT, "Y");
		divider(73.f);
		out(col(0, 3), 98.f, Clouds::CLOUD_OUTPUT, "CLOUD");
		out(col(1, 3), 98.f, Clouds::CELLS_OUTPUT, "CELLS");
		out(col(2, 3), 98.f, Clouds::WALLS_OUTPUT, "WALLS");
	}
};

Model* modelClouds = createModel<Clouds, CloudsWidget>("Clouds");

// ---------------------------------------------------------------- Glow (soft light around bright parts)

struct Glow : TheiaModule {
	enum ParamId { AMOUNT_PARAM, SIZE_PARAM, THRESH_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, AMOUNT_INPUT, SIZE_INPUT, THRESH_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Glow() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(AMOUNT_PARAM, 0.f, 2.f, 0.8f, "Glow amount");
		configParam(SIZE_PARAM, 0.f, 1.f, 0.5f, "How far the glow spreads");
		configParam(THRESH_PARAM, 0.f, 1.f, 0.4f, "Only parts brighter than this glow");
		configInput(AMOUNT_INPUT, "Amount");
		configInput(SIZE_INPUT, "Spread");
		configInput(THRESH_INPUT, "Threshold");
		rgbJacks(this);
		initTaps();
	}

	/*
	The bright parts of the picture are kept at half size, and the graphics card makes ever smaller copies of
	that. A small copy shown large is a blurred picture, so the glow costs three reads per pixel, whatever its
	size. It shows the picture of one frame ago.
	*/
	bool hasBuffer() override {
		return true;
	}
	bool bufferMipmaps() override {
		return true;
	}
	bool bufferRepeat() override {
		return false;
	}
	void bufferSize(int& bw, int& bh) override {
		bw = (bw + 1) / 2;
		bh = (bh + 1) / 2;
	}

	std::string emitBuffer(Builder& b) override {
		std::string c = "vec3(";
		for (int i = 0; i < 3; i++) {
			int src = rgbSource(b, this, R_INPUT, i);
			c += std::string(i ? ", " : "") + (src < 0 ? std::string("0.0") : b.in(this, src));
		}
		std::string t = b.tmp("clamp(" + b.par(this, THRESH_PARAM) + " + " + b.in(this, THRESH_INPUT) + ", 0.0, 0.98)");
		return "max(clamp(" + c + "), 0.0, 1.0) - " + t + ", 0.0) / (1.0 - " + t + ")";
	}

	std::string emit(Builder& b, int o) override {
		o = clamp(o, 0, 2);
		int src = rgbSource(b, this, R_INPUT, o);
		if (src < 0)
			return "0.0";
		std::string g = b.shared(this, "g", "vec3", [&]() {
			std::string s = b.bufferSampler(this);
			std::string l = b.tmp("1.0 + 4.5 * clamp(" + b.par(this, SIZE_PARAM) + " + " + b.in(this, SIZE_INPUT) + ", 0.0, 1.0)");
			std::string u = b.tmp("vec2(p.x, 1.0 - p.y)", "vec2");
			b.cost += 2.0;
			return "max(" + b.par(this, AMOUNT_PARAM) + " + 2.0 * " + b.in(this, AMOUNT_INPUT) + ", 0.0) * (0.4 * texture2D(" + s + ", " + u + ", " + l + ").rgb + 0.35 * texture2D(" + s + ", " + u + ", " + l + " + 1.0).rgb + 0.25 * texture2D(" + s + ", " + u + ", " + l + " + 2.0).rgb)";
		});
		static const char* ch[3] = {".r", ".g", ".b"};
		return "(" + b.in(this, src) + " + " + g + ch[o] + ")";
	}
};

struct GlowWidget : TheiaWidget {
	GlowWidget(Glow* module) {
		begin(module, 8, "GLOW", ACC_SPACE);
		smallKnob(col(0, 3), 26.f, Glow::AMOUNT_PARAM, "AMOUNT");
		smallKnob(col(1, 3), 26.f, Glow::SIZE_PARAM, "SPREAD");
		smallKnob(col(2, 3), 26.f, Glow::THRESH_PARAM, "ABOVE");
		in(col(0, 3), 42.f, Glow::AMOUNT_INPUT, "");
		in(col(1, 3), 42.f, Glow::SIZE_INPUT, "");
		in(col(2, 3), 42.f, Glow::THRESH_INPUT, "");
		divider(56.f);
		rgbRows<Glow>(this, 72.f, 98.f);
	}
};

Model* modelGlow = createModel<Glow, GlowWidget>("Glow");

// ---------------------------------------------------------------- Tube (the look of a picture tube)

struct Tube : TheiaModule {
	enum ParamId { CURVE_PARAM, LINES_PARAM, MASK_PARAM, BLEED_PARAM, VIGNETTE_PARAM, COUNT_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, CURVE_INPUT, LINES_INPUT, MASK_INPUT, BLEED_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Tube() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(CURVE_PARAM, 0.f, 1.f, 0.3f, "Curve of the glass");
		configParam(LINES_PARAM, 0.f, 1.f, 0.5f, "Scan lines");
		configParam(MASK_PARAM, 0.f, 1.f, 0.3f, "Stripes of red, green and blue phosphor");
		configParam(BLEED_PARAM, 0.f, 1.f, 0.25f, "Colours smearing sideways");
		configParam(VIGNETTE_PARAM, 0.f, 1.f, 0.3f, "Darker corners");
		configParam(COUNT_PARAM, 0.f, 1.f, 0.55f, "Number of scan lines", " lines", 6.f, 90.f);
		configInput(CURVE_INPUT, "Curve");
		configInput(LINES_INPUT, "Scan lines");
		configInput(MASK_INPUT, "Phosphor stripes");
		configInput(BLEED_INPUT, "Smear");
		rgbJacks(this);
		initTaps();
	}

	float pixelScale = 1.f;
	void frame(const FrameInfo& fi) override {
		pixelScale = fi.pixelScale;
	}

	std::string emit(Builder& b, int o) override {
		o = clamp(o, 0, 2);
		int src = rgbSource(b, this, R_INPUT, o);
		if (src < 0)
			return "0.0";
		std::string f = b.func(this, src, 3);
		auto amount = [&](int par, int in) { return "clamp(" + b.par(this, par) + " + " + b.in(this, in) + ", 0.0, 1.0)"; };
		// where on the flat picture this point of the curved glass looks
		std::string q = b.shared(this, "q", "vec2", [&]() {
			std::string c = b.tmp("2.0 * p - 1.0", "vec2");
			return "0.5 + 0.5 * " + c + " * (1.0 + 0.18 * " + amount(CURVE_PARAM, CURVE_INPUT) + " * " + c + ".yx * " + c + ".yx)";
		});
		// everything that only dims the picture, for the three colours
		std::string dim = b.shared(this, "dim", "vec3", [&]() {
			std::string lines = b.tmp(amount(LINES_PARAM, LINES_INPUT)), mask = b.tmp(amount(MASK_PARAM, MASK_INPUT));
			std::string e = b.tmp("2.0 / uRes", "vec2");
			std::string in = b.tmp("smoothstep(0.0, " + e + ".x, " + q + ".x) * smoothstep(0.0, " + e + ".x, 1.0 - " + q + ".x) * smoothstep(0.0, " + e + ".y, " + q + ".y) * smoothstep(0.0, " + e + ".y, 1.0 - " + q + ".y)");
			std::string scan = b.tmp("(1.0 - 0.8 * " + lines + " * (0.5 - 0.5 * cos(6.2831853 * " + q + ".y * 90.0 * pow(6.0, " + b.par(this, COUNT_PARAM) + ")))) * (1.0 + 0.4 * " + lines + ")");
			std::string k = b.tmp("mod(floor(p.x * uRes.x / max(" + b.uni([this]() { return pixelScale; }) + ", 1.0)), 3.0)");
			std::string c = b.tmp("2.0 * p - 1.0", "vec2");
			return in + " * " + scan + " * (1.0 - 0.3 * " + b.par(this, VIGNETTE_PARAM) + " * dot(" + c + ", " + c + ")) / (1.0 - 0.5 * " + mask + ") * (1.0 - " + mask + " * (1.0 - vec3(step(" + k + ", 0.5), step(abs(" + k + " - 1.0), 0.5), step(1.5, " + k + "))))";
		});
		// red leans left and blue right, and each is smeared over its neighbours
		std::string dx = b.shared(this, "dx", "float", [&]() { return "0.006 * " + amount(BLEED_PARAM, BLEED_INPUT); });
		std::string at = "(" + q + " + vec2(" + string::f("%d.0", o - 1) + " * " + dx + ", 0.0))";
		static const char* ch[3] = {".r", ".g", ".b"};
		return "(0.5 * " + f + at + " + 0.25 * " + f + "(" + at + " - vec2(" + dx + ", 0.0)) + 0.25 * " + f + "(" + at + " + vec2(" + dx + ", 0.0))) * " + dim + ch[o];
	}
};

struct TubeWidget : TheiaWidget {
	TubeWidget(Tube* module) {
		begin(module, 10, "TUBE", ACC_COL);
		smallKnob(col(0, 4), 26.f, Tube::CURVE_PARAM, "CURVE");
		smallKnob(col(1, 4), 26.f, Tube::LINES_PARAM, "LINES");
		smallKnob(col(2, 4), 26.f, Tube::MASK_PARAM, "MASK");
		smallKnob(col(3, 4), 26.f, Tube::BLEED_PARAM, "SMEAR");
		in(col(0, 4), 42.f, Tube::CURVE_INPUT, "");
		in(col(1, 4), 42.f, Tube::LINES_INPUT, "");
		in(col(2, 4), 42.f, Tube::MASK_INPUT, "");
		in(col(3, 4), 42.f, Tube::BLEED_INPUT, "");
		smallKnob(col(0, 2), 61.f, Tube::COUNT_PARAM, "LINE COUNT");
		smallKnob(col(1, 2), 61.f, Tube::VIGNETTE_PARAM, "CORNERS");
		divider(71.f);
		rgbRows<Tube>(this, 84.f, 104.f);
	}
};

Model* modelTube = createModel<Tube, TubeWidget>("Tube");

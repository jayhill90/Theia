#include "Theia.hpp"
#include "Widgets.hpp"

using namespace theia;

#define THEIA_ENUMS_END LIGHTS_LEN = 0

// ---------------------------------------------------------------- Wipe (moves between two pictures behind a shape)

struct Wipe : TheiaModule {
	enum ParamId { SHAPE_PARAM, POS_PARAM, REPEAT_PARAM, X_PARAM, Y_PARAM, SOFT_PARAM, BORDER_PARAM, HUE_PARAM, INVERT_PARAM, GO_PARAM, TIME_PARAM, PARAMS_LEN };
	enum InputId { AR_INPUT, AG_INPUT, AB_INPUT, BR_INPUT, BG_INPUT, BB_INPUT, SHAPE_INPUT, POS_INPUT, REPEAT_INPUT, X_INPUT, Y_INPUT, SOFT_INPUT, BORDER_INPUT, HUE_INPUT, GO_INPUT, OWN_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, KEY_OUTPUT, BORDER_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };
	static const int SHAPES = 16;

	dsp::SchmittTrigger goTrigger;
	std::atomic<bool> toB{false};
	// UI thread: how far the GO button has carried the wipe
	float travel = 0.f;
	int64_t last = -1;

	static const char* shapeName(int s) {
		static const char* names[SHAPES] = {"Left to right", "Top to bottom", "Diagonal", "Doors", "Letterbox", "Box", "Diamond", "Circle",
			"Clock", "Fan", "Blinds", "Vertical blinds", "Checkerboard", "Star", "Spiral", "Random blocks"};
		return names[clamp(s, 0, SHAPES - 1)];
	}
	int shape() {
		return clamp((int) std::round(params[SHAPE_PARAM].getValue() + 0.2f * (SHAPES - 1) * cvVoltage(SHAPE_INPUT)), 0, SHAPES - 1);
	}

	Wipe() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		std::vector<std::string> names;
		for (int i = 0; i < SHAPES; i++)
			names.push_back(shapeName(i));
		configSwitch(SHAPE_PARAM, 0.f, SHAPES - 1, 7.f, "Shape", names);
		configParam(POS_PARAM, 0.f, 1.f, 0.5f, "Wipe from A to B", "%", 0.f, 100.f);
		configParam(REPEAT_PARAM, 1.f, 8.f, 1.f, "Copies of the shape across and down");
		getParamQuantity(REPEAT_PARAM)->snapEnabled = true;
		configParam(X_PARAM, -1.f, 1.f, 0.f, "Horizontal centre");
		configParam(Y_PARAM, -1.f, 1.f, 0.f, "Vertical centre");
		configParam(SOFT_PARAM, 0.f, 1.f, 0.f, "Edge softness", "%", 0.f, 100.f);
		configParam(BORDER_PARAM, 0.f, 1.f, 0.f, "Border width", "%", 0.f, 100.f);
		configParam(HUE_PARAM, 0.f, 1.f, 0.f, "Border colour (fully left: white)");
		configSwitch(INVERT_PARAM, 0.f, 1.f, 0.f, "Direction", {"Normal (B appears from the inside)", "Reversed (B closes in from the outside)"});
		configButton(GO_PARAM, "Go: wipe to the other picture");
		configParam(TIME_PARAM, 0.f, 1.f, 0.5f, "Time for GO (up to 4 s)");
		static const char* c[3] = {"red", "green", "blue"};
		for (int i = 0; i < 3; i++) {
			configInput(AR_INPUT + i, string::f("Picture A %s%s", c[i], i ? "" : " (alone: monochrome)"));
			configInput(BR_INPUT + i, string::f("Picture B %s%s", c[i], i ? "" : " (alone: monochrome)"));
			configOutput(R_OUTPUT + i, i == 0 ? "Red" : i == 1 ? "Green" : "Blue");
			configBypass(AR_INPUT + i, R_OUTPUT + i);
		}
		configInput(SHAPE_INPUT, "Shape (CV, 5 V spans all sixteen)");
		configInput(POS_INPUT, "Wipe");
		configInput(REPEAT_INPUT, "Copies (CV, 5 V adds eight)");
		configInput(X_INPUT, "Horizontal centre");
		configInput(Y_INPUT, "Vertical centre");
		configInput(SOFT_INPUT, "Edge softness");
		configInput(BORDER_INPUT, "Border width");
		configInput(HUE_INPUT, "Border colour");
		configInput(GO_INPUT, "Go (trigger)");
		configInput(OWN_INPUT, "Your own wipe shape (replaces the built-in ones: dark parts change first)");
		configOutput(KEY_OUTPUT, "Key (white where B shows)");
		configOutput(BORDER_OUTPUT, "Border (white on the border)");
		rgbIn(AR_INPUT, AG_INPUT, AB_INPUT);
		rgbIn(BR_INPUT, BG_INPUT, BB_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	void process(const ProcessArgs& args) override {
		TheiaModule::process(args);
		if (goTrigger.process(std::max(cvVoltage(GO_INPUT), 10.f * params[GO_PARAM].getValue()), 0.1f, 1.f))
			toB = !toB;
	}

	void frame(const FrameInfo& fi) override {
		float goal = toB ? 1.f : 0.f;
		float t = params[TIME_PARAM].getValue();
		float secs = 4.f * t * t;
		if (last < 0 || secs < 0.001f)
			travel = goal;
		else if (fi.frame > last) {
			float step = float(fi.frame - last) / (float) fi.fps / secs;
			travel += clamp(goal - travel, -step, step);
		}
		last = fi.frame;
	}

	/** The wipe position from the knob, turned around by GO. */
	float position() {
		float k = params[POS_PARAM].getValue();
		return k + travel - 2.f * k * travel;
	}

	std::string sum(Builder& b, int param, int input) {
		return "(" + b.par(this, param) + " + " + b.in(this, input) + ")";
	}

	/** vec2: how much of B shows, and how much of B plus the border. */
	std::string keys(Builder& b) {
		return b.shared(this, "k", "vec2", [&]() {
			std::string s;
			if (b.isConnected(this, OWN_INPUT))
				s = b.tmp("clamp(" + b.in(this, OWN_INPUT) + ", 0.0, 1.0)");
			else {
				std::string n = string::f("wipe%d", b.counter++);
				// every shape gives 0 where the wipe starts and 1 where it ends
				b.funcDecl += "float " + n + "(vec2 p, float k, float n, vec2 c) {\n"
					"  float A = uRes.x / uRes.y;\n  vec2 q = fract(p * n);\n  vec2 cell = floor(p * n);\n  vec2 d = q - c;\n  vec2 far = max(c, 1.0 - c);\n"
					"  if (k < 0.5) return q.x;\n"
					"  if (k < 1.5) return q.y;\n"
					"  if (k < 2.5) return 0.5 * (q.x + q.y);\n"
					"  if (k < 3.5) return abs(d.x) / far.x;\n"
					"  if (k < 4.5) return abs(d.y) / far.y;\n"
					"  if (k < 5.5) return max(abs(d.x) / far.x, abs(d.y) / far.y);\n"
					"  if (k < 6.5) return (A * abs(d.x) + abs(d.y)) / (A * far.x + far.y);\n"
					"  d.x *= A;\n  far.x *= A;\n  float r = length(d) / length(far);\n"
					"  if (k < 7.5) return r;\n"
					"  float a = fract(atan(d.x, -d.y) / 6.2831853);\n"
					"  if (k < 8.5) return a;\n"
					"  if (k < 9.5) return abs(fract(a + 0.5) - 0.5) * 2.0;\n"
					"  if (k < 10.5) return fract(p.y * n * 6.0);\n"
					"  if (k < 11.5) return fract(p.x * n * 8.0);\n"
					"  if (k < 12.5) { vec2 w = p * n * vec2(8.0, 4.5); return 0.5 * (fract(w.x) + mod(floor(w.x) + floor(w.y), 2.0)); }\n"
					"  if (k < 13.5) { float e = abs(mod(a * 6.2831853 + 0.6283185, 1.2566371) - 0.6283185); return r * (cos(e) + 2.403 * sin(e)) / 2.222; }\n"
					"  if (k < 14.5) return fract(a + 3.0 * r);\n"
					"  vec2 w = floor(p * n * vec2(16.0, 9.0));\n  return fract(sin(dot(w, vec2(12.9898, 78.233))) * 43758.5453);\n}\n";
				std::string k = b.uni([this]() { return (float) shape(); });
				std::string reps = b.uni([this]() { return (float) clamp((int) std::round(params[REPEAT_PARAM].getValue() + 1.6f * cvVoltage(REPEAT_INPUT)), 1, 16); });
				s = b.tmp(n + "(p, " + k + ", " + reps + ", clamp(0.5 + 0.5 * vec2(" + sum(b, X_PARAM, X_INPUT) + ", " + sum(b, Y_PARAM, Y_INPUT) + "), 0.0, 1.0))");
			}
			std::string inv = b.par(this, INVERT_PARAM);
			std::string w = b.tmp("0.5 * clamp(" + sum(b, SOFT_PARAM, SOFT_INPUT) + ", 0.0, 1.0) * clamp(" + sum(b, SOFT_PARAM, SOFT_INPUT) + ", 0.0, 1.0) + clamp(0.75 * fwidth(" + s + "), 0.0003, 0.008)");
			std::string bw = b.tmp("0.3 * clamp(" + sum(b, BORDER_PARAM, BORDER_INPUT) + ", 0.0, 1.0)");
			std::string pos = b.tmp("clamp(" + b.uni([this]() { return position(); }) + " + " + b.in(this, POS_INPUT) + ", 0.0, 1.0)");
			std::string x = b.tmp("mix(" + s + ", 1.0 - " + s + ", " + inv + ")");
			// the edge runs from just before 0 to just past 1, so that both ends show one picture alone
			std::string e = b.tmp("mix(-" + w + " - " + bw + ", 1.0 + " + w + ", " + pos + ")");
			return "1.0 - smoothstep(vec2(" + e + " - " + w + ", " + e + " + " + bw + " - " + w + "), vec2(" + e + " + " + w + ", " + e + " + " + bw + " + " + w + "), vec2(" + x + "))";
		});
	}

	std::string emit(Builder& b, int o) override {
		std::string k = keys(b);
		if (o == KEY_OUTPUT)
			return k + ".x";
		if (o == BORDER_OUTPUT)
			return "clamp(" + k + ".y - " + k + ".x, 0.0, 1.0)";
		int c = clamp(o, 0, 2);
		auto pic = [&](int base) {
			int src = rgbSource(b, this, base, c);
			return src < 0 ? std::string("0.0") : b.in(this, src);
		};
		std::string line = b.shared(this, "line", "vec3", [&]() {
			std::string h = b.tmp("clamp(" + sum(b, HUE_PARAM, HUE_INPUT) + ", 0.0, 1.0)");
			return "hsv2rgb(vec3((" + h + " - 0.05) / 0.95, step(0.05, " + h + "), 1.0))";
		});
		static const char* ch[3] = {".r", ".g", ".b"};
		return "mix(mix(" + pic(AR_INPUT) + ", " + line + ch[c] + ", " + k + ".y), " + pic(BR_INPUT) + ", " + k + ".x)";
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "toB", json_boolean(toB));
		return rootJ;
	}
	void dataFromJson(json_t* rootJ) override {
		if (json_t* j = json_object_get(rootJ, "toB"))
			toB = json_boolean_value(j);
	}
};

struct WipeWidget : TheiaWidget {
	WipeWidget(Wipe* module) {
		begin(module, 14, "WIPE", ACC_PROC);
		TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(2.5f, 12.f)));
		d->box.size = mm2px(Vec(W - 5.f, 6.f));
		d->color = ACC_PROC;
		d->text = [module]() {
			if (module && module->inputs[Wipe::OWN_INPUT].isConnected())
				return std::string("Your own shape");
			return std::string(Wipe::shapeName(module ? module->shape() : 7));
		};
		addChild(d);
		static const char* top[5] = {"SHAPE", "WIPE", "REPEAT", "X", "Y"};
		static const char* low[3] = {"SOFT", "BORDER", "COLOR"};
		for (int i = 0; i < 5; i++) {
			smallKnob(colM(i, 5), 29.f, Wipe::SHAPE_PARAM + i, top[i]);
			in(colM(i, 5), 40.f, Wipe::SHAPE_INPUT + i, "");
		}
		for (int i = 0; i < 3; i++) {
			smallKnob(colM(i, 5), 55.f, Wipe::SOFT_PARAM + i, low[i]);
			in(colM(i, 5), 66.f, Wipe::SOFT_INPUT + i, "");
		}
		addParam(createParamCentered<VCVButton>(mm2px(Vec(colM(3, 5), 55.f)), module, Wipe::GO_PARAM));
		label(colM(3, 5), 55.f - LABEL_DY, "GO");
		in(colM(3, 5), 66.f, Wipe::GO_INPUT, "");
		smallKnob(colM(4, 5), 55.f, Wipe::TIME_PARAM, "TIME");
		sw2(colM(4, 5), 68.5f, Wipe::INVERT_PARAM, "REV");
		divider(75.f);
		static const char* ins[7] = {"A R", "G", "B", "B R", "G", "B", "SHAPE"};
		static const int inId[7] = {Wipe::AR_INPUT, Wipe::AG_INPUT, Wipe::AB_INPUT, Wipe::BR_INPUT, Wipe::BG_INPUT, Wipe::BB_INPUT, Wipe::OWN_INPUT};
		for (int i = 0; i < 7; i++)
			in(colM(i, 7, 1.f), 87.f, inId[i], ins[i]);
		static const char* outs[5] = {"R", "G", "B", "KEY", "BORDER"};
		for (int i = 0; i < 5; i++)
			out(colM(i, 5), 107.f, Wipe::R_OUTPUT + i, outs[i]);
	}
};

Model* modelWipe = createModel<Wipe, WipeWidget>("Wipe");

// ---------------------------------------------------------------- Layers (four coloured shapes stacked front to back)

struct Layers : TheiaModule {
	static const int N = 4;
	enum ParamId { ENUMS(HUE_PARAM, N), ENUMS(SAT_PARAM, N), ENUMS(LEVEL_PARAM, N), ADD_PARAM, PARAMS_LEN };
	enum InputId { ENUMS(KEY_INPUT, N), ENUMS(LEVEL_INPUT, N), HUE_INPUT, R_INPUT, G_INPUT, B_INPUT, INPUTS_LEN };
	enum OutputId { ENUMS(KEY_OUTPUT, N), R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Layers() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		static const float hues[N] = {0.13f, 0.93f, 0.5f, 0.66f};
		for (int i = 0; i < N; i++) {
			std::string l = string::f("Layer %d ", i + 1);
			configParam(HUE_PARAM + i, 0.f, 1.f, hues[i], l + "hue", "°", 0.f, 360.f);
			configParam(SAT_PARAM + i, 0.f, 1.f, 0.85f, l + "saturation", "%", 0.f, 100.f);
			configParam(LEVEL_PARAM + i, 0.f, 1.f, 1.f, l + "brightness", "%", 0.f, 100.f);
			configInput(KEY_INPUT + i, l + (i == 0 ? "shape (in front)" : i == N - 1 ? "shape (at the back)" : "shape"));
			configInput(LEVEL_INPUT + i, l + "shade (a picture or CV that multiplies the brightness)");
			configOutput(KEY_OUTPUT + i, l + "visible part");
		}
		configSwitch(ADD_PARAM, 0.f, 1.f, 0.f, "Layers", {"Cover the ones behind", "Add like light"});
		configInput(HUE_INPUT, "Hue of all layers (5 V = full turn)");
		configInput(R_INPUT, "Background red (alone: monochrome)");
		configInput(G_INPUT, "Background green");
		configInput(B_INPUT, "Background blue");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		for (int i = 0; i < 3; i++)
			configBypass(R_INPUT + i, R_OUTPUT + i);
		rgbIn(R_INPUT, G_INPUT, B_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	std::string key(Builder& b, int i) {
		return b.shared(this, string::f("k%d", i), "float", [&]() { return "clamp(" + b.in(this, KEY_INPUT + i) + ", 0.0, 1.0)"; });
	}

	/** The part of layer i that shows: its shape, less whatever lies in front when layers cover each other. */
	std::string visible(Builder& b, int i) {
		return b.shared(this, string::f("s%d", i), "float", [&]() {
			std::string s = key(b, i);
			for (int j = 0; j < i; j++)
				if (b.isConnected(this, KEY_INPUT + j))
					s += " * max(1.0 - " + key(b, j) + ", " + b.par(this, ADD_PARAM) + ")";
			return s;
		});
	}

	std::string emit(Builder& b, int o) override {
		if (o < KEY_OUTPUT + N)
			return visible(b, o);
		std::string c = b.shared(this, "c", "vec3", [&]() {
			std::string bg[3], rest = "1.0", s;
			for (int k = 0; k < 3; k++) {
				int src = rgbSource(b, this, R_INPUT, k);
				bg[k] = src < 0 ? std::string("0.0") : b.in(this, src);
			}
			for (int i = 0; i < N; i++) {
				if (!b.isConnected(this, KEY_INPUT + i))
					continue;
				std::string lv = b.par(this, LEVEL_PARAM + i);
				if (b.isConnected(this, LEVEL_INPUT + i))
					lv += " * clamp(" + b.in(this, LEVEL_INPUT + i) + ", 0.0, 1.0)";
				s += " + " + visible(b, i) + " * hsv2rgb(vec3(fract(" + b.par(this, HUE_PARAM + i) + " + " + b.in(this, HUE_INPUT) + "), " + b.par(this, SAT_PARAM + i) + ", " + lv + "))";
				rest += " * max(1.0 - " + key(b, i) + ", " + b.par(this, ADD_PARAM) + ")";
			}
			return "clamp(vec3(" + bg[0] + ", " + bg[1] + ", " + bg[2] + ") * " + rest + s + ", 0.0, 1.0)";
		});
		static const char* ch[3] = {".r", ".g", ".b"};
		return c + ch[clamp(o - R_OUTPUT, 0, 2)];
	}
};

struct LayersWidget : TheiaWidget {
	LayersWidget(Layers* module) {
		begin(module, 14, "LAYERS", ACC_PROC);
		for (int i = 0; i < Layers::N; i++) {
			float y = 23.f + 18.5f * i;
			in(colM(0, 6), y, Layers::KEY_INPUT + i, string::f("%d%s", i + 1, i == 0 ? " FRONT" : i == 3 ? " BACK" : ""));
			smallKnob(colM(1, 6), y, Layers::HUE_PARAM + i, "HUE");
			smallKnob(colM(2, 6), y, Layers::SAT_PARAM + i, "SAT");
			smallKnob(colM(3, 6), y, Layers::LEVEL_PARAM + i, "LEVEL");
			in(colM(4, 6), y, Layers::LEVEL_INPUT + i, "SHADE");
			out(colM(5, 6), y, Layers::KEY_OUTPUT + i, "KEY");
		}
		divider(87.f);
		in(colM(0, 7, 1.f), 107.f, Layers::R_INPUT, "BACK R");
		in(colM(1, 7, 1.f), 107.f, Layers::G_INPUT, "G");
		in(colM(2, 7, 1.f), 107.f, Layers::B_INPUT, "B");
		in(colM(3, 7, 1.f), 95.5f, Layers::HUE_INPUT, "HUES");
		sw2(colM(3, 7, 1.f), 109.f, Layers::ADD_PARAM, "ADD");
		out(colM(4, 7, 1.f), 107.f, Layers::R_OUTPUT, "R");
		out(colM(5, 7, 1.f), 107.f, Layers::G_OUTPUT, "G");
		out(colM(6, 7, 1.f), 107.f, Layers::B_OUTPUT, "B");
	}
};

Model* modelLayers = createModel<Layers, LayersWidget>("Layers");

#include "Theia.hpp"
#include "Widgets.hpp"

using namespace theia;

#define THEIA_ENUMS_END LIGHTS_LEN = 0
static const std::string ASPECT = "(uRes.x / uRes.y)";

// ---------------------------------------------------------------- Polar (angle and radius ramps)

struct Polar : TheiaModule {
	enum ParamId { X_PARAM, Y_PARAM, SPIN_PARAM, PETALS_PARAM, PARAMS_LEN };
	enum InputId { X_INPUT, Y_INPUT, SPIN_INPUT, INPUTS_LEN };
	enum OutputId { ANGLE_OUTPUT, RADIUS_OUTPUT, ANGLETRI_OUTPUT, RADIUSINV_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Polar() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(X_PARAM, -1.f, 1.f, 0.f, "Centre X");
		configParam(Y_PARAM, -1.f, 1.f, 0.f, "Centre Y");
		configParam(SPIN_PARAM, 0.f, 1.f, 0.f, "Angle offset");
		configParam(PETALS_PARAM, 1.f, 12.f, 1.f, "Repeats around the circle");
		getParamQuantity(PETALS_PARAM)->snapEnabled = true;
		configInput(X_INPUT, "Centre X");
		configInput(Y_INPUT, "Centre Y");
		configInput(SPIN_INPUT, "Angle offset (5 V = full turn)");
		configOutput(ANGLE_OUTPUT, "Angle ramp");
		configOutput(RADIUS_OUTPUT, "Radius ramp");
		configOutput(ANGLETRI_OUTPUT, "Angle triangle");
		configOutput(RADIUSINV_OUTPUT, "Inverted radius (cone)");
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string q = b.shared(this, "q", "vec2", [&]() {
			return "(p - 0.5 - 0.5 * vec2(" + b.par(this, X_PARAM) + " + " + b.in(this, X_INPUT) + ", " + b.par(this, Y_PARAM) + " + " + b.in(this, Y_INPUT) + ")) * vec2(" + ASPECT + ", 1.0)";
		});
		if (o == RADIUS_OUTPUT)
			return "2.0 * length(" + q + ")";
		if (o == RADIUSINV_OUTPUT)
			return "1.0 - 2.0 * length(" + q + ")";
		std::string a = b.shared(this, "a", "float", [&]() {
			return "fract(atan(" + q + ".y, " + q + ".x) * 0.15915494 * " + b.par(this, PETALS_PARAM) + " + " + b.par(this, SPIN_PARAM) + " + " + b.in(this, SPIN_INPUT) + ")";
		});
		return o == ANGLE_OUTPUT ? a : "1.0 - abs(2.0 * " + a + " - 1.0)";
	}
};

struct PolarWidget : TheiaWidget {
	PolarWidget(Polar* module) {
		begin(module, 8, "POLAR", ACC_GEN);
		smallKnob(col(0, 3), 26.f, Polar::X_PARAM, "X");
		smallKnob(col(1, 3), 26.f, Polar::Y_PARAM, "Y");
		smallKnob(col(2, 3), 26.f, Polar::SPIN_PARAM, "SPIN");
		in(col(0, 3), 42.f, Polar::X_INPUT, "");
		in(col(1, 3), 42.f, Polar::Y_INPUT, "");
		in(col(2, 3), 42.f, Polar::SPIN_INPUT, "");
		knob(col(0, 1), 62.f, Polar::PETALS_PARAM, "REPEATS");
		divider(72.f);
		out(col(0, 2), 86.f, Polar::ANGLE_OUTPUT, "ANGLE");
		out(col(1, 2), 86.f, Polar::RADIUS_OUTPUT, "RADIUS");
		out(col(0, 2), 104.f, Polar::ANGLETRI_OUTPUT, "ANG TRI");
		out(col(1, 2), 104.f, Polar::RADIUSINV_OUTPUT, "CONE");
	}
};

Model* modelPolar = createModel<Polar, PolarWidget>("Polar");

// ---------------------------------------------------------------- Shapes (shape generator)

struct Shapes : TheiaModule {
	enum ParamId { X_PARAM, Y_PARAM, SIZE_PARAM, ASPECT_PARAM, SHAPE_PARAM, SOFT_PARAM, PARAMS_LEN };
	enum InputId { H_INPUT, V_INPUT, X_INPUT, Y_INPUT, SIZE_INPUT, INPUTS_LEN };
	enum OutputId { SHAPE_OUTPUT, INV_OUTPUT, GRAD_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Shapes() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(X_PARAM, -1.f, 1.f, 0.f, "X position");
		configParam(Y_PARAM, -1.f, 1.f, 0.f, "Y position");
		configParam(SIZE_PARAM, 0.f, 1.5f, 0.5f, "Size");
		configParam(ASPECT_PARAM, -2.f, 2.f, 0.f, "Tall < > wide");
		configParam(SHAPE_PARAM, 0.f, 1.f, 0.5f, "Diamond < circle > square");
		configParam(SOFT_PARAM, 0.f, 1.f, 0.f, "Edge softness");
		configInput(H_INPUT, "Horizontal ramp (optional, replaces the built-in one)");
		configInput(V_INPUT, "Vertical ramp (optional, replaces the built-in one)");
		configInput(X_INPUT, "X position");
		configInput(Y_INPUT, "Y position");
		configInput(SIZE_INPUT, "Size");
		configOutput(SHAPE_OUTPUT, "Shape");
		configOutput(INV_OUTPUT, "Inverted shape");
		configOutput(GRAD_OUTPUT, "Gradient (bright at the centre)");
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string d = b.shared(this, "d", "float", [&]() {
			std::string h = b.in(this, H_INPUT, "p.x"), v = b.in(this, V_INPUT, "p.y");
			std::string q = b.tmp("abs((vec2(" + h + ", " + v + ") - 0.5 - 0.5 * vec2(" + b.par(this, X_PARAM) + " + " + b.in(this, X_INPUT) + ", " + b.par(this, Y_PARAM) + " + " + b.in(this, Y_INPUT) + ")) * vec2(" + ASPECT + " * exp2(-" + b.par(this, ASPECT_PARAM) + "), exp2(" + b.par(this, ASPECT_PARAM) + ")))", "vec2");
			std::string e = b.tmp("exp2(4.0 * " + b.par(this, SHAPE_PARAM) + " * " + b.par(this, SHAPE_PARAM) + ")");
			return "pow(pow(" + q + ".x + 0.000001, " + e + ") + pow(" + q + ".y + 0.000001, " + e + "), 1.0 / " + e + ")";
		});
		std::string r = b.shared(this, "r", "float", [&]() {
			return "max(0.5 * (" + b.par(this, SIZE_PARAM) + " + " + b.in(this, SIZE_INPUT) + "), 0.0001)";
		});
		if (o == GRAD_OUTPUT)
			return "clamp(1.0 - " + d + " / " + r + ", 0.0, 1.0)";
		std::string s = b.shared(this, "s", "float", [&]() {
			std::string w = "(" + r + " * 0.5 * " + b.par(this, SOFT_PARAM) + " + 0.0008)";
			return "1.0 - smoothstep(" + r + " - " + w + ", " + r + " + " + w + ", " + d + ")";
		});
		return o == SHAPE_OUTPUT ? s : "1.0 - " + s;
	}
};

struct ShapesWidget : TheiaWidget {
	ShapesWidget(Shapes* module) {
		begin(module, 10, "SHAPES", ACC_GEN);
		smallKnob(col(0, 3), 25.f, Shapes::X_PARAM, "X");
		smallKnob(col(1, 3), 25.f, Shapes::Y_PARAM, "Y");
		smallKnob(col(2, 3), 25.f, Shapes::SIZE_PARAM, "SIZE");
		in(col(0, 3), 40.f, Shapes::X_INPUT, "");
		in(col(1, 3), 40.f, Shapes::Y_INPUT, "");
		in(col(2, 3), 40.f, Shapes::SIZE_INPUT, "");
		smallKnob(col(0, 3), 58.f, Shapes::SHAPE_PARAM, "SHAPE");
		smallKnob(col(1, 3), 58.f, Shapes::ASPECT_PARAM, "ASPECT");
		smallKnob(col(2, 3), 58.f, Shapes::SOFT_PARAM, "SOFT");
		in(col(0, 2), 76.f, Shapes::H_INPUT, "H IN");
		in(col(1, 2), 76.f, Shapes::V_INPUT, "V IN");
		divider(85.f);
		out(col(0, 3), 101.f, Shapes::SHAPE_OUTPUT, "SHAPE");
		out(col(1, 3), 101.f, Shapes::INV_OUTPUT, "INV");
		out(col(2, 3), 101.f, Shapes::GRAD_OUTPUT, "GRAD");
	}
};

Model* modelShapes = createModel<Shapes, ShapesWidget>("Shapes");

// ---------------------------------------------------------------- Drift (ramps that scroll at a set speed)

struct Drift : TheiaModule {
	enum ParamId { HSPEED_PARAM, VSPEED_PARAM, RESET_PARAM, PARAMS_LEN };
	enum InputId { HSPEED_INPUT, VSPEED_INPUT, INPUTS_LEN };
	enum OutputId { H_OUTPUT, V_OUTPUT, HTRI_OUTPUT, VTRI_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	double offX = 0.0, offY = 0.0;
	int64_t last = -1;
	float ux = 0.f, uy = 0.f;

	Drift() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(HSPEED_PARAM, -1.f, 1.f, 0.2f, "Horizontal speed");
		configParam(VSPEED_PARAM, -1.f, 1.f, 0.f, "Vertical speed");
		configButton(RESET_PARAM, "Reset position");
		configInput(HSPEED_INPUT, "Horizontal speed (CV)");
		configInput(VSPEED_INPUT, "Vertical speed (CV)");
		configOutput(H_OUTPUT, "Scrolling horizontal ramp");
		configOutput(V_OUTPUT, "Scrolling vertical ramp");
		configOutput(HTRI_OUTPUT, "Scrolling horizontal triangle");
		configOutput(VTRI_OUTPUT, "Scrolling vertical triangle");
		initTaps();
	}

	static double speed(float k) {
		// screens per second, fine control near zero
		return 4.0 * k * k * k;
	}

	void frame(const FrameInfo& fi) override {
		if (last >= 0 && fi.frame != last) {
			double dt = double(fi.frame - last) / fi.fps;
			offX += dt * speed(clamp(params[HSPEED_PARAM].getValue() + 0.2f * cvVoltage(HSPEED_INPUT), -1.5f, 1.5f));
			offY += dt * speed(clamp(params[VSPEED_PARAM].getValue() + 0.2f * cvVoltage(VSPEED_INPUT), -1.5f, 1.5f));
			offX -= std::floor(offX);
			offY -= std::floor(offY);
		}
		last = fi.frame;
		if (params[RESET_PARAM].getValue() > 0.5f)
			offX = offY = 0.0;
		ux = (float) offX;
		uy = (float) offY;
	}

	std::string emit(Builder& b, int o) override {
		bool horiz = (o == H_OUTPUT || o == HTRI_OUTPUT);
		std::string r;
		if (horiz)
			r = b.shared(this, "h", "float", [&]() { return "fract(p.x - " + b.uni([this]() { return ux; }) + ")"; });
		else
			r = b.shared(this, "v", "float", [&]() { return "fract(p.y - " + b.uni([this]() { return uy; }) + ")"; });
		return (o == H_OUTPUT || o == V_OUTPUT) ? r : "1.0 - abs(2.0 * " + r + " - 1.0)";
	}
};

struct DriftWidget : TheiaWidget {
	DriftWidget(Drift* module) {
		begin(module, 8, "DRIFT", ACC_GEN);
		knob(col(0, 2), 27.f, Drift::HSPEED_PARAM, "H SPEED");
		knob(col(1, 2), 27.f, Drift::VSPEED_PARAM, "V SPEED");
		in(col(0, 2), 45.f, Drift::HSPEED_INPUT, "CV");
		in(col(1, 2), 45.f, Drift::VSPEED_INPUT, "CV");
		addParam(createParamCentered<VCVButton>(mm2px(Vec(col(0, 1), 62.f)), module, Drift::RESET_PARAM));
		label(col(0, 1), 55.5f, "RESET");
		divider(71.f);
		out(col(0, 2), 86.f, Drift::H_OUTPUT, "H");
		out(col(1, 2), 86.f, Drift::V_OUTPUT, "V");
		out(col(0, 2), 104.f, Drift::HTRI_OUTPUT, "H TRI");
		out(col(1, 2), 104.f, Drift::VTRI_OUTPUT, "V TRI");
	}
};

Model* modelDrift = createModel<Drift, DriftWidget>("Drift");

// ---------------------------------------------------------------- Rotate (position, zoom and rotation of a ramp pair)

struct Rotate : TheiaModule {
	enum ParamId { ANGLE_PARAM, ZOOM_PARAM, X_PARAM, Y_PARAM, WRAP_PARAM, PARAMS_LEN };
	enum InputId { H_INPUT, V_INPUT, ANGLE_INPUT, ZOOM_INPUT, INPUTS_LEN };
	enum OutputId { H_OUTPUT, V_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Rotate() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(ANGLE_PARAM, -180.f, 180.f, 0.f, "Rotation", " deg");
		configParam(ZOOM_PARAM, -3.f, 3.f, 0.f, "Zoom", "x", 2.f);
		configParam(X_PARAM, -1.f, 1.f, 0.f, "X shift");
		configParam(Y_PARAM, -1.f, 1.f, 0.f, "Y shift");
		configSwitch(WRAP_PARAM, 0.f, 1.f, 0.f, "Edges", {"Continue", "Wrap (tile)"});
		configInput(H_INPUT, "Horizontal ramp (optional, replaces the built-in one)");
		configInput(V_INPUT, "Vertical ramp (optional, replaces the built-in one)");
		configInput(ANGLE_INPUT, "Rotation (5 V = full turn)");
		configInput(ZOOM_INPUT, "Zoom");
		configOutput(H_OUTPUT, "Transformed horizontal ramp");
		configOutput(V_OUTPUT, "Transformed vertical ramp");
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string r = b.shared(this, "r", "vec2", [&]() {
			std::string h = b.in(this, H_INPUT, "p.x"), v = b.in(this, V_INPUT, "p.y");
			std::string ang = b.tmp("0.0174532925 * " + b.par(this, ANGLE_PARAM) + " + 6.2831853 * " + b.in(this, ANGLE_INPUT));
			std::string q = b.tmp("(vec2(" + h + ", " + v + ") - 0.5) * vec2(" + ASPECT + ", 1.0) / exp2(" + b.par(this, ZOOM_PARAM) + " + " + b.in(this, ZOOM_INPUT) + ")", "vec2");
			std::string t = b.tmp("vec2(" + q + ".x * cos(" + ang + ") - " + q + ".y * sin(" + ang + "), " + q + ".x * sin(" + ang + ") + " + q + ".y * cos(" + ang + ")) / vec2(" + ASPECT + ", 1.0) + 0.5 - 0.5 * vec2(" + b.par(this, X_PARAM) + ", " + b.par(this, Y_PARAM) + ")", "vec2");
			return "mix(" + t + ", fract(" + t + "), " + b.par(this, WRAP_PARAM) + ")";
		});
		return r + (o == H_OUTPUT ? ".x" : ".y");
	}
};

struct RotateWidget : TheiaWidget {
	RotateWidget(Rotate* module) {
		begin(module, 8, "ROTATE", ACC_SPACE);
		knob(col(0, 2), 27.f, Rotate::ANGLE_PARAM, "ANGLE");
		knob(col(1, 2), 27.f, Rotate::ZOOM_PARAM, "ZOOM");
		in(col(0, 2), 45.f, Rotate::ANGLE_INPUT, "CV");
		in(col(1, 2), 45.f, Rotate::ZOOM_INPUT, "CV");
		smallKnob(col(0, 3), 63.f, Rotate::X_PARAM, "X");
		smallKnob(col(1, 3), 63.f, Rotate::Y_PARAM, "Y");
		sw2(col(2, 3), 63.f, Rotate::WRAP_PARAM, "WRAP");
		in(col(0, 2), 82.f, Rotate::H_INPUT, "H IN");
		in(col(1, 2), 82.f, Rotate::V_INPUT, "V IN");
		divider(90.f);
		out(col(0, 2), 105.f, Rotate::H_OUTPUT, "H");
		out(col(1, 2), 105.f, Rotate::V_OUTPUT, "V");
	}
};

Model* modelRotate = createModel<Rotate, RotateWidget>("Rotate");

// ---------------------------------------------------------------- Edges (triple high-pass / edge extractor)

struct Edges : TheiaModule {
	enum ParamId { WIDTH_PARAM, GAIN_PARAM, MODE_PARAM, PARAMS_LEN };
	enum InputId { CV_INPUT, IN_INPUT, INPUTS_LEN = IN_INPUT + 3 };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN = OUT_OUTPUT + 3 };
	enum { THEIA_ENUMS_END };

	Edges() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(WIDTH_PARAM, 0.f, 1.f, 0.2f, "Filter width (cutoff)");
		configParam(GAIN_PARAM, 0.f, 8.f, 2.f, "Gain");
		configSwitch(MODE_PARAM, 0.f, 1.f, 1.f, "Mode", {"High-pass around mid grey", "Edges (rectified)"});
		configInput(CV_INPUT, "Width");
		for (int i = 0; i < 3; i++) {
			configInput(IN_INPUT + i, string::f("Signal %d", i + 1));
			configOutput(OUT_OUTPUT + i, string::f("Filtered %d", i + 1));
		}
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int i = clamp(o, 0, 2);
		if (!b.isConnected(this, IN_INPUT + i))
			return "0.0";
		std::string f = b.func(this, IN_INPUT + i);
		std::string d = b.shared(this, "d", "vec2", [&]() {
			std::string wd = b.tmp("clamp(" + b.par(this, WIDTH_PARAM) + " + " + b.in(this, CV_INPUT) + ", 0.0, 1.0)");
			return "vec2(1.0 / uRes.x + 0.04 * " + wd + " * " + wd + ", 0.0)";
		});
		std::string c = b.tmp(f + "(p)");
		std::string hp = b.tmp("(" + c + " - (0.4 * " + c + " + 0.24 * (" + f + "(p - " + d + ") + " + f + "(p + " + d + ")) + 0.06 * (" + f + "(p - 2.0 * " + d + ") + " + f + "(p + 2.0 * " + d + ")))) * " + b.par(this, GAIN_PARAM));
		return "mix(0.5 + " + hp + ", abs(" + hp + "), " + b.par(this, MODE_PARAM) + ")";
	}
};

struct EdgesWidget : TheiaWidget {
	EdgesWidget(Edges* module) {
		begin(module, 8, "EDGES", ACC_SPACE);
		knob(col(0, 2), 27.f, Edges::WIDTH_PARAM, "WIDTH");
		knob(col(1, 2), 27.f, Edges::GAIN_PARAM, "GAIN");
		in(col(0, 2), 46.f, Edges::CV_INPUT, "WIDTH CV");
		sw2(col(1, 2), 46.f, Edges::MODE_PARAM, "EDGE");
		label(col(1, 2), 52.f, "HPF", 6.f, COL_DIM);
		divider(56.f);
		for (int i = 0; i < 3; i++) {
			float y = 69.f + 18.f * i;
			in(col(0, 2), y, Edges::IN_INPUT + i, "IN");
			out(col(1, 2), y, Edges::OUT_OUTPUT + i, "OUT");
		}
	}
};

Model* modelEdges = createModel<Edges, EdgesWidget>("Edges");

// ---------------------------------------------------------------- Color (flat colour / three offsets)

struct Color : TheiaModule {
	enum ParamId { A_PARAM, B_PARAM, C_PARAM, MODE_PARAM, PARAMS_LEN };
	enum InputId { A_INPUT, B_INPUT, C_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Color() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(A_PARAM, 0.f, 1.f, 0.5f, "Red / hue");
		configParam(B_PARAM, 0.f, 1.f, 0.5f, "Green / saturation");
		configParam(C_PARAM, 0.f, 1.f, 0.5f, "Blue / brightness");
		configSwitch(MODE_PARAM, 0.f, 1.f, 0.f, "Knobs set", {"Red, green, blue", "Hue, saturation, brightness"});
		configInput(A_INPUT, "Red / hue");
		configInput(B_INPUT, "Green / saturation");
		configInput(C_INPUT, "Blue / brightness");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string c = b.shared(this, "c", "vec3", [&]() {
			std::string v = b.tmp("vec3(" + b.par(this, A_PARAM) + " + " + b.in(this, A_INPUT) + ", " + b.par(this, B_PARAM) + " + " + b.in(this, B_INPUT) + ", " + b.par(this, C_PARAM) + " + " + b.in(this, C_INPUT) + ")", "vec3");
			return "mix(" + v + ", hsv2rgb(" + v + "), " + b.par(this, MODE_PARAM) + ")";
		});
		static const char* ch[3] = {".r", ".g", ".b"};
		return c + ch[clamp(o, 0, 2)];
	}
};

struct ColorWidget : TheiaWidget {
	ColorWidget(Color* module) {
		begin(module, 8, "COLOR", ACC_COL);
		sw2(col(0, 1), 23.f, Color::MODE_PARAM, "HSB");
		label(col(0, 1), 29.f, "RGB", 6.f, COL_DIM);
		smallKnob(col(0, 3), 44.f, Color::A_PARAM, "R / H");
		smallKnob(col(1, 3), 44.f, Color::B_PARAM, "G / S");
		smallKnob(col(2, 3), 44.f, Color::C_PARAM, "B / B");
		in(col(0, 3), 60.f, Color::A_INPUT, "");
		in(col(1, 3), 60.f, Color::B_INPUT, "");
		in(col(2, 3), 60.f, Color::C_INPUT, "");
		divider(72.f);
		out(col(0, 3), 92.f, Color::R_OUTPUT, "R");
		out(col(1, 3), 92.f, Color::G_OUTPUT, "G");
		out(col(2, 3), 92.f, Color::B_OUTPUT, "B");
	}
};

Model* modelColor = createModel<Color, ColorWidget>("Color");

// ---------------------------------------------------------------- Keyer (luma / chroma / external key, RGB over RGB)

struct Keyer : TheiaModule {
	enum ParamId { MODE_PARAM, THRESH_PARAM, SOFT_PARAM, HUE_PARAM, INVERT_PARAM, PARAMS_LEN };
	enum InputId { FGR_INPUT, FGG_INPUT, FGB_INPUT, BGR_INPUT, BGG_INPUT, BGB_INPUT, KEY_INPUT, THRESH_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, KEY_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Keyer() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(MODE_PARAM, 0.f, 2.f, 1.f, "Key from", {"External key input", "Foreground brightness (luma key)", "Foreground colour (chroma key)"});
		configParam(THRESH_PARAM, 0.f, 1.f, 0.5f, "Threshold");
		configParam(SOFT_PARAM, 0.f, 0.5f, 0.05f, "Softness");
		configParam(HUE_PARAM, 0.f, 1.f, 0.333f, "Chroma key colour (hue)");
		configSwitch(INVERT_PARAM, 0.f, 1.f, 0.f, "Invert key", {"Off", "On"});
		configInput(FGR_INPUT, "Foreground red");
		configInput(FGG_INPUT, "Foreground green");
		configInput(FGB_INPUT, "Foreground blue");
		configInput(BGR_INPUT, "Background red");
		configInput(BGG_INPUT, "Background green");
		configInput(BGB_INPUT, "Background blue");
		configInput(KEY_INPUT, "External key");
		configInput(THRESH_INPUT, "Threshold");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		configOutput(KEY_OUTPUT, "Key (white = foreground)");
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string fg = b.shared(this, "fg", "vec3", [&]() {
			return "vec3(" + b.in(this, FGR_INPUT) + ", " + b.in(this, FGG_INPUT) + ", " + b.in(this, FGB_INPUT) + ")";
		});
		std::string k = b.shared(this, "k", "float", [&]() {
			std::string m = b.par(this, MODE_PARAM);
			std::string ypp = b.tmp("rgb2ypp(" + fg + ")", "vec3");
			// chroma: distance of the foreground's colour from the key colour; far away = keep foreground
			std::string cd = b.tmp("2.0 * length(" + ypp + ".yz - rgb2ypp(hsv2rgb(vec3(" + b.par(this, HUE_PARAM) + ", 1.0, 1.0))).yz)");
			std::string src = b.tmp(m + " < 0.5 ? " + b.in(this, KEY_INPUT) + " : (" + m + " < 1.5 ? " + ypp + ".x : " + cd + ")");
			std::string t = b.tmp(b.par(this, THRESH_PARAM) + " + " + b.in(this, THRESH_INPUT));
			std::string s = "(" + b.par(this, SOFT_PARAM) + " + 0.0005)";
			std::string key = b.tmp("smoothstep(" + t + " - " + s + ", " + t + " + " + s + ", " + src + ")");
			return "mix(" + key + ", 1.0 - " + key + ", " + b.par(this, INVERT_PARAM) + ")";
		});
		if (o == KEY_OUTPUT)
			return k;
		static const int bgIn[3] = {BGR_INPUT, BGG_INPUT, BGB_INPUT};
		static const char* ch[3] = {".r", ".g", ".b"};
		int i = clamp(o, 0, 2);
		return "mix(" + b.in(this, bgIn[i]) + ", " + fg + ch[i] + ", " + k + ")";
	}
};

struct KeyerWidget : TheiaWidget {
	KeyerWidget(Keyer* module) {
		begin(module, 12, "KEYER", ACC_COL);
		sw3(col(0, 4), 26.f, Keyer::MODE_PARAM, "MODE");
		label(col(0, 4) + 6.f, 22.8f, "CHR", 6.f, COL_DIM);
		label(col(0, 4) + 6.f, 26.f, "LUM", 6.f, COL_DIM);
		label(col(0, 4) + 6.f, 29.2f, "EXT", 6.f, COL_DIM);
		smallKnob(col(1, 4) + 2.f, 26.f, Keyer::THRESH_PARAM, "THRESH");
		smallKnob(col(2, 4) + 1.f, 26.f, Keyer::SOFT_PARAM, "SOFT");
		smallKnob(col(3, 4), 26.f, Keyer::HUE_PARAM, "HUE");
		in(col(0, 4), 46.f, Keyer::KEY_INPUT, "EXT KEY");
		in(col(1, 4) + 2.f, 46.f, Keyer::THRESH_INPUT, "THR CV");
		sw2(col(3, 4), 46.f, Keyer::INVERT_PARAM, "INVERT");
		divider(55.f);
		label(col(0, 4), 68.f, "FG", 8.f, COL_DIM);
		in(col(1, 4), 68.f, Keyer::FGR_INPUT, "R");
		in(col(2, 4), 68.f, Keyer::FGG_INPUT, "G");
		in(col(3, 4), 68.f, Keyer::FGB_INPUT, "B");
		label(col(0, 4), 84.f, "BG", 8.f, COL_DIM);
		in(col(1, 4), 84.f, Keyer::BGR_INPUT, "R");
		in(col(2, 4), 84.f, Keyer::BGG_INPUT, "G");
		in(col(3, 4), 84.f, Keyer::BGB_INPUT, "B");
		out(col(0, 4), 105.f, Keyer::KEY_OUTPUT, "KEY");
		out(col(1, 4), 105.f, Keyer::R_OUTPUT, "R");
		out(col(2, 4), 105.f, Keyer::G_OUTPUT, "G");
		out(col(3, 4), 105.f, Keyer::B_OUTPUT, "B");
	}
};

Model* modelKeyer = createModel<Keyer, KeyerWidget>("Keyer");

// ---------------------------------------------------------------- Noise (voltage-controlled static)

struct Noise : TheiaModule {
	enum ParamId { GRAIN_PARAM, RATE_PARAM, DENSITY_PARAM, PARAMS_LEN };
	enum InputId { GRAIN_INPUT, DENSITY_INPUT, INPUTS_LEN };
	enum OutputId { NOISE_OUTPUT, SNOW_OUTPUT, LINES_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	float seed = 0.f;

	Noise() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(GRAIN_PARAM, 0.f, 1.f, 0.f, "Grain size");
		configParam(RATE_PARAM, 0.f, 1.f, 1.f, "Change rate (0 = frozen)");
		configParam(DENSITY_PARAM, 0.f, 1.f, 0.5f, "Snow density");
		configInput(GRAIN_INPUT, "Grain size");
		configInput(DENSITY_INPUT, "Snow density");
		configOutput(NOISE_OUTPUT, "Grey noise");
		configOutput(SNOW_OUTPUT, "Black and white snow");
		configOutput(LINES_OUTPUT, "Line noise (one value per row)");
		initTaps();
	}

	void frame(const FrameInfo& fi) override {
		float rate = params[RATE_PARAM].getValue();
		if (rate <= 0.001f)
			return;
		// new pattern every `hold` frames: 1 at full rate, about a second at the bottom
		int64_t hold = 1 + (int64_t)((1.f - rate) * (1.f - rate) * 60.f);
		seed = (float)((fi.frame / hold) % 4096) * 0.618034f;
	}

	std::string emit(Builder& b, int o) override {
		std::string cell = b.shared(this, "cell", "vec2", [&]() {
			std::string g = b.tmp("clamp(" + b.par(this, GRAIN_PARAM) + " + " + b.in(this, GRAIN_INPUT) + ", 0.0, 1.0)");
			return "floor(p * uRes / (1.0 + 63.0 * " + g + " * " + g + ")) + " + b.uni([this]() { return seed; });
		});
		if (o == LINES_OUTPUT)
			return "fract(sin(" + cell + ".y * 91.3458) * 47453.5453)";
		std::string n = b.shared(this, "n", "float", [&]() {
			return "fract(sin(dot(" + cell + ", vec2(12.9898, 78.233))) * 43758.5453)";
		});
		if (o == NOISE_OUTPUT)
			return n;
		return "step(1.0 - clamp(" + b.par(this, DENSITY_PARAM) + " + " + b.in(this, DENSITY_INPUT) + ", 0.0, 1.0), " + n + ")";
	}
};

struct NoiseWidget : TheiaWidget {
	NoiseWidget(Noise* module) {
		begin(module, 6, "NOISE", ACC_GEN);
		smallKnob(col(0, 2), 25.f, Noise::GRAIN_PARAM, "GRAIN");
		smallKnob(col(1, 2), 25.f, Noise::DENSITY_PARAM, "DENS");
		in(col(0, 2), 40.f, Noise::GRAIN_INPUT, "");
		in(col(1, 2), 40.f, Noise::DENSITY_INPUT, "");
		knob(col(0, 1), 60.f, Noise::RATE_PARAM, "RATE");
		divider(70.f);
		out(col(0, 2), 84.f, Noise::NOISE_OUTPUT, "NOISE");
		out(col(1, 2), 84.f, Noise::SNOW_OUTPUT, "SNOW");
		out(col(0, 1), 104.f, Noise::LINES_OUTPUT, "LINES");
	}
};

Model* modelNoise = createModel<Noise, NoiseWidget>("Noise");

// ---------------------------------------------------------------- Bits (3-bit digitizer and its inverse)

struct Bits : TheiaModule {
	enum ParamId { PARAMS_LEN };
	enum InputId { IN_INPUT, B2_INPUT, B1_INPUT, B0_INPUT, INPUTS_LEN };
	enum OutputId { B2_OUTPUT, B1_OUTPUT, B0_OUTPUT, OUT_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Bits() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configInput(IN_INPUT, "Signal to digitize");
		configInput(B2_INPUT, "Bit 4 (most significant)");
		configInput(B1_INPUT, "Bit 2");
		configInput(B0_INPUT, "Bit 1");
		configOutput(B2_OUTPUT, "Bit 4 (most significant)");
		configOutput(B1_OUTPUT, "Bit 2");
		configOutput(B0_OUTPUT, "Bit 1");
		configOutput(OUT_OUTPUT, "8-level signal from the three bit inputs");
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		if (o == OUT_OUTPUT)
			return "(4.0 * step(0.5, " + b.in(this, B2_INPUT) + ") + 2.0 * step(0.5, " + b.in(this, B1_INPUT) + ") + step(0.5, " + b.in(this, B0_INPUT) + ")) / 7.0";
		std::string l = b.shared(this, "l", "float", [&]() {
			return "min(floor(clamp(" + b.in(this, IN_INPUT) + ", 0.0, 1.0) * 8.0), 7.0)";
		});
		switch (o) {
			case B2_OUTPUT: return "step(4.0, " + l + ")";
			case B1_OUTPUT: return "step(2.0, mod(" + l + ", 4.0))";
			default: return "step(1.0, mod(" + l + ", 2.0))";
		}
	}
};

struct BitsWidget : TheiaWidget {
	BitsWidget(Bits* module) {
		begin(module, 8, "BITS", ACC_PROC);
		label(col(0, 1), 16.f, "SIGNAL > BITS", 6.5f, COL_DIM);
		in(col(0, 1), 29.f, Bits::IN_INPUT, "IN");
		out(col(0, 3), 48.f, Bits::B2_OUTPUT, "4");
		out(col(1, 3), 48.f, Bits::B1_OUTPUT, "2");
		out(col(2, 3), 48.f, Bits::B0_OUTPUT, "1");
		divider(60.f);
		label(col(0, 1), 64.f, "BITS > SIGNAL", 6.5f, COL_DIM);
		in(col(0, 3), 78.f, Bits::B2_INPUT, "4");
		in(col(1, 3), 78.f, Bits::B1_INPUT, "2");
		in(col(2, 3), 78.f, Bits::B0_INPUT, "1");
		out(col(0, 1), 100.f, Bits::OUT_OUTPUT, "OUT");
	}
};

Model* modelBits = createModel<Bits, BitsWidget>("Bits");

// ---------------------------------------------------------------- Trace (draws a signal as a waveform)

struct Trace : TheiaModule {
	enum ParamId { GAIN_PARAM, POS_PARAM, THICK_PARAM, PARAMS_LEN };
	enum InputId { IN_INPUT, INPUTS_LEN };
	enum OutputId { LINE_OUTPUT, FILL_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Trace() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(GAIN_PARAM, 0.f, 4.f, 1.f, "Height");
		configParam(POS_PARAM, 0.f, 1.f, 0.5f, "Vertical position of 0 V");
		configParam(THICK_PARAM, 0.f, 1.f, 0.15f, "Line thickness");
		configInput(IN_INPUT, "Audio, CV or video");
		configOutput(LINE_OUTPUT, "Waveform line");
		configOutput(FILL_OUTPUT, "Filled below the waveform");
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		if (!b.isConnected(this, IN_INPUT))
			return "0.0";
		std::string d = b.shared(this, "d", "float", [&]() {
			// one frame of the signal laid out left to right
			std::string f = b.func(this, IN_INPUT);
			return "(1.0 - p.y) - (" + b.par(this, POS_PARAM) + " + 0.5 * " + b.par(this, GAIN_PARAM) + " * " + f + "(vec2(p.x, p.x)))";
		});
		if (o == FILL_OUTPUT)
			return "step(" + d + ", 0.0)";
		std::string th = "(0.002 + 0.05 * " + b.par(this, THICK_PARAM) + " * " + b.par(this, THICK_PARAM) + ")";
		return "1.0 - smoothstep(" + th + ", " + th + " * 1.6, abs(" + d + "))";
	}
};

struct TraceWidget : TheiaWidget {
	TraceWidget(Trace* module) {
		begin(module, 6, "TRACE", ACC_GEN);
		knob(col(0, 1), 27.f, Trace::GAIN_PARAM, "HEIGHT");
		smallKnob(col(0, 2), 47.f, Trace::POS_PARAM, "POS");
		smallKnob(col(1, 2), 47.f, Trace::THICK_PARAM, "THICK");
		in(col(0, 1), 68.f, Trace::IN_INPUT, "IN");
		divider(78.f);
		out(col(0, 2), 100.f, Trace::LINE_OUTPUT, "LINE");
		out(col(1, 2), 100.f, Trace::FILL_OUTPUT, "FILL");
	}
};

Model* modelTrace = createModel<Trace, TraceWidget>("Trace");

// ---------------------------------------------------------------- Slices (five adjacent soft keys from one signal)

struct Slices : TheiaModule {
	enum ParamId { SHIFT_PARAM, SOFT_PARAM, PARAMS_LEN };
	enum InputId { IN_INPUT, SHIFT_INPUT, INPUTS_LEN };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN = OUT_OUTPUT + 5 };
	enum { THEIA_ENUMS_END };

	Slices() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(SHIFT_PARAM, 0.f, 1.f, 0.f, "Shift the bands through the levels");
		configParam(SOFT_PARAM, 0.f, 1.f, 0.2f, "Softness");
		configInput(IN_INPUT, "Signal");
		configInput(SHIFT_INPUT, "Shift");
		for (int i = 0; i < 5; i++)
			configOutput(OUT_OUTPUT + i, string::f("Band %d", i + 1));
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int i = clamp(o, 0, 4);
		std::string x = b.shared(this, "x", "float", [&]() {
			return b.in(this, IN_INPUT) + " * 0.9999 + " + b.par(this, SHIFT_PARAM) + " + " + b.in(this, SHIFT_INPUT);
		});
		// cyclic distance from the centre of band i, bands are 0.2 wide
		std::string d = "abs(fract(" + x + string::f(" - 0.%d + 0.5) - 0.5)", 1 + 2 * i);
		std::string s = "(0.1 * " + b.par(this, SOFT_PARAM) + " + 0.0005)";
		return "1.0 - smoothstep(0.1 - " + s + ", 0.1 + " + s + ", " + d + ")";
	}
};

struct SlicesWidget : TheiaWidget {
	SlicesWidget(Slices* module) {
		begin(module, 8, "SLICES", ACC_PROC);
		knob(col(0, 2), 27.f, Slices::SHIFT_PARAM, "SHIFT");
		knob(col(1, 2), 27.f, Slices::SOFT_PARAM, "SOFT");
		in(col(0, 2), 46.f, Slices::SHIFT_INPUT, "SHIFT CV");
		in(col(1, 2), 46.f, Slices::IN_INPUT, "IN");
		divider(56.f);
		out(col(0, 3), 72.f, Slices::OUT_OUTPUT + 0, "1");
		out(col(1, 3), 72.f, Slices::OUT_OUTPUT + 1, "2");
		out(col(2, 3), 72.f, Slices::OUT_OUTPUT + 2, "3");
		out(col(0, 2), 96.f, Slices::OUT_OUTPUT + 3, "4");
		out(col(1, 2), 96.f, Slices::OUT_OUTPUT + 4, "5");
	}
};

Model* modelSlices = createModel<Slices, SlicesWidget>("Slices");

// ---------------------------------------------------------------- Spectrum (five-band audio envelope follower, audio-rate module)

struct Spectrum : engine::Module {
	enum ParamId { GAIN_PARAM, DECAY_PARAM, PARAMS_LEN };
	enum InputId { IN_INPUT, INPUTS_LEN };
	enum OutputId { BAND_OUTPUT, ALL_OUTPUT = BAND_OUTPUT + 5, OUTPUTS_LEN };
	enum LightId { BAND_LIGHT, LIGHTS_LEN = BAND_LIGHT + 5 };

	dsp::TBiquadFilter<float> filters[5][2];
	float env[6] = {};
	float sampleRate = 0.f;

	Spectrum() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(GAIN_PARAM, 0.f, 8.f, 2.f, "Gain");
		configParam(DECAY_PARAM, 0.f, 1.f, 0.4f, "Decay time");
		configInput(IN_INPUT, "Audio");
		static const char* names[5] = {"Sub / kick (60 Hz)", "Bass (200 Hz)", "Mid (700 Hz)", "Presence (2.5 kHz)", "Air (8 kHz)"};
		for (int i = 0; i < 5; i++)
			configOutput(BAND_OUTPUT + i, string::f("%s envelope, 0-5 V", names[i]));
		configOutput(ALL_OUTPUT, "Full-range envelope, 0-5 V");
	}

	void process(const ProcessArgs& args) override {
		static const float freqs[5] = {60.f, 200.f, 700.f, 2500.f, 8000.f};
		if (args.sampleRate != sampleRate) {
			sampleRate = args.sampleRate;
			for (int i = 0; i < 5; i++) {
				float f = std::min(freqs[i] / sampleRate, 0.45f);
				for (int k = 0; k < 2; k++)
					filters[i][k].setParameters(dsp::TBiquadFilter<float>::BANDPASS, f, 1.2f, 1.f);
			}
		}
		float x = inputs[IN_INPUT].getVoltageSum();
		float gain = params[GAIN_PARAM].getValue();
		// 20 ms .. 2 s
		float decay = std::exp(-args.sampleTime / (0.02f * std::pow(100.f, params[DECAY_PARAM].getValue())));
		for (int i = 0; i < 6; i++) {
			float v = (i < 5) ? std::fabs(filters[i][1].process(filters[i][0].process(x))) * 2.f : std::fabs(x);
			env[i] = std::max(v, env[i] * decay);
			float out = clamp(env[i] * gain, 0.f, 5.f);
			outputs[i].setVoltage(out);
			if (i < 5)
				lights[BAND_LIGHT + i].setBrightness(out * 0.2f);
		}
	}
};

struct SpectrumWidget : TheiaWidget {
	SpectrumWidget(Spectrum* module) {
		begin(module, 8, "SPECTRUM", ACC_SYS);
		knob(col(0, 2), 27.f, Spectrum::GAIN_PARAM, "GAIN");
		knob(col(1, 2), 27.f, Spectrum::DECAY_PARAM, "DECAY");
		in(col(0, 2), 47.f, Spectrum::IN_INPUT, "AUDIO");
		out(col(1, 2), 47.f, Spectrum::ALL_OUTPUT, "ALL");
		divider(57.f);
		static const char* names[5] = {"SUB", "BASS", "MID", "HIGH", "AIR"};
		for (int i = 0; i < 5; i++) {
			float x = i < 3 ? col(i, 3) : col(i - 3, 2);
			float y = i < 3 ? 73.f : 97.f;
			out(x, y, Spectrum::BAND_OUTPUT + i, names[i]);
			addChild(createLightCentered<SmallLight<YellowLight>>(mm2px(Vec(x + 3.6f, y - 6.4f)), module, Spectrum::BAND_LIGHT + i));
		}
	}
};

Model* modelSpectrum = createModel<Spectrum, SpectrumWidget>("Spectrum");

#include "Theia.hpp"
#include "Widgets.hpp"

using namespace theia;

#define THEIA_ENUMS_END LIGHTS_LEN = 0

// ---------------------------------------------------------------- Fader (crossfader / VCA)

struct Fader : TheiaModule {
	enum ParamId { FADE_PARAM, CVATT_PARAM, PARAMS_LEN };
	enum InputId { A_INPUT, B_INPUT, CV_INPUT, INPUTS_LEN };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Fader() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(FADE_PARAM, 0.f, 1.f, 0.5f, "Fade A to B");
		configParam(CVATT_PARAM, -1.f, 1.f, 1.f, "Fade CV amount");
		configInput(A_INPUT, "A");
		configInput(B_INPUT, "B");
		configInput(CV_INPUT, "Fade");
		configOutput(OUT_OUTPUT, "Mix");
		configBypass(A_INPUT, OUT_OUTPUT);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		return "mix(" + b.in(this, A_INPUT) + ", " + b.in(this, B_INPUT) + ", clamp(" + b.par(this, FADE_PARAM) + " + " + b.par(this, CVATT_PARAM) + " * " + b.in(this, CV_INPUT) + ", 0.0, 1.0))";
	}
};

struct FaderWidget : TheiaWidget {
	FaderWidget(Fader* module) {
		begin(module, 6, "FADER", ACC_PROC);
		knob(col(0, 1), 27.f, Fader::FADE_PARAM, "A < > B");
		smallKnob(col(0, 2), 47.f, Fader::CVATT_PARAM, "AMT");
		in(col(1, 2), 47.f, Fader::CV_INPUT, "CV");
		in(col(0, 2), 68.f, Fader::A_INPUT, "A");
		in(col(1, 2), 68.f, Fader::B_INPUT, "B");
		out(col(0, 1), 100.f, Fader::OUT_OUTPUT, "OUT");
	}
};

Model* modelFader = createModel<Fader, FaderWidget>("Fader");

// ---------------------------------------------------------------- Proc (gain / bias / invert)

struct Proc : TheiaModule {
	enum ParamId { GAIN_PARAM, BIAS_PARAM, PARAMS_LEN };
	enum InputId { IN_INPUT, GAIN_INPUT, BIAS_INPUT, INPUTS_LEN };
	enum OutputId { OUT_OUTPUT, INV_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Proc() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(GAIN_PARAM, -2.f, 2.f, 1.f, "Gain (contrast, negative inverts)");
		configParam(BIAS_PARAM, -1.f, 1.f, 0.f, "Bias (brightness)");
		configInput(IN_INPUT, "Signal");
		configInput(GAIN_INPUT, "Gain");
		configInput(BIAS_INPUT, "Bias");
		configOutput(OUT_OUTPUT, "Processed, clipped to 0-5 V");
		configOutput(INV_OUTPUT, "Inverted");
		configBypass(IN_INPUT, OUT_OUTPUT);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string v = b.shared(this, "v", "float", [&]() {
			return "clamp(" + b.in(this, IN_INPUT) + " * (" + b.par(this, GAIN_PARAM) + " + " + b.in(this, GAIN_INPUT) + ") + " + b.par(this, BIAS_PARAM) + " + " + b.in(this, BIAS_INPUT) + ", 0.0, 1.0)";
		});
		return o == OUT_OUTPUT ? v : "1.0 - " + v;
	}
};

struct ProcWidget : TheiaWidget {
	ProcWidget(Proc* module) {
		begin(module, 6, "PROC", ACC_PROC);
		knob(col(0, 2), 27.f, Proc::GAIN_PARAM, "GAIN");
		knob(col(1, 2), 27.f, Proc::BIAS_PARAM, "BIAS");
		in(col(0, 2), 46.f, Proc::GAIN_INPUT, "CV");
		in(col(1, 2), 46.f, Proc::BIAS_INPUT, "CV");
		in(col(0, 1), 68.f, Proc::IN_INPUT, "IN");
		out(col(0, 2), 100.f, Proc::OUT_OUTPUT, "OUT");
		out(col(1, 2), 100.f, Proc::INV_OUTPUT, "INV");
	}
};

Model* modelProc = createModel<Proc, ProcWidget>("Proc");

// ---------------------------------------------------------------- Key (key generator)

struct Key : TheiaModule {
	enum ParamId { THRESH_PARAM, SOFT_PARAM, PARAMS_LEN };
	enum InputId { IN_INPUT, THRESH_INPUT, SOFT_INPUT, INPUTS_LEN };
	enum OutputId { KEY_OUTPUT, INV_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Key() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(THRESH_PARAM, 0.f, 1.f, 0.5f, "Threshold");
		configParam(SOFT_PARAM, 0.f, 0.5f, 0.f, "Softness (0 = hard key)");
		configInput(IN_INPUT, "Signal");
		configInput(THRESH_INPUT, "Threshold");
		configInput(SOFT_INPUT, "Softness");
		configOutput(KEY_OUTPUT, "Key");
		configOutput(INV_OUTPUT, "Inverted key");
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string v = b.shared(this, "k", "float", [&]() {
			std::string t = "(" + b.par(this, THRESH_PARAM) + " + " + b.in(this, THRESH_INPUT) + ")";
			std::string s = "(max(" + b.par(this, SOFT_PARAM) + " + 0.5 * " + b.in(this, SOFT_INPUT) + ", 0.0) + 0.0005)";
			return "smoothstep(" + t + " - " + s + ", " + t + " + " + s + ", " + b.in(this, IN_INPUT) + ")";
		});
		return o == KEY_OUTPUT ? v : "1.0 - " + v;
	}
};

struct KeyWidget : TheiaWidget {
	KeyWidget(Key* module) {
		begin(module, 6, "KEY", ACC_PROC);
		smallKnob(col(0, 2), 26.f, Key::THRESH_PARAM, "THRESH");
		smallKnob(col(1, 2), 26.f, Key::SOFT_PARAM, "SOFT");
		in(col(0, 2), 43.f, Key::THRESH_INPUT, "CV");
		in(col(1, 2), 43.f, Key::SOFT_INPUT, "CV");
		in(col(0, 1), 68.f, Key::IN_INPUT, "IN");
		out(col(0, 2), 100.f, Key::KEY_OUTPUT, "KEY");
		out(col(1, 2), 100.f, Key::INV_OUTPUT, "INV");
	}
};

Model* modelKey = createModel<Key, KeyWidget>("Key");

// ---------------------------------------------------------------- Multiply (four-quadrant multiplier)

struct Multiply : TheiaModule {
	enum ParamId { MODE_PARAM, PARAMS_LEN };
	enum InputId { A_INPUT, B_INPUT, INPUTS_LEN };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Multiply() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(MODE_PARAM, 0.f, 1.f, 0.f, "Mode", {"Unipolar (A x B)", "Bipolar ring (around mid grey)"});
		configInput(A_INPUT, "A");
		configInput(B_INPUT, "B");
		configOutput(OUT_OUTPUT, "Product");
		configBypass(A_INPUT, OUT_OUTPUT);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string a = b.in(this, A_INPUT), c = b.in(this, B_INPUT);
		return "mix(" + a + " * " + c + ", (2.0 * " + a + " - 1.0) * (2.0 * " + c + " - 1.0) * 0.5 + 0.5, " + b.par(this, MODE_PARAM) + ")";
	}
};

struct MultiplyWidget : TheiaWidget {
	MultiplyWidget(Multiply* module) {
		begin(module, 6, "MULT", ACC_PROC);
		sw2(col(0, 1), 30.f, Multiply::MODE_PARAM, "RING");
		label(col(0, 1), 36.f, "UNI", 6.f, COL_DIM);
		in(col(0, 2), 60.f, Multiply::A_INPUT, "A");
		in(col(1, 2), 60.f, Multiply::B_INPUT, "B");
		out(col(0, 1), 100.f, Multiply::OUT_OUTPUT, "A x B");
	}
};

Model* modelMultiply = createModel<Multiply, MultiplyWidget>("Multiply");

// ---------------------------------------------------------------- Scale (CV range converter)

struct Scale : TheiaModule {
	enum ParamId { MODE_PARAM, PARAMS_LEN = MODE_PARAM + 4 };
	enum InputId { IN_INPUT, INPUTS_LEN = IN_INPUT + 4 };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN = OUT_OUTPUT + 4 };
	enum { THEIA_ENUMS_END };

	Scale() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < 4; i++) {
			configSwitch(MODE_PARAM + i, 0.f, 2.f, 1.f, string::f("Channel %d range", i + 1), {"0 to 10 V", "-5 to +5 V", "0 to 5 V (1:1)"});
			configInput(IN_INPUT + i, string::f("Channel %d", i + 1));
			configOutput(OUT_OUTPUT + i, string::f("Channel %d, converted to video range (0-5 V)", i + 1));
		}
		for (int i = 0; i < 4; i++)
			configBypass(IN_INPUT + i, OUT_OUTPUT + i);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int i = clamp(o, 0, 3);
		// in() already maps 5 V to 1.0
		std::string scale = b.uni([this, i]() { return params[MODE_PARAM + i].getValue() > 1.5f ? 1.f : 0.5f; });
		std::string offset = b.uni([this, i]() { return std::round(params[MODE_PARAM + i].getValue()) == 1.f ? 0.5f : 0.f; });
		return b.in(this, IN_INPUT + i) + " * " + scale + " + " + offset;
	}
};

struct ScaleWidget : TheiaWidget {
	ScaleWidget(Scale* module) {
		begin(module, 8, "SCALE", ACC_SHAPE);
		label(col(0, 3), 17.f, "IN", 7.f, COL_DIM);
		label(col(1, 3), 15.5f, "0-5", 6.f, COL_DIM);
		label(col(1, 3), 18.f, "+/-5", 6.f, COL_DIM);
		label(col(1, 3), 20.5f, "0-10", 6.f, COL_DIM);
		label(col(2, 3), 17.f, "OUT", 7.f, COL_DIM);
		for (int i = 0; i < 4; i++) {
			float y = 33.f + 22.f * i;
			in(col(0, 3), y, Scale::IN_INPUT + i, "");
			addParam(createParamCentered<CKSSThree>(mm2px(Vec(col(1, 3), y)), module, Scale::MODE_PARAM + i));
			out(col(2, 3), y, Scale::OUT_OUTPUT + i, "");
		}
	}
};

Model* modelScale = createModel<Scale, ScaleWidget>("Scale");

// ---------------------------------------------------------------- Matrix (3x3 matrix mixer / colourizer)

struct Matrix : TheiaModule {
	enum ParamId { GAIN_PARAM, PARAMS_LEN = GAIN_PARAM + 9 };
	enum InputId { IN_INPUT, INPUTS_LEN = IN_INPUT + 3 };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN = OUT_OUTPUT + 3 };
	enum { THEIA_ENUMS_END };

	Matrix() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		static const char* names[3] = {"A", "B", "C"};
		for (int j = 0; j < 3; j++) {
			for (int i = 0; i < 3; i++)
				configParam(GAIN_PARAM + j * 3 + i, -1.f, 1.f, i == j ? 1.f : 0.f, string::f("%s to output %d", names[i], j + 1));
			configInput(IN_INPUT + j, names[j]);
			configOutput(OUT_OUTPUT + j, string::f("Mix %d", j + 1));
		}
		for (int i = 0; i < 3; i++)
			configBypass(IN_INPUT + i, OUT_OUTPUT + i);
		rgbOut(OUT_OUTPUT, OUT_OUTPUT + 1, OUT_OUTPUT + 2);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int j = clamp(o, 0, 2);
		std::string s;
		for (int i = 0; i < 3; i++) {
			if (!b.isConnected(this, IN_INPUT + i))
				continue;
			if (!s.empty())
				s += " + ";
			s += b.par(this, GAIN_PARAM + j * 3 + i) + " * " + b.in(this, IN_INPUT + i);
		}
		return s.empty() ? "0.0" : s;
	}
};

struct MatrixWidget : TheiaWidget {
	MatrixWidget(Matrix* module) {
		begin(module, 12, "MATRIX", ACC_PROC);
		static const char* names[3] = {"A", "B", "C"};
		for (int i = 0; i < 3; i++)
			label(col(i, 4), 19.f, names[i], 8.f, COL_DIM);
		label(col(3, 4), 19.f, "OUT", 7.f, COL_DIM);
		for (int j = 0; j < 3; j++) {
			float y = 32.f + 20.f * j;
			for (int i = 0; i < 3; i++)
				addParam(createParamCentered<RoundSmallBlackKnob>(mm2px(Vec(col(i, 4), y)), module, Matrix::GAIN_PARAM + j * 3 + i));
			out(col(3, 4), y, Matrix::OUT_OUTPUT + j, string::f("%d", j + 1));
		}
		divider(86.f);
		for (int i = 0; i < 3; i++)
			in(col(i, 4), 102.f, Matrix::IN_INPUT + i, names[i]);
	}
};

Model* modelMatrix = createModel<Matrix, MatrixWidget>("Matrix");

// ---------------------------------------------------------------- Combine (analog combiner)

struct Combine : TheiaModule {
	enum ParamId { PARAMS_LEN };
	enum InputId { A_INPUT, B_INPUT, INPUTS_LEN };
	enum OutputId { MIN_OUTPUT, MAX_OUTPUT, SUM_OUTPUT, DIFF_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Combine() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configInput(A_INPUT, "A");
		configInput(B_INPUT, "B");
		configOutput(MIN_OUTPUT, "Darker of A and B");
		configOutput(MAX_OUTPUT, "Lighter of A and B");
		configOutput(SUM_OUTPUT, "A + B");
		configOutput(DIFF_OUTPUT, "Difference |A - B|");
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string a = b.in(this, A_INPUT), c = b.in(this, B_INPUT);
		switch (o) {
			case MIN_OUTPUT: return "min(" + a + ", " + c + ")";
			case MAX_OUTPUT: return "max(" + a + ", " + c + ")";
			case SUM_OUTPUT: return a + " + " + c;
			default: return "abs(" + a + " - " + c + ")";
		}
	}
};

struct CombineWidget : TheiaWidget {
	CombineWidget(Combine* module) {
		begin(module, 6, "COMBINE", ACC_PROC);
		in(col(0, 2), 30.f, Combine::A_INPUT, "A");
		in(col(1, 2), 30.f, Combine::B_INPUT, "B");
		divider(42.f);
		out(col(0, 2), 60.f, Combine::MIN_OUTPUT, "MIN");
		out(col(1, 2), 60.f, Combine::MAX_OUTPUT, "MAX");
		out(col(0, 2), 82.f, Combine::SUM_OUTPUT, "SUM");
		out(col(1, 2), 82.f, Combine::DIFF_OUTPUT, "DIFF");
	}
};

Model* modelCombine = createModel<Combine, CombineWidget>("Combine");

// ---------------------------------------------------------------- Folds (triple wave shaper)

struct Folds : TheiaModule {
	enum ParamId { GAIN_PARAM, PARAMS_LEN = GAIN_PARAM + 3 };
	enum InputId { IN_INPUT, CV_INPUT = IN_INPUT + 3, INPUTS_LEN = CV_INPUT + 3 };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN = OUT_OUTPUT + 3 };
	enum { THEIA_ENUMS_END };

	Folds() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < 3; i++) {
			configParam(GAIN_PARAM + i, 1.f, 12.f, 2.f, string::f("Fold gain %d", i + 1));
			configInput(IN_INPUT + i, string::f("Signal %d", i + 1));
			configInput(CV_INPUT + i, string::f("Fold gain %d", i + 1));
			configOutput(OUT_OUTPUT + i, string::f("Folded %d", i + 1));
		}
		for (int i = 0; i < 3; i++)
			configBypass(IN_INPUT + i, OUT_OUTPUT + i);
		rgbIn(IN_INPUT, IN_INPUT + 1, IN_INPUT + 2);
		rgbOut(OUT_OUTPUT, OUT_OUTPUT + 1, OUT_OUTPUT + 2);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int i = clamp(o, 0, 2);
		return "fold(" + b.in(this, IN_INPUT + i) + " * (" + b.par(this, GAIN_PARAM + i) + " + 8.0 * " + b.in(this, CV_INPUT + i) + "))";
	}
};

struct FoldsWidget : TheiaWidget {
	FoldsWidget(Folds* module) {
		begin(module, 10, "FOLDS", ACC_SHAPE);
		for (int i = 0; i < 3; i++) {
			float y = 30.f + 30.f * i;
			smallKnob(col(0, 4), y, Folds::GAIN_PARAM + i, "FOLD");
			in(col(1, 4), y, Folds::CV_INPUT + i, "CV");
			in(col(2, 4), y, Folds::IN_INPUT + i, "IN");
			out(col(3, 4), y, Folds::OUT_OUTPUT + i, "OUT");
		}
	}
};

Model* modelFolds = createModel<Folds, FoldsWidget>("Folds");

// ---------------------------------------------------------------- Curves (triple exp / log shaper)

struct Curves : TheiaModule {
	enum ParamId { CURVE_PARAM, PARAMS_LEN = CURVE_PARAM + 3 };
	enum InputId { IN_INPUT, CV_INPUT = IN_INPUT + 3, INPUTS_LEN = CV_INPUT + 3 };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN = OUT_OUTPUT + 3 };
	enum { THEIA_ENUMS_END };

	Curves() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < 3; i++) {
			configParam(CURVE_PARAM + i, -1.f, 1.f, 0.f, string::f("Curve %d (exp < linear > log)", i + 1));
			configInput(IN_INPUT + i, string::f("Signal %d", i + 1));
			configInput(CV_INPUT + i, string::f("Curve %d", i + 1));
			configOutput(OUT_OUTPUT + i, string::f("Shaped %d", i + 1));
		}
		for (int i = 0; i < 3; i++)
			configBypass(IN_INPUT + i, OUT_OUTPUT + i);
		rgbIn(IN_INPUT, IN_INPUT + 1, IN_INPUT + 2);
		rgbOut(OUT_OUTPUT, OUT_OUTPUT + 1, OUT_OUTPUT + 2);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int i = clamp(o, 0, 2);
		return "pow(clamp(" + b.in(this, IN_INPUT + i) + ", 0.0, 1.0), exp2(-3.0 * (" + b.par(this, CURVE_PARAM + i) + " + " + b.in(this, CV_INPUT + i) + ")))";
	}
};

struct CurvesWidget : TheiaWidget {
	CurvesWidget(Curves* module) {
		begin(module, 8, "CURVES", ACC_SHAPE);
		for (int i = 0; i < 3; i++) {
			float y = 30.f + 30.f * i;
			smallKnob(colM(0, 4), y, Curves::CURVE_PARAM + i, "CURVE");
			in(colM(1, 4), y, Curves::CV_INPUT + i, "CV");
			in(colM(2, 4), y, Curves::IN_INPUT + i, "IN");
			out(colM(3, 4), y, Curves::OUT_OUTPUT + i, "OUT");
		}
	}
};

Model* modelCurves = createModel<Curves, CurvesWidget>("Curves");

// ---------------------------------------------------------------- Compare (triple comparator + logic)

struct Compare : TheiaModule {
	enum ParamId { THRESH_PARAM, PARAMS_LEN = THRESH_PARAM + 3 };
	enum InputId { IN_INPUT, CV_INPUT = IN_INPUT + 3, INPUTS_LEN = CV_INPUT + 3 };
	enum OutputId { OUT_OUTPUT, AND_OUTPUT = OUT_OUTPUT + 3, OR_OUTPUT, XOR_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Compare() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < 3; i++) {
			configParam(THRESH_PARAM + i, 0.f, 1.f, 0.5f, string::f("Threshold %d", i + 1));
			configInput(IN_INPUT + i, string::f("Signal %d", i + 1));
			configInput(CV_INPUT + i, string::f("Threshold %d", i + 1));
			configOutput(OUT_OUTPUT + i, string::f("Comparator %d", i + 1));
		}
		configOutput(AND_OUTPUT, "AND of connected comparators");
		configOutput(OR_OUTPUT, "OR of connected comparators");
		configOutput(XOR_OUTPUT, "XOR of connected comparators");
		initTaps();
	}

	std::string cmp(Builder& b, int i) {
		return b.shared(this, string::f("c%d", i), "float", [&]() {
			return "step(" + b.par(this, THRESH_PARAM + i) + " + " + b.in(this, CV_INPUT + i) + ", " + b.in(this, IN_INPUT + i) + ")";
		});
	}

	std::string emit(Builder& b, int o) override {
		if (o < AND_OUTPUT)
			return cmp(b, clamp(o, 0, 2));
		std::vector<std::string> c;
		for (int i = 0; i < 3; i++) {
			if (b.isConnected(this, IN_INPUT + i))
				c.push_back(cmp(b, i));
		}
		if (c.empty())
			return "0.0";
		std::string s = c[0];
		for (size_t i = 1; i < c.size(); i++) {
			if (o == AND_OUTPUT)
				s = "min(" + s + ", " + c[i] + ")";
			else if (o == OR_OUTPUT)
				s = "max(" + s + ", " + c[i] + ")";
			else
				s = "abs(" + s + " - " + c[i] + ")";
		}
		return s;
	}
};

struct CompareWidget : TheiaWidget {
	CompareWidget(Compare* module) {
		begin(module, 8, "COMPARE", ACC_SHAPE);
		for (int i = 0; i < 3; i++) {
			float y = 28.f + 24.f * i;
			smallKnob(colM(0, 4), y, Compare::THRESH_PARAM + i, "THR");
			in(colM(1, 4), y, Compare::CV_INPUT + i, "CV");
			in(colM(2, 4), y, Compare::IN_INPUT + i, "IN");
			out(colM(3, 4), y, Compare::OUT_OUTPUT + i, "OUT");
		}
		divider(90.f);
		out(col(0, 3), 104.f, Compare::AND_OUTPUT, "AND");
		out(col(1, 3), 104.f, Compare::OR_OUTPUT, "OR");
		out(col(2, 3), 104.f, Compare::XOR_OUTPUT, "XOR");
	}
};

Model* modelCompare = createModel<Compare, CompareWidget>("Compare");

// ---------------------------------------------------------------- Poster (triple posterizer)

struct Poster : TheiaModule {
	enum ParamId { LEVELS_PARAM, PARAMS_LEN };
	enum InputId { CV_INPUT, IN_INPUT, INPUTS_LEN = IN_INPUT + 3 };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN = OUT_OUTPUT + 3 };
	enum { THEIA_ENUMS_END };

	Poster() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(LEVELS_PARAM, 2.f, 8.f, 4.f, "Levels");
		getParamQuantity(LEVELS_PARAM)->snapEnabled = true;
		configInput(CV_INPUT, "Levels");
		for (int i = 0; i < 3; i++) {
			configInput(IN_INPUT + i, string::f("Signal %d", i + 1));
			configOutput(OUT_OUTPUT + i, string::f("Posterized %d", i + 1));
		}
		for (int i = 0; i < 3; i++)
			configBypass(IN_INPUT + i, OUT_OUTPUT + i);
		rgbIn(IN_INPUT, IN_INPUT + 1, IN_INPUT + 2);
		rgbOut(OUT_OUTPUT, OUT_OUTPUT + 1, OUT_OUTPUT + 2);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int i = clamp(o, 0, 2);
		std::string n = b.shared(this, "n", "float", [&]() {
			return "clamp(floor(" + b.par(this, LEVELS_PARAM) + " + 6.0 * " + b.in(this, CV_INPUT) + " + 0.5), 2.0, 16.0)";
		});
		return "min(floor(clamp(" + b.in(this, IN_INPUT + i) + ", 0.0, 1.0) * " + n + "), " + n + " - 1.0) / (" + n + " - 1.0)";
	}
};

struct PosterWidget : TheiaWidget {
	PosterWidget(Poster* module) {
		begin(module, 8, "POSTER", ACC_SHAPE);
		knob(col(0, 2), 27.f, Poster::LEVELS_PARAM, "LEVELS");
		in(col(1, 2), 27.f, Poster::CV_INPUT, "CV", BIG_DY);
		divider(40.f);
		for (int i = 0; i < 3; i++) {
			float y = 56.f + 22.f * i;
			in(col(0, 2), y, Poster::IN_INPUT + i, "IN");
			out(col(1, 2), y, Poster::OUT_OUTPUT + i, "OUT");
		}
	}
};

Model* modelPoster = createModel<Poster, PosterWidget>("Poster");

// ---------------------------------------------------------------- Rectify (full-wave rectifier / 2:1 mixer)

struct Rectify : TheiaModule {
	enum ParamId { PARAMS_LEN };
	enum InputId { A_INPUT, B_INPUT = A_INPUT + 3, INPUTS_LEN = B_INPUT + 3 };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN = OUT_OUTPUT + 3 };
	enum { THEIA_ENUMS_END };

	Rectify() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < 3; i++) {
			configInput(A_INPUT + i, string::f("A %d", i + 1));
			configInput(B_INPUT + i, string::f("B %d", i + 1));
			configOutput(OUT_OUTPUT + i, string::f("Rectified A+B %d", i + 1));
		}
		for (int i = 0; i < 3; i++)
			configBypass(A_INPUT + i, OUT_OUTPUT + i);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int i = clamp(o, 0, 2);
		return "abs(2.0 * (" + b.in(this, A_INPUT + i) + " + " + b.in(this, B_INPUT + i) + ") - 1.0)";
	}
};

struct RectifyWidget : TheiaWidget {
	RectifyWidget(Rectify* module) {
		begin(module, 8, "RECTIFY", ACC_SHAPE);
		for (int i = 0; i < 3; i++) {
			float y = 32.f + 30.f * i;
			in(col(0, 3), y, Rectify::A_INPUT + i, "A");
			in(col(1, 3), y, Rectify::B_INPUT + i, "B");
			out(col(2, 3), y, Rectify::OUT_OUTPUT + i, "OUT");
		}
	}
};

Model* modelRectify = createModel<Rectify, RectifyWidget>("Rectify");

// ---------------------------------------------------------------- ProcAmp (RGB processing amplifier)

struct ProcAmp : TheiaModule {
	enum ParamId { BRIGHT_PARAM, CONTRAST_PARAM, SAT_PARAM, HUE_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, BRIGHT_INPUT, CONTRAST_INPUT, SAT_INPUT, HUE_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	ProcAmp() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(BRIGHT_PARAM, -1.f, 1.f, 0.f, "Brightness");
		configParam(CONTRAST_PARAM, 0.f, 2.f, 1.f, "Contrast");
		configParam(SAT_PARAM, 0.f, 2.f, 1.f, "Saturation");
		configParam(HUE_PARAM, -180.f, 180.f, 0.f, "Hue", " deg");
		configInput(R_INPUT, "Red");
		configInput(G_INPUT, "Green");
		configInput(B_INPUT, "Blue");
		configInput(BRIGHT_INPUT, "Brightness");
		configInput(CONTRAST_INPUT, "Contrast");
		configInput(SAT_INPUT, "Saturation");
		configInput(HUE_INPUT, "Hue (5 V = full turn)");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		configBypass(R_INPUT, R_OUTPUT);
		configBypass(G_INPUT, G_OUTPUT);
		configBypass(B_INPUT, B_OUTPUT);
		rgbIn(R_INPUT, G_INPUT, B_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string c = b.shared(this, "c", "vec3", [&]() {
			return "procamp(vec3(" + b.in(this, R_INPUT) + ", " + b.in(this, G_INPUT) + ", " + b.in(this, B_INPUT) + "), "
				+ b.par(this, BRIGHT_PARAM) + " + " + b.in(this, BRIGHT_INPUT) + ", "
				+ b.par(this, CONTRAST_PARAM) + " + " + b.in(this, CONTRAST_INPUT) + ", "
				+ b.par(this, SAT_PARAM) + " + " + b.in(this, SAT_INPUT) + ", "
				+ "0.0174532925 * " + b.par(this, HUE_PARAM) + " + 6.2831853 * " + b.in(this, HUE_INPUT) + ")";
		});
		static const char* ch[3] = {".r", ".g", ".b"};
		return c + ch[clamp(o, 0, 2)];
	}
};

struct ProcAmpWidget : TheiaWidget {
	ProcAmpWidget(ProcAmp* module) {
		begin(module, 10, "PROC AMP", ACC_COL);
		smallKnob(col(0, 4), 26.f, ProcAmp::BRIGHT_PARAM, "BRIGHT");
		smallKnob(col(1, 4), 26.f, ProcAmp::CONTRAST_PARAM, "CONTR");
		smallKnob(col(2, 4), 26.f, ProcAmp::SAT_PARAM, "SAT");
		smallKnob(col(3, 4), 26.f, ProcAmp::HUE_PARAM, "HUE");
		in(col(0, 4), 44.f, ProcAmp::BRIGHT_INPUT, "CV");
		in(col(1, 4), 44.f, ProcAmp::CONTRAST_INPUT, "CV");
		in(col(2, 4), 44.f, ProcAmp::SAT_INPUT, "CV");
		in(col(3, 4), 44.f, ProcAmp::HUE_INPUT, "CV");
		divider(54.f);
		in(col(0, 3), 70.f, ProcAmp::R_INPUT, "R IN");
		in(col(1, 3), 70.f, ProcAmp::G_INPUT, "G IN");
		in(col(2, 3), 70.f, ProcAmp::B_INPUT, "B IN");
		out(col(0, 3), 100.f, ProcAmp::R_OUTPUT, "R");
		out(col(1, 3), 100.f, ProcAmp::G_OUTPUT, "G");
		out(col(2, 3), 100.f, ProcAmp::B_OUTPUT, "B");
	}
};

Model* modelProcAmp = createModel<ProcAmp, ProcAmpWidget>("ProcAmp");

// ---------------------------------------------------------------- Component (RGB <-> YPbPr)

struct Component : TheiaModule {
	enum ParamId { PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, Y_INPUT, PB_INPUT, PR_INPUT, INPUTS_LEN };
	enum OutputId { Y_OUTPUT, PB_OUTPUT, PR_OUTPUT, R_OUTPUT, G_OUTPUT, B_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Component() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configInput(R_INPUT, "Red");
		configInput(G_INPUT, "Green");
		configInput(B_INPUT, "Blue");
		configInput(Y_INPUT, "Luma");
		configInput(PB_INPUT, "Pb (bipolar)");
		configInput(PR_INPUT, "Pr (bipolar)");
		configOutput(Y_OUTPUT, "Luma");
		configOutput(PB_OUTPUT, "Pb (bipolar)");
		configOutput(PR_OUTPUT, "Pr (bipolar)");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		rgbIn(R_INPUT, G_INPUT, B_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		static const char* ch[3] = {".x", ".y", ".z"};
		if (o <= PR_OUTPUT) {
			std::string c = b.shared(this, "enc", "vec3", [&]() {
				return "rgb2ypp(vec3(" + b.in(this, R_INPUT) + ", " + b.in(this, G_INPUT) + ", " + b.in(this, B_INPUT) + "))";
			});
			return c + ch[clamp(o, 0, 2)];
		}
		std::string c = b.shared(this, "dec", "vec3", [&]() {
			return "ypp2rgb(vec3(" + b.in(this, Y_INPUT) + ", " + b.in(this, PB_INPUT) + ", " + b.in(this, PR_INPUT) + "))";
		});
		return c + ch[clamp(o - R_OUTPUT, 0, 2)];
	}
};

struct ComponentWidget : TheiaWidget {
	ComponentWidget(Component* module) {
		begin(module, 8, "COMPONENT", ACC_COL);
		label(col(0, 1), 15.5f, "RGB > YPbPr", 6.5f, COL_DIM);
		in(col(0, 3), 27.f, Component::R_INPUT, "R");
		in(col(1, 3), 27.f, Component::G_INPUT, "G");
		in(col(2, 3), 27.f, Component::B_INPUT, "B");
		out(col(0, 3), 46.f, Component::Y_OUTPUT, "Y");
		out(col(1, 3), 46.f, Component::PB_OUTPUT, "Pb");
		out(col(2, 3), 46.f, Component::PR_OUTPUT, "Pr");
		divider(58.f);
		label(col(0, 1), 62.f, "YPbPr > RGB", 6.5f, COL_DIM);
		in(col(0, 3), 74.f, Component::Y_INPUT, "Y");
		in(col(1, 3), 74.f, Component::PB_INPUT, "Pb");
		in(col(2, 3), 74.f, Component::PR_INPUT, "Pr");
		out(col(0, 3), 94.f, Component::R_OUTPUT, "R");
		out(col(1, 3), 94.f, Component::G_OUTPUT, "G");
		out(col(2, 3), 94.f, Component::B_OUTPUT, "B");
	}
};

Model* modelComponent = createModel<Component, ComponentWidget>("Component");

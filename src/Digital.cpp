#include "Theia.hpp"
#include "Widgets.hpp"

using namespace theia;

#define THEIA_ENUMS_END LIGHTS_LEN = 0

/*
Sequential logic in a shader. A counter or flip-flop at pixel x depends on every clock edge
to its left, so these modules walk along the line (or column) in SCAN_STEPS samples up to the
current pixel and replay the clock. That gives the logic a resolution of 1/SCAN_STEPS of the
picture. The clock and data inputs are first drawn into the module's picture memory as on/off
values, and the walk reads that: SCAN_STEPS texture reads per pixel, however large the patch that
feeds the clock is. The logic therefore sees its inputs as they were one frame ago.
*/

/** For emitBuffer(): an input as on/off, taken at the walk's own sample point nearest to each pixel, so
that the walk finds exactly what it would have found by evaluating the input itself. */
std::string scanInput(Builder& b, TheiaModule* m, int input, const std::string& axis) {
	if (!b.isConnected(m, input))
		return "0.0";
	std::string n = string::f("%d.0", b.scanSteps);
	std::string q = b.shared(m, "snap" + axis, "vec2", [&]() {
		return "mix(vec2((floor(p.x * " + n + ") + 0.5) / " + n + ", p.y), vec2(p.x, (floor(p.y * " + n + ") + 0.5) / " + n + "), " + axis + ")";
	});
	return "step(0.5, " + b.func(m, input) + "(" + q + "))";
}

/** The module's stored inputs as `vec4 f(vec2 p)`. */
std::string scanMemory(Builder& b, TheiaModule* m) {
	std::string s = b.bufferSampler(m);
	std::string n = string::f("mem%d", b.counter++);
	b.funcDecl += "vec4 " + n + "(vec2 q) { return texture2D(" + s + ", vec2(q.x, 1.0 - q.y)); }\n";
	return n;
}

/** Emits the scan loop over the stored inputs `mem`; `clk` picks the clock from the sample `m`.
Inside `body`, `sp` is the sample position, `m` the stored inputs there and `e` is 1.0 on a rising clock edge. */
void scanLoop(Builder& b, const std::string& mem, const std::string& clk, const std::string& axis, const std::string& body) {
	int id = b.counter++;
	b.cost += 0.25 * b.scanSteps;
	std::string s = string::f("  float pc%d = 0.0;\n  float lim%d = mix(p.x, p.y, ", id, id) + axis + ");\n";
	s += string::f("  for (int i = 0; i < %d; i++) {\n    float sx = (float(i) + 0.5) / %d.0;\n    if (sx > lim%d) break;\n", b.scanSteps, b.scanSteps, id);
	s += "    vec2 sp = mix(vec2(sx, p.y), vec2(p.x, sx), " + axis + ");\n";
	s += "    vec4 m = " + mem + "(sp);\n    float c = step(0.5, " + clk + ");\n";
	s += string::f("    float e = c * (1.0 - pc%d);\n", id) + body + string::f("    pc%d = c;\n  }\n", id);
	b.raw(s);
}

static void axisSwitch(TheiaWidget* w, float x, float y, int param) {
	w->sw2(x, y, param, "V");
	w->label(x, y + 6.f, "H", 7.5f);
	w->label(x - 7.f, y, "SCAN", 6.f, COL_DIM);
}

// ---------------------------------------------------------------- Logic (two-input gates)

struct Logic : TheiaModule {
	enum ParamId { PARAMS_LEN };
	enum InputId { A_INPUT, B_INPUT, INPUTS_LEN };
	enum OutputId { AND_OUTPUT, OR_OUTPUT, XOR_OUTPUT, NAND_OUTPUT, NOR_OUTPUT, XNOR_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Logic() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configInput(A_INPUT, "A (high above 2.5 V)");
		configInput(B_INPUT, "B (high above 2.5 V)");
		static const char* names[6] = {"AND", "OR", "XOR", "NAND", "NOR", "XNOR"};
		for (int i = 0; i < 6; i++)
			configOutput(i, names[i]);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		std::string a = b.shared(this, "a", "float", [&]() { return "step(0.5, " + b.in(this, A_INPUT) + ")"; });
		std::string c = b.shared(this, "b", "float", [&]() { return "step(0.5, " + b.in(this, B_INPUT) + ")"; });
		switch (o) {
			case AND_OUTPUT: return a + " * " + c;
			case OR_OUTPUT: return "max(" + a + ", " + c + ")";
			case XOR_OUTPUT: return "abs(" + a + " - " + c + ")";
			case NAND_OUTPUT: return "1.0 - " + a + " * " + c;
			case NOR_OUTPUT: return "1.0 - max(" + a + ", " + c + ")";
			default: return "1.0 - abs(" + a + " - " + c + ")";
		}
	}
};

struct LogicWidget : TheiaWidget {
	LogicWidget(Logic* module) {
		begin(module, 6, "LOGIC", ACC_LOGIC);
		in(col(0, 2), 28.f, Logic::A_INPUT, "A");
		in(col(1, 2), 28.f, Logic::B_INPUT, "B");
		divider(38.f);
		out(col(0, 2), 54.f, Logic::AND_OUTPUT, "AND");
		out(col(1, 2), 54.f, Logic::NAND_OUTPUT, "NAND");
		out(col(0, 2), 76.f, Logic::OR_OUTPUT, "OR");
		out(col(1, 2), 76.f, Logic::NOR_OUTPUT, "NOR");
		out(col(0, 2), 98.f, Logic::XOR_OUTPUT, "XOR");
		out(col(1, 2), 98.f, Logic::XNOR_OUTPUT, "XNOR");
	}
};

Model* modelLogic = createModel<Logic, LogicWidget>("Logic");

// ---------------------------------------------------------------- Counter (4-bit up/down)

struct Counter : TheiaModule {
	enum ParamId { DIR_PARAM, AXIS_PARAM, PARAMS_LEN };
	enum InputId { CLK_INPUT, RESET_INPUT, INPUTS_LEN };
	enum OutputId { B8_OUTPUT, B4_OUTPUT, B2_OUTPUT, B1_OUTPUT, STEP_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Counter() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(DIR_PARAM, 0.f, 1.f, 0.f, "Direction", {"Up", "Down"});
		configSwitch(AXIS_PARAM, 0.f, 1.f, 0.f, "Counts along", {"Each line (left to right)", "Each column (top to bottom)"});
		configInput(CLK_INPUT, "Clock");
		configInput(RESET_INPUT, "Reset (holds the count at zero while high)");
		configOutput(B8_OUTPUT, "Bit 8");
		configOutput(B4_OUTPUT, "Bit 4");
		configOutput(B2_OUTPUT, "Bit 2");
		configOutput(B1_OUTPUT, "Bit 1");
		configOutput(STEP_OUTPUT, "Count as a 16-level staircase");
		initTaps();
	}

	bool hasBuffer() override {
		return inputs[CLK_INPUT].isConnected();
	}
	std::string emitBuffer(Builder& b) override {
		return "vec3(" + scanInput(b, this, CLK_INPUT, b.par(this, AXIS_PARAM)) + ", " + scanInput(b, this, RESET_INPUT, b.par(this, AXIS_PARAM)) + ", 0.0)";
	}

	std::string emit(Builder& b, int o) override {
		if (!b.isConnected(this, CLK_INPUT))
			return "0.0";
		std::string v = b.shared(this, "v", "float", [&]() {
			std::string mem = scanMemory(b, this);
			std::string n = b.tmp("0.0");
			std::string body = "    " + n + " += e;\n";
			if (b.isConnected(this, RESET_INPUT))
				body += "    " + n + " *= 1.0 - step(0.5, m.g);\n";
			scanLoop(b, mem, "m.r", b.par(this, AXIS_PARAM), body);
			return "mix(mod(" + n + ", 16.0), mod(16.0 - mod(" + n + ", 16.0), 16.0), " + b.par(this, DIR_PARAM) + ")";
		});
		switch (o) {
			case B8_OUTPUT: return "step(7.5, " + v + ")";
			case B4_OUTPUT: return "step(3.5, mod(" + v + ", 8.0))";
			case B2_OUTPUT: return "step(1.5, mod(" + v + ", 4.0))";
			case B1_OUTPUT: return "step(0.5, mod(" + v + ", 2.0))";
			default: return v + " / 15.0";
		}
	}
};

struct CounterWidget : TheiaWidget {
	CounterWidget(Counter* module) {
		begin(module, 8, "COUNTER", ACC_LOGIC);
		sw2(col(0, 2), 26.f, Counter::DIR_PARAM, "DOWN");
		label(col(0, 2), 32.f, "UP", 7.5f);
		axisSwitch(this, col(1, 2), 26.f, Counter::AXIS_PARAM);
		in(col(0, 2), 50.f, Counter::CLK_INPUT, "CLOCK");
		in(col(1, 2), 50.f, Counter::RESET_INPUT, "RESET");
		divider(60.f);
		out(colM(0, 4), 76.f, Counter::B8_OUTPUT, "8");
		out(colM(1, 4), 76.f, Counter::B4_OUTPUT, "4");
		out(colM(2, 4), 76.f, Counter::B2_OUTPUT, "2");
		out(colM(3, 4), 76.f, Counter::B1_OUTPUT, "1");
		out(col(0, 1), 100.f, Counter::STEP_OUTPUT, "STAIRS");
	}
};

Model* modelCounter = createModel<Counter, CounterWidget>("Counter");

// ---------------------------------------------------------------- Shift (4-bit shift register)

struct Shift : TheiaModule {
	enum ParamId { AXIS_PARAM, PARAMS_LEN };
	enum InputId { CLK_INPUT, DATA_INPUT, INPUTS_LEN };
	enum OutputId { Q1_OUTPUT, Q2_OUTPUT, Q3_OUTPUT, Q4_OUTPUT, MIX_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Shift() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(AXIS_PARAM, 0.f, 1.f, 0.f, "Shifts along", {"Each line (left to right)", "Each column (top to bottom)"});
		configInput(CLK_INPUT, "Clock");
		configInput(DATA_INPUT, "Data");
		configOutput(Q1_OUTPUT, "Stage 1 (data, one clock late)");
		configOutput(Q2_OUTPUT, "Stage 2");
		configOutput(Q3_OUTPUT, "Stage 3");
		configOutput(Q4_OUTPUT, "Stage 4");
		configOutput(MIX_OUTPUT, "All four stages as a 16-level signal");
		initTaps();
	}

	bool hasBuffer() override {
		return inputs[CLK_INPUT].isConnected();
	}
	std::string emitBuffer(Builder& b) override {
		return "vec3(" + scanInput(b, this, CLK_INPUT, b.par(this, AXIS_PARAM)) + ", " + scanInput(b, this, DATA_INPUT, b.par(this, AXIS_PARAM)) + ", 0.0)";
	}

	std::string emit(Builder& b, int o) override {
		if (!b.isConnected(this, CLK_INPUT))
			return "0.0";
		std::string q = b.shared(this, "q", "vec4", [&]() {
			std::string mem = scanMemory(b, this);
			std::string st = b.tmp("vec4(0.0)", "vec4");
			scanLoop(b, mem, "m.r", b.par(this, AXIS_PARAM), "    " + st + " = mix(" + st + ", vec4(step(0.5, m.g), " + st + ".xyz), e);\n");
			return st;
		});
		static const char* ch[4] = {".x", ".y", ".z", ".w"};
		if (o == MIX_OUTPUT)
			return "dot(" + q + ", vec4(8.0, 4.0, 2.0, 1.0)) / 15.0";
		return q + ch[clamp(o, 0, 3)];
	}
};

struct ShiftWidget : TheiaWidget {
	ShiftWidget(Shift* module) {
		begin(module, 8, "SHIFT", ACC_LOGIC);
		axisSwitch(this, col(0, 1), 26.f, Shift::AXIS_PARAM);
		in(col(0, 2), 50.f, Shift::CLK_INPUT, "CLOCK");
		in(col(1, 2), 50.f, Shift::DATA_INPUT, "DATA");
		divider(60.f);
		out(colM(0, 4), 76.f, Shift::Q1_OUTPUT, "1");
		out(colM(1, 4), 76.f, Shift::Q2_OUTPUT, "2");
		out(colM(2, 4), 76.f, Shift::Q3_OUTPUT, "3");
		out(colM(3, 4), 76.f, Shift::Q4_OUTPUT, "4");
		out(col(0, 1), 100.f, Shift::MIX_OUTPUT, "MIX");
	}
};

Model* modelShift = createModel<Shift, ShiftWidget>("Shift");

// ---------------------------------------------------------------- Latch (triple D flip-flop, shared clock)

struct Latch : TheiaModule {
	enum ParamId { AXIS_PARAM, PARAMS_LEN };
	enum InputId { CLK_INPUT, D_INPUT, INPUTS_LEN = D_INPUT + 3 };
	enum OutputId { Q_OUTPUT, NQ_OUTPUT = Q_OUTPUT + 3, OUTPUTS_LEN = NQ_OUTPUT + 3 };
	enum { THEIA_ENUMS_END };

	Latch() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(AXIS_PARAM, 0.f, 1.f, 0.f, "Clocks along", {"Each line (left to right)", "Each column (top to bottom)"});
		configInput(CLK_INPUT, "Clock");
		for (int i = 0; i < 3; i++) {
			configInput(D_INPUT + i, string::f("Data %d", i + 1));
			configOutput(Q_OUTPUT + i, string::f("Q %d (data held from the last clock edge)", i + 1));
			configOutput(NQ_OUTPUT + i, string::f("Inverted Q %d", i + 1));
		}
		initTaps();
	}

	bool hasBuffer() override {
		return inputs[CLK_INPUT].isConnected();
	}
	std::string emitBuffer(Builder& b) override {
		return "vec3(" + scanInput(b, this, CLK_INPUT, b.par(this, AXIS_PARAM)) + ", " + scanInput(b, this, D_INPUT, b.par(this, AXIS_PARAM)) + ", " + scanInput(b, this, D_INPUT + 1, b.par(this, AXIS_PARAM)) + ")";
	}
	std::string emitBufferAlpha(Builder& b) override {
		return scanInput(b, this, D_INPUT + 2, b.par(this, AXIS_PARAM));
	}

	std::string emit(Builder& b, int o) override {
		if (!b.isConnected(this, CLK_INPUT))
			return "0.0";
		std::string q = b.shared(this, "q", "vec3", [&]() {
			std::string mem = scanMemory(b, this);
			std::string st = b.tmp("vec3(0.0)", "vec3");
			scanLoop(b, mem, "m.r", b.par(this, AXIS_PARAM), "    " + st + " = mix(" + st + ", step(vec3(0.5), m.gba), e);\n");
			return st;
		});
		static const char* ch[3] = {".x", ".y", ".z"};
		if (o >= NQ_OUTPUT)
			return "1.0 - " + q + ch[clamp(o - NQ_OUTPUT, 0, 2)];
		return q + ch[clamp(o, 0, 2)];
	}
};

struct LatchWidget : TheiaWidget {
	LatchWidget(Latch* module) {
		begin(module, 8, "LATCH", ACC_LOGIC);
		in(col(0, 3), 27.f, Latch::CLK_INPUT, "CLOCK");
		axisSwitch(this, col(2, 3), 27.f, Latch::AXIS_PARAM);
		divider(38.f);
		for (int i = 0; i < 3; i++) {
			float y = 54.f + 22.f * i;
			in(col(0, 3), y, Latch::D_INPUT + i, "D");
			out(col(1, 3), y, Latch::Q_OUTPUT + i, "Q");
			out(col(2, 3), y, Latch::NQ_OUTPUT + i, "NOT");
		}
	}
};

Model* modelLatch = createModel<Latch, LatchWidget>("Latch");

// ---------------------------------------------------------------- Grid (low-resolution bit-pattern instrument)

struct Grid : TheiaModule {
	enum ParamId { CELLS_PARAM, PATTERN_PARAM, BITS_PARAM, SPEED_PARAM, PARAMS_LEN };
	enum InputId { X_INPUT, Y_INPUT, CELLS_INPUT, PATTERN_INPUT, BITS_INPUT, SPEED_INPUT, INPUTS_LEN };
	enum OutputId { X_OUTPUT, Y_OUTPUT, LEVEL_OUTPUT, B4_OUTPUT, B2_OUTPUT, B1_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	double tAcc = 0.0;
	int64_t last = -1;
	float ut = 0.f;

	Grid() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(CELLS_PARAM, 1.f, 7.3f, 5.f, "Cells across", "", 2.f);
		configSwitch(PATTERN_PARAM, 0.f, 7.f, 0.f, "Pattern", {"X xor Y", "X and Y", "X or Y", "X times Y", "X xor Y, counting", "Rings (X squared + Y squared)", "(X + count) and Y", "3X xor (5Y + count)"});
		configParam(BITS_PARAM, 0.f, 5.f, 3.f, "Lowest of the three bits sent to the bit outputs");
		getParamQuantity(BITS_PARAM)->snapEnabled = true;
		configParam(SPEED_PARAM, -1.f, 1.f, 0.3f, "Count speed");
		configInput(X_INPUT, "Horizontal ramp (optional, replaces the built-in one)");
		configInput(Y_INPUT, "Vertical ramp (optional, replaces the built-in one)");
		configInput(CELLS_INPUT, "Cells across");
		configInput(PATTERN_INPUT, "Pattern (CV, 5 V spans all eight)");
		configInput(BITS_INPUT, "Bit select (CV, 1 V per step)");
		configInput(SPEED_INPUT, "Count speed (CV)");
		configOutput(X_OUTPUT, "Stepped horizontal ramp");
		configOutput(Y_OUTPUT, "Stepped vertical ramp");
		configOutput(LEVEL_OUTPUT, "Pattern value, 256 levels");
		configOutput(B4_OUTPUT, "Pattern bit (upper)");
		configOutput(B2_OUTPUT, "Pattern bit (middle)");
		configOutput(B1_OUTPUT, "Pattern bit (lower)");
		initTaps();
	}

	void frame(const FrameInfo& fi) override {
		if (last >= 0 && fi.frame != last) {
			float k = clamp(params[SPEED_PARAM].getValue() + 0.2f * cvVoltage(SPEED_INPUT), -1.5f, 1.5f);
			// up to 60 counts per second
			tAcc += double(fi.frame - last) / fi.fps * 60.0 * k * std::fabs(k);
			tAcc -= 256.0 * std::floor(tAcc / 256.0);
		}
		last = fi.frame;
		ut = (float) std::floor(tAcc);
	}

	std::string emit(Builder& b, int o) override {
		// integer cell coordinates
		std::string n = b.shared(this, "n", "vec2", [&]() {
			std::string cx = b.tmp("clamp(floor(exp2(" + b.par(this, CELLS_PARAM) + " + 4.0 * " + b.in(this, CELLS_INPUT) + ")), 2.0, 255.0)");
			return "vec2(" + cx + ", max(floor(" + cx + " * uRes.y / uRes.x + 0.5), 1.0))";
		});
		std::string g = b.shared(this, "g", "vec2", [&]() {
			return "min(floor(clamp(vec2(" + b.in(this, X_INPUT, "p.x") + ", " + b.in(this, Y_INPUT, "p.y") + "), 0.0, 1.0) * " + n + "), " + n + " - 1.0)";
		});
		if (o == X_OUTPUT)
			return "(" + g + ".x + 0.5) / " + n + ".x";
		if (o == Y_OUTPUT)
			return "(" + g + ".y + 0.5) / " + n + ".y";
		std::string v = b.shared(this, "v", "float", [&]() {
			std::string pt = b.uni([this]() { return clamp(std::round(params[PATTERN_PARAM].getValue() + 1.4f * cvVoltage(PATTERN_INPUT)), 0.f, 7.f); });
			std::string t = b.uni([this]() { return ut; });
			std::string x = g + ".x", y = g + ".y";
			std::string e = b.tmp("0.0");
			b.raw("  if (" + pt + " < 0.5) " + e + " = bitop(" + x + ", " + y + ", 0.0);\n"
				"  else if (" + pt + " < 1.5) " + e + " = bitop(" + x + ", " + y + ", 1.0);\n"
				"  else if (" + pt + " < 2.5) " + e + " = bitop(" + x + ", " + y + ", 2.0);\n"
				"  else if (" + pt + " < 3.5) " + e + " = " + x + " * " + y + ";\n"
				"  else if (" + pt + " < 4.5) " + e + " = bitop(" + x + ", " + y + ", 0.0) + " + t + ";\n"
				"  else if (" + pt + " < 5.5) " + e + " = " + x + " * " + x + " + " + y + " * " + y + " + " + t + ";\n"
				"  else if (" + pt + " < 6.5) " + e + " = bitop(mod(" + x + " + " + t + ", 256.0), " + y + ", 1.0);\n"
				"  else " + e + " = bitop(mod(3.0 * " + x + ", 256.0), mod(5.0 * " + y + " + " + t + ", 256.0), 0.0);\n");
			return "floor(mod(" + e + " + 0.5, 256.0))";
		});
		if (o == LEVEL_OUTPUT)
			return v + " / 255.0";
		int k = (o == B4_OUTPUT) ? 2 : (o == B2_OUTPUT ? 1 : 0);
		std::string bs = b.uni([this]() { return clamp(std::round(params[BITS_PARAM].getValue() + cvVoltage(BITS_INPUT)), 0.f, 5.f); });
		return "bitAt(" + v + ", " + bs + string::f(" + %d.0)", k);
	}
};

struct GridWidget : TheiaWidget {
	GridWidget(Grid* module) {
		begin(module, 10, "GRID", ACC_GEN);
		smallKnob(col(0, 4), 26.f, Grid::CELLS_PARAM, "CELLS");
		smallKnob(col(1, 4), 26.f, Grid::PATTERN_PARAM, "PATT");
		smallKnob(col(2, 4), 26.f, Grid::BITS_PARAM, "BITS");
		smallKnob(col(3, 4), 26.f, Grid::SPEED_PARAM, "SPEED");
		in(col(0, 4), 42.f, Grid::CELLS_INPUT, "");
		in(col(1, 4), 42.f, Grid::PATTERN_INPUT, "");
		in(col(2, 4), 42.f, Grid::BITS_INPUT, "");
		in(col(3, 4), 42.f, Grid::SPEED_INPUT, "");
		in(col(0, 2), 62.f, Grid::X_INPUT, "X IN");
		in(col(1, 2), 62.f, Grid::Y_INPUT, "Y IN");
		divider(72.f);
		out(col(0, 3), 87.f, Grid::X_OUTPUT, "X");
		out(col(1, 3), 87.f, Grid::Y_OUTPUT, "Y");
		out(col(2, 3), 87.f, Grid::LEVEL_OUTPUT, "LEVEL");
		out(col(0, 3), 106.f, Grid::B4_OUTPUT, "BIT C");
		out(col(1, 3), 106.f, Grid::B2_OUTPUT, "BIT B");
		out(col(2, 3), 106.f, Grid::B1_OUTPUT, "BIT A");
	}
};

Model* modelGrid = createModel<Grid, GridWidget>("Grid");

// ---------------------------------------------------------------- Store (frame buffer: hold, paint, trails, mosaic)

struct Store : TheiaModule {
	enum ParamId { PERSIST_PARAM, MOSAIC_PARAM, SCROLLX_PARAM, SCROLLY_PARAM, FREEZE_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, WRITE_INPUT, FREEZE_INPUT, PERSIST_INPUT, MOSAIC_INPUT, SCROLLX_INPUT, SCROLLY_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, LUMA_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Store() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(PERSIST_PARAM, 0.f, 1.f, 1.f, "Persistence of what is not being written (1 = held forever)");
		configParam(MOSAIC_PARAM, 0.f, 1.f, 0.f, "Mosaic (block size on playback)");
		configParam(SCROLLX_PARAM, -1.f, 1.f, 0.f, "Scroll the stored picture horizontally");
		configParam(SCROLLY_PARAM, -1.f, 1.f, 0.f, "Scroll the stored picture vertically");
		configSwitch(FREEZE_PARAM, 0.f, 1.f, 0.f, "Freeze", {"Off", "On"});
		configInput(R_INPUT, "Red (alone: monochrome)");
		configInput(G_INPUT, "Green");
		configInput(B_INPUT, "Blue");
		configInput(WRITE_INPUT, "Write key (white = store the input here; unpatched = everywhere)");
		configInput(FREEZE_INPUT, "Freeze (CV gate)");
		configInput(PERSIST_INPUT, "Persistence (CV)");
		configInput(MOSAIC_INPUT, "Mosaic");
		configInput(SCROLLX_INPUT, "Horizontal scroll (CV)");
		configInput(SCROLLY_INPUT, "Vertical scroll (CV)");
		configOutput(R_OUTPUT, "Stored red");
		configOutput(G_OUTPUT, "Stored green");
		configOutput(B_OUTPUT, "Stored blue");
		configOutput(LUMA_OUTPUT, "Stored luma");
		configBypass(R_INPUT, R_OUTPUT);
		configBypass(G_INPUT, G_OUTPUT);
		configBypass(B_INPUT, B_OUTPUT);
		rgbIn(R_INPUT, G_INPUT, B_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	float pixelScale = 1.f;
	void frame(const FrameInfo& fi) override {
		pixelScale = fi.pixelScale;
	}

	bool hasBuffer() override {
		return true;
	}

	static float scroll(float k) {
		// fraction of the picture per frame
		return 0.05f * k * k * k;
	}

	std::string emitBuffer(Builder& b) override {
		std::string self = b.bufferSampler(this);
		std::string r = b.in(this, R_INPUT);
		std::string g = r, bl = r;
		if (b.isConnected(this, G_INPUT) || b.isConnected(this, B_INPUT)) {
			g = b.in(this, G_INPUT);
			bl = b.in(this, B_INPUT);
		}
		std::string key = b.isConnected(this, WRITE_INPUT) ? "clamp(" + b.in(this, WRITE_INPUT) + ", 0.0, 1.0)" : "1.0";
		std::string frz = b.uni([this]() { return (params[FREEZE_PARAM].getValue() > 0.5f || cvVoltage(FREEZE_INPUT) > 1.f) ? 1.f : 0.f; });
		std::string keep = b.uni([this]() {
			float k = 1.f - clamp(params[PERSIST_PARAM].getValue() + 0.2f * cvVoltage(PERSIST_INPUT), 0.f, 1.f);
			return 1.f - 0.3f * k * k;
		});
		std::string dx = b.uni([this]() { return scroll(clamp(params[SCROLLX_PARAM].getValue() + 0.2f * cvVoltage(SCROLLX_INPUT), -1.f, 1.f)); });
		std::string dy = b.uni([this]() { return scroll(clamp(params[SCROLLY_PARAM].getValue() + 0.2f * cvVoltage(SCROLLY_INPUT), -1.f, 1.f)); });
		std::string old = b.tmp("texture2D(" + self + ", vUv + vec2(-" + dx + ", " + dy + ") * (1.0 - " + frz + ")).rgb", "vec3");
		return "mix(" + old + " * mix(" + keep + ", 1.0, " + frz + "), vec3(" + r + ", " + g + ", " + bl + "), " + key + " * (1.0 - " + frz + "))";
	}

	std::string emit(Builder& b, int o) override {
		std::string c = b.shared(this, "c", "vec3", [&]() {
			std::string s = b.bufferSampler(this);
			std::string m = b.tmp("clamp(" + b.par(this, MOSAIC_PARAM) + " + " + b.in(this, MOSAIC_INPUT) + ", 0.0, 1.0)");
			// block size 1..96 px
			std::string px = b.uni([this]() { return pixelScale; });
			// at zero mosaic every pixel is its own block, whatever the format
			std::string cells = b.tmp("uRes / max((1.0 + 95.0 * " + m + " * " + m + ") * mix(1.0, " + px + ", step(0.0001, " + m + ")), 1.0)", "vec2");
			std::string q = b.tmp("(floor(p * " + cells + ") + 0.5) / " + cells, "vec2");
			return "texture2D(" + s + ", vec2(" + q + ".x, 1.0 - " + q + ".y)).rgb";
		});
		switch (o) {
			case R_OUTPUT: return c + ".r";
			case G_OUTPUT: return c + ".g";
			case B_OUTPUT: return c + ".b";
			default: return "dot(" + c + ", vec3(0.299, 0.587, 0.114))";
		}
	}
};

struct StoreWidget : TheiaWidget {
	StoreWidget(Store* module) {
		begin(module, 10, "STORE", ACC_SPACE);
		smallKnob(col(0, 4), 25.f, Store::PERSIST_PARAM, "PERS");
		smallKnob(col(1, 4), 25.f, Store::MOSAIC_PARAM, "MOSAIC");
		smallKnob(col(2, 4), 25.f, Store::SCROLLX_PARAM, "SCRL X");
		smallKnob(col(3, 4), 25.f, Store::SCROLLY_PARAM, "SCRL Y");
		in(col(0, 4), 40.f, Store::PERSIST_INPUT, "");
		in(col(1, 4), 40.f, Store::MOSAIC_INPUT, "");
		in(col(2, 4), 40.f, Store::SCROLLX_INPUT, "");
		in(col(3, 4), 40.f, Store::SCROLLY_INPUT, "");
		sw2(col(1, 4), 58.f, Store::FREEZE_PARAM, "FREEZE");
		in(col(2, 4), 58.f, Store::FREEZE_INPUT, "FRZ CV");
		divider(67.f);
		in(col(0, 4), 81.f, Store::R_INPUT, "R IN");
		in(col(1, 4), 81.f, Store::G_INPUT, "G IN");
		in(col(2, 4), 81.f, Store::B_INPUT, "B IN");
		in(col(3, 4), 81.f, Store::WRITE_INPUT, "WRITE");
		out(col(0, 4), 104.f, Store::R_OUTPUT, "R");
		out(col(1, 4), 104.f, Store::G_OUTPUT, "G");
		out(col(2, 4), 104.f, Store::B_OUTPUT, "B");
		out(col(3, 4), 104.f, Store::LUMA_OUTPUT, "Y");
	}
};

Model* modelStore = createModel<Store, StoreWidget>("Store");

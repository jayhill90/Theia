#include "Theia.hpp"
#include "Widgets.hpp"

using namespace theia;

static std::string hzString(double f) {
	if (f >= 1e6)
		return string::f("%.3f MHz", f / 1e6);
	if (f >= 1e3)
		return string::f("%.3f kHz", f / 1e3);
	if (f >= 10.0)
		return string::f("%.2f Hz", f);
	return string::f("%.3f Hz", f);
}

/** knob 0..1, range 0 = LFO, 1 = frame-rate (vertical) band, 2 = line-rate (horizontal) band */
static double oscFreq(float knob, int range, float octaves) {
	static const double base[3] = {0.02, 20.0, 10000.0};
	range = clamp(range, 0, 2);
	return base[range] * std::pow(1000.0, (double) knob) * std::pow(2.0, (double) octaves);
}

static void legend3(TheiaWidget* w, float x, float y, const char* top, const char* mid, const char* bot) {
	w->label(x + 5.0f, y - 3.2f, top, 6.f, COL_DIM);
	w->label(x + 5.0f, y, mid, 6.f, COL_DIM);
	w->label(x + 5.0f, y + 3.2f, bot, 6.f, COL_DIM);
}

// ---------------------------------------------------------------- Sync

struct Sync : engine::Module, SyncSource {
	enum ParamId { FORMAT_PARAM, PARAMS_LEN };
	enum InputId { INPUTS_LEN };
	enum OutputId { FRAME_OUTPUT, VSAW_OUTPUT, FIELD_OUTPUT, VOCT_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	Sync() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		std::vector<std::string> labels;
		for (const VideoFormat& f : formats())
			labels.push_back(f.name);
		configSwitch(FORMAT_PARAM, 0.f, labels.size() - 1, 0.f, "Video format", labels);
		configOutput(FRAME_OUTPUT, "Frame pulse (CV)");
		configOutput(VSAW_OUTPUT, "Frame ramp 0-10 V (CV)");
		configOutput(FIELD_OUTPUT, "Alternate-frame gate (CV)");
		configOutput(VOCT_OUTPUT, "Frame rate as 1 V/oct pitch (CV)");
	}

	/** On for modules added new; off in patches saved before the option existed, so they keep their look. */
	bool match = true;
	bool matchPatterns() override {
		return match;
	}
	json_t* toJson() override {
		json_t* rootJ = engine::Module::toJson();
		json_object_set_new(rootJ, "theiaMatchPatterns", json_boolean(match));
		return rootJ;
	}
	void fromJson(json_t* rootJ) override {
		json_t* j = json_object_get(rootJ, "theiaMatchPatterns");
		match = j ? json_boolean_value(j) : false;
		engine::Module::fromJson(rootJ);
	}

	int formatIndex() override {
		return clamp((int) std::round(params[FORMAT_PARAM].getValue()), 0, (int) formats().size() - 1);
	}

	void process(const ProcessArgs& args) override {
		const VideoFormat& f = formats()[formatIndex()];
		double t = (double) args.frame * (double) args.sampleTime * f.fps;
		double n = std::floor(t);
		double ph = t - n;
		outputs[FRAME_OUTPUT].setVoltage(ph < 0.1 ? 10.f : 0.f);
		outputs[VSAW_OUTPUT].setVoltage(10.f * (float) ph);
		outputs[FIELD_OUTPUT].setVoltage((((int64_t) n) & 1) ? 10.f : 0.f);
		// matched formats draw the last 1/60 s of a signal: at 30 fps an oscillator needs two cycles per frame to look the same
		double pitch = match ? f.fps * std::round(60.0 / f.fps) : f.fps;
		outputs[VOCT_OUTPUT].setVoltage((float) std::log2(pitch / (double) dsp::FREQ_C4));
	}
};

struct SyncWidget : TheiaWidget {
	SyncWidget(Sync* module) {
		begin(module, 6, "SYNC", ACC_SYS);
		TextDisplay* d1 = createWidget<TextDisplay>(mm2px(Vec(2.f, 13.f)));
		d1->box.size = mm2px(Vec(W - 4.f, 6.f));
		d1->color = ACC_SYS;
		d1->text = [module]() {
			const VideoFormat& f = formats()[module ? module->formatIndex() : 0];
			return string::f("%dx%d", f.w, f.h);
		};
		addChild(d1);
		TextDisplay* d2 = createWidget<TextDisplay>(mm2px(Vec(2.f, 20.f)));
		d2->box.size = mm2px(Vec(W - 4.f, 6.f));
		d2->color = ACC_SYS;
		d2->text = [module]() {
			const VideoFormat& f = formats()[module ? module->formatIndex() : 0];
			return string::f("%.2f fps", f.fps);
		};
		addChild(d2);
		knob(col(0, 1), 44.f, Sync::FORMAT_PARAM, "FORMAT");
		divider(58.f);
		label(col(0, 1), 62.f, "CV OUT", 6.5f, COL_DIM);
		out(col(0, 2), 78.f, Sync::FRAME_OUTPUT, "FRAME");
		out(col(1, 2), 78.f, Sync::VSAW_OUTPUT, "RAMP");
		out(col(0, 2), 100.f, Sync::FIELD_OUTPUT, "FIELD");
		out(col(1, 2), 100.f, Sync::VOCT_OUTPUT, "V/OCT");
	}

	void appendContextMenu(ui::Menu* menu) override {
		Sync* m = dynamic_cast<Sync*>(module);
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createBoolPtrMenuItem("Patterns look the same in every format", "", &m->match));
	}
};

Model* modelSync = createModel<Sync, SyncWidget>("Sync");

// ---------------------------------------------------------------- Ramps

struct Ramps : TheiaModule {
	enum ParamId { HPHASE_PARAM, VPHASE_PARAM, PARAMS_LEN };
	enum InputId { HPHASE_INPUT, VPHASE_INPUT, INPUTS_LEN };
	enum OutputId { H_OUTPUT, V_OUTPUT, HINV_OUTPUT, VINV_OUTPUT, HTRI_OUTPUT, VTRI_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	Ramps() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(HPHASE_PARAM, 0.f, 1.f, 0.f, "Horizontal phase shift");
		configParam(VPHASE_PARAM, 0.f, 1.f, 0.f, "Vertical phase shift");
		configInput(HPHASE_INPUT, "Horizontal phase");
		configInput(VPHASE_INPUT, "Vertical phase");
		configOutput(H_OUTPUT, "Horizontal ramp");
		configOutput(V_OUTPUT, "Vertical ramp");
		configOutput(HINV_OUTPUT, "Inverted horizontal ramp");
		configOutput(VINV_OUTPUT, "Inverted vertical ramp");
		configOutput(HTRI_OUTPUT, "Horizontal triangle");
		configOutput(VTRI_OUTPUT, "Vertical triangle");
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		bool horiz = (o == H_OUTPUT || o == HINV_OUTPUT || o == HTRI_OUTPUT);
		std::string r;
		if (horiz) {
			r = b.shared(this, "h", "float", [&]() {
				return "fract(p.x + " + b.par(this, HPHASE_PARAM) + " + " + b.in(this, HPHASE_INPUT) + ")";
			});
		}
		else {
			r = b.shared(this, "v", "float", [&]() {
				return "fract(p.y + " + b.par(this, VPHASE_PARAM) + " + " + b.in(this, VPHASE_INPUT) + ")";
			});
		}
		switch (o) {
			case H_OUTPUT:
			case V_OUTPUT: return r;
			case HINV_OUTPUT:
			case VINV_OUTPUT: return "1.0 - " + r;
			default: return "1.0 - abs(2.0 * " + r + " - 1.0)";
		}
	}
};

struct RampsWidget : TheiaWidget {
	RampsWidget(Ramps* module) {
		begin(module, 8, "RAMPS", ACC_GEN);
		knob(col(0, 2), 26.f, Ramps::HPHASE_PARAM, "H PHASE");
		knob(col(1, 2), 26.f, Ramps::VPHASE_PARAM, "V PHASE");
		in(col(0, 2), 44.f, Ramps::HPHASE_INPUT, "CV");
		in(col(1, 2), 44.f, Ramps::VPHASE_INPUT, "CV");
		divider(53.f);
		out(col(0, 2), 66.f, Ramps::H_OUTPUT, "H");
		out(col(1, 2), 66.f, Ramps::V_OUTPUT, "V");
		out(col(0, 2), 84.f, Ramps::HINV_OUTPUT, "H INV");
		out(col(1, 2), 84.f, Ramps::VINV_OUTPUT, "V INV");
		out(col(0, 2), 102.f, Ramps::HTRI_OUTPUT, "H TRI");
		out(col(1, 2), 102.f, Ramps::VTRI_OUTPUT, "V TRI");
	}
};

Model* modelRamps = createModel<Ramps, RampsWidget>("Ramps");

// ---------------------------------------------------------------- VCO

struct VCO : TheiaModule {
	enum ParamId { FREQ_PARAM, FINE_PARAM, RANGE_PARAM, SYNC_PARAM, FMATT_PARAM, PW_PARAM, PARAMS_LEN };
	enum InputId { FM_INPUT, VOCT_INPUT, PW_INPUT, INPUTS_LEN };
	enum OutputId { SIN_OUTPUT, TRI_OUTPUT, SAW_OUTPUT, SQR_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	PhaseCore core;
	/** Set each frame: how far the range is stretched to match other formats (see FrameInfo). */
	double fscale = 1.0;
	double scaleFor(const FrameInfo& fi) {
		int range = (int) std::round(params[RANGE_PARAM].getValue());
		return range >= 2 ? fi.scaleH : (range == 1 ? fi.scaleV : 1.0);
	}

	VCO() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(FREQ_PARAM, 0.f, 1.f, 0.5f, "Frequency");
		configParam(FINE_PARAM, -1.f, 1.f, 0.f, "Fine tune");
		configSwitch(RANGE_PARAM, 0.f, 2.f, 2.f, "Range", {"Low (0.02-20 Hz)", "Vertical (20 Hz-20 kHz, horizontal bars)", "Horizontal (10 kHz-10 MHz, vertical bars)"});
		configSwitch(SYNC_PARAM, 0.f, 2.f, 2.f, "Sync", {"Free running", "Vertical (reset every frame)", "Horizontal (reset every line)"});
		configParam(FMATT_PARAM, -1.f, 1.f, 0.5f, "FM amount");
		configParam(PW_PARAM, 0.02f, 0.98f, 0.5f, "Pulse width");
		configInput(FM_INPUT, "FM (CV: frequency, video: phase)");
		configInput(VOCT_INPUT, "1 V/oct (CV) or phase (video)");
		configInput(PW_INPUT, "Pulse width");
		configOutput(SIN_OUTPUT, "Sine");
		configOutput(TRI_OUTPUT, "Triangle");
		configOutput(SAW_OUTPUT, "Ramp");
		configOutput(SQR_OUTPUT, "Pulse");
		initTaps();
	}

	double currentFreq() {
		float oct = params[FINE_PARAM].getValue() * 0.25f;
		oct += cvVoltage(VOCT_INPUT);
		oct += cvVoltage(FM_INPUT) * params[FMATT_PARAM].getValue();
		return oscFreq(params[FREQ_PARAM].getValue(), (int) std::round(params[RANGE_PARAM].getValue()), clamp(oct, -12.f, 12.f));
	}

	void frame(const FrameInfo& fi) override {
		fscale = scaleFor(fi);
		core.advance(currentFreq() * fscale, fi, (int) std::round(params[SYNC_PARAM].getValue()), fscale);
	}

	std::string emit(Builder& b, int o) override {
		std::string ph = b.shared(this, "ph", "float", [&]() {
			std::string pm = "0.0";
			if (b.isVideo(this, FM_INPUT))
				pm += " + 4.0 * " + b.par(this, FMATT_PARAM) + " * " + b.in(this, FM_INPUT);
			if (b.isVideo(this, VOCT_INPUT))
				pm += " + " + b.in(this, VOCT_INPUT);
			return core.glsl(b, pm);
		});
		switch (o) {
			case SIN_OUTPUT: return "0.5 + 0.5 * sin(6.2831853 * " + ph + ")";
			case TRI_OUTPUT: return "1.0 - abs(2.0 * " + ph + " - 1.0)";
			case SAW_OUTPUT: return ph;
			default: return "step(" + ph + ", clamp(" + b.par(this, PW_PARAM) + " + " + b.in(this, PW_INPUT) + ", 0.02, 0.98))";
		}
	}
};

struct VCOWidget : TheiaWidget {
	VCOWidget(VCO* module) {
		begin(module, 10, "VCO", ACC_GEN);
		TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(3.f, 12.5f)));
		d->box.size = mm2px(Vec(W - 6.f, 6.f));
		d->color = ACC_GEN;
		d->text = [module]() {
			return module ? hzString(module->currentFreq() * module->fscale) : std::string("15.734 kHz");
		};
		addChild(d);
		knob(col(0, 2), 34.f, VCO::FREQ_PARAM, "FREQ");
		smallKnob(col(1, 2) - 5.f, 34.f, VCO::FINE_PARAM, "FINE");
		smallKnob(col(1, 2) + 6.f, 34.f, VCO::PW_PARAM, "PW");
		sw3(col(0, 2) - 3.f, 56.f, VCO::RANGE_PARAM, "RANGE");
		legend3(this, col(0, 2) - 3.f, 56.f, "H", "V", "LO");
		sw3(col(1, 2) - 3.f, 56.f, VCO::SYNC_PARAM, "SYNC");
		legend3(this, col(1, 2) - 3.f, 56.f, "H", "V", "FREE");
		smallKnob(col(0, 4), 76.f, VCO::FMATT_PARAM, "FM AMT");
		in(col(1, 4), 76.f, VCO::FM_INPUT, "FM");
		in(col(2, 4), 76.f, VCO::VOCT_INPUT, "V/OCT");
		in(col(3, 4), 76.f, VCO::PW_INPUT, "PW");
		divider(86.f);
		out(col(0, 4), 102.f, VCO::SIN_OUTPUT, "SIN");
		out(col(1, 4), 102.f, VCO::TRI_OUTPUT, "TRI");
		out(col(2, 4), 102.f, VCO::SAW_OUTPUT, "RAMP");
		out(col(3, 4), 102.f, VCO::SQR_OUTPUT, "PULSE");
	}
};

Model* modelVCO = createModel<VCO, VCOWidget>("VCO");

// ---------------------------------------------------------------- Quad (quadrature oscillator)

struct Quad : TheiaModule {
	enum ParamId { FREQ_PARAM, RANGE_PARAM, PARAMS_LEN };
	enum InputId { VOCT_INPUT, INPUTS_LEN };
	enum OutputId { P0_OUTPUT, P90_OUTPUT, P180_OUTPUT, P270_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	PhaseCore core;
	/** Set each frame: how far the range is stretched to match other formats (see FrameInfo). */
	double fscale = 1.0;
	double scaleFor(const FrameInfo& fi) {
		int range = (int) std::round(params[RANGE_PARAM].getValue());
		return range >= 2 ? fi.scaleH : (range == 1 ? fi.scaleV : 1.0);
	}

	Quad() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(FREQ_PARAM, 0.f, 1.f, 0.4f, "Frequency");
		configSwitch(RANGE_PARAM, 0.f, 2.f, 0.f, "Range", {"Low (0.02-20 Hz)", "Vertical (20 Hz-20 kHz)", "Horizontal (10 kHz-10 MHz)"});
		configInput(VOCT_INPUT, "1 V/oct (CV) or phase (video)");
		configOutput(P0_OUTPUT, "0 degrees");
		configOutput(P90_OUTPUT, "90 degrees");
		configOutput(P180_OUTPUT, "180 degrees");
		configOutput(P270_OUTPUT, "270 degrees");
		initTaps();
	}

	double currentFreq() {
		return oscFreq(params[FREQ_PARAM].getValue(), (int) std::round(params[RANGE_PARAM].getValue()), clamp(cvVoltage(VOCT_INPUT), -12.f, 12.f));
	}

	void frame(const FrameInfo& fi) override {
		fscale = scaleFor(fi);
		core.advance(currentFreq() * fscale, fi, 0, fscale);
	}

	std::string emit(Builder& b, int o) override {
		std::string ph = b.shared(this, "ph", "float", [&]() {
			std::string pm = "0.0";
			if (b.isVideo(this, VOCT_INPUT))
				pm += " + " + b.in(this, VOCT_INPUT);
			return core.glsl(b, pm);
		});
		static const char* offs[4] = {"0.0", "0.25", "0.5", "0.75"};
		return "0.5 + 0.5 * sin(6.2831853 * (" + ph + " + " + offs[clamp(o, 0, 3)] + "))";
	}
};

struct QuadWidget : TheiaWidget {
	QuadWidget(Quad* module) {
		begin(module, 6, "QUAD", ACC_GEN);
		TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(2.f, 12.5f)));
		d->box.size = mm2px(Vec(W - 4.f, 6.f));
		d->color = ACC_GEN;
		d->size = 8.f;
		d->text = [module]() {
			return module ? hzString(module->currentFreq() * module->fscale) : std::string("0.317 Hz");
		};
		addChild(d);
		knob(col(0, 1), 34.f, Quad::FREQ_PARAM, "FREQ");
		sw3(col(0, 2) - 1.f, 56.f, Quad::RANGE_PARAM, "RANGE");
		legend3(this, col(0, 2) - 1.f, 56.f, "H", "V", "LO");
		in(col(1, 2) + 1.f, 56.f, Quad::VOCT_INPUT, "V/OCT");
		divider(66.f);
		out(col(0, 2), 80.f, Quad::P0_OUTPUT, "0");
		out(col(1, 2), 80.f, Quad::P90_OUTPUT, "90");
		out(col(0, 2), 100.f, Quad::P180_OUTPUT, "180");
		out(col(1, 2), 100.f, Quad::P270_OUTPUT, "270");
	}
};

Model* modelQuad = createModel<Quad, QuadWidget>("Quad");

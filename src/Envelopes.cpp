#include "Theia.hpp"
#include "Widgets.hpp"

using namespace theia;

// ---------------------------------------------------------------- Envelopes (five envelope generators)

struct Envelopes : TheiaModule {
	static const int N = 5;
	enum ParamId {
		ENUMS(BUTTON_PARAM, N), ENUMS(MODE_PARAM, N), ENUMS(A_PARAM, N), ENUMS(D_PARAM, N), ENUMS(S_PARAM, N), ENUMS(R_PARAM, N),
		TIME_PARAM, PARAMS_LEN
	};
	enum InputId { ENUMS(GATE_INPUT, N), TIME_INPUT, INPUTS_LEN };
	enum OutputId { ENUMS(ENV_OUTPUT, N), MAX_OUTPUT, OUTPUTS_LEN };
	enum LightId { ENUMS(ENV_LIGHT, N), LIGHTS_LEN };
	enum Mode { GATE, TRIGGER, LOOP };
	enum Stage { IDLE, ATTACK, DECAY, RELEASE };

	bool tenVolts = false;
	bool straight = false;

	struct Channel {
		dsp::SchmittTrigger trigger;
		Stage stage = IDLE;
		float v = 0.f;
		// step per sample for each stage: a fraction of the way for curves, an amount for straight lines
		float a = 0.f, d = 0.f, r = 0.f;
	};
	Channel ch[N];
	dsp::ClockDivider divider;

	Envelopes() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < N; i++) {
			std::string c = string::f("Envelope %d ", i + 1);
			configButton(BUTTON_PARAM + i, c + "trigger");
			configSwitch(MODE_PARAM + i, 0.f, 2.f, 0.f, c + "mode", {"Gate (attack, decay, sustain, release)", "Trigger (attack, decay)", "Loop (attack, decay, repeat)"});
			configParam(A_PARAM + i, 0.f, 1.f, 0.25f, c + "attack", " ms", 10000.f, 1.f);
			configParam(D_PARAM + i, 0.f, 1.f, 0.65f, c + "decay", " ms", 10000.f, 1.f);
			configParam(S_PARAM + i, 0.f, 1.f, 0.5f, c + "sustain", "%", 0.f, 100.f);
			configParam(R_PARAM + i, 0.f, 1.f, 0.65f, c + "release", " ms", 10000.f, 1.f);
			configInput(GATE_INPUT + i, c + (i ? "gate (unpatched: takes the gate to its left)" : "gate"));
			configOutput(ENV_OUTPUT + i, string::f("Envelope %d", i + 1));
		}
		configParam(TIME_PARAM, -3.f, 3.f, 0.f, "All times", "x", 2.f);
		configInput(TIME_INPUT, "All times (1 V doubles, -1 V halves)");
		configOutput(MAX_OUTPUT, "Highest of the five envelopes");
		divider.setDivision(16);
		initTaps();
	}

	bool isVoltageOutput(int o) override {
		return true;
	}

	void onReset(const ResetEvent& e) override {
		TheiaModule::onReset(e);
		for (Channel& c : ch) {
			c.stage = IDLE;
			c.v = 0.f;
		}
	}

	void updateRates(float dt) {
		float scale = dsp::exp2_taylor5(clamp(params[TIME_PARAM].getValue() + cvVoltage(TIME_INPUT), -10.f, 10.f));
		auto rate = [&](int param, float taus) {
			float t = std::max(0.001f * std::pow(10000.f, params[param].getValue()) * scale, 0.0001f);
			return straight ? dt / t : 1.f - std::exp(-taus * dt / t);
		};
		for (int i = 0; i < N; i++) {
			ch[i].a = rate(A_PARAM + i, 1.609438f); // rises towards 1.25, so it gets to 1 in the set time
			ch[i].d = rate(D_PARAM + i, 4.615121f); // falls to 1% of the way in the set time
			ch[i].r = rate(R_PARAM + i, 4.615121f);
		}
	}

	/** Move towards `goal`; returns true once there. */
	bool fall(Channel& c, float goal, float step) {
		if (straight)
			c.v = c.v > goal ? std::max(c.v - step, goal) : std::min(c.v + step, goal);
		else {
			// aim just past the goal so that it is reached
			float aim = c.v > goal ? goal - 0.01f : goal + 0.01f;
			float n = c.v + (aim - c.v) * step;
			c.v = c.v > goal ? std::max(n, goal) : std::min(n, goal);
		}
		return c.v == goal;
	}

	void process(const ProcessArgs& args) override {
		TheiaModule::process(args);
		bool slow = divider.process();
		if (slow || ch[0].a == 0.f)
			updateRates(args.sampleTime);
		float gate = 0.f, top = 0.f, volts = tenVolts ? 10.f : 5.f;
		bool patched = false;
		for (int i = 0; i < N; i++) {
			Channel& c = ch[i];
			if (inputs[GATE_INPUT + i].isConnected()) {
				gate = cvVoltage(GATE_INPUT + i);
				patched = true;
			}
			int mode = (int) std::round(params[MODE_PARAM + i].getValue());
			bool start = c.trigger.process(std::max(gate, params[BUTTON_PARAM + i].getValue() * 10.f), 0.1f, 1.f);
			bool high = c.trigger.isHigh();
			// a loop with nothing patched runs by itself
			if (mode == LOOP && !patched)
				high = true;
			if (start || (mode == LOOP && high && (c.stage == IDLE || c.stage == RELEASE)))
				c.stage = ATTACK;
			// the end of the gate is ignored in trigger mode
			if (!high && mode != TRIGGER && (c.stage == ATTACK || c.stage == DECAY))
				c.stage = RELEASE;
			switch (c.stage) {
				case ATTACK:
					c.v += straight ? c.a : (1.25f - c.v) * c.a;
					if (c.v >= 1.f) {
						c.v = 1.f;
						c.stage = DECAY;
					}
					break;
				case DECAY:
					if (mode == GATE)
						fall(c, params[S_PARAM + i].getValue(), c.d);
					else if (fall(c, 0.f, c.d))
						c.stage = mode == LOOP ? ATTACK : IDLE;
					break;
				case RELEASE:
					if (fall(c, 0.f, c.r))
						c.stage = IDLE;
					break;
				default:
					c.v = 0.f;
			}
			top = std::max(top, c.v);
			outputs[ENV_OUTPUT + i].setVoltage(c.v * volts);
			if (slow)
				lights[ENV_LIGHT + i].setBrightness(c.v);
		}
		outputs[MAX_OUTPUT].setVoltage(top * volts);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "tenVolts", json_boolean(tenVolts));
		json_object_set_new(rootJ, "straight", json_boolean(straight));
		return rootJ;
	}
	void dataFromJson(json_t* rootJ) override {
		json_t* j;
		if ((j = json_object_get(rootJ, "tenVolts")))
			tenVolts = json_boolean_value(j);
		if ((j = json_object_get(rootJ, "straight")))
			straight = json_boolean_value(j);
	}
};

struct EnvelopesWidget : TheiaWidget {
	EnvelopesWidget(Envelopes* module) {
		begin(module, 14, "ENVELOPES", ACC_SYS);
		static const int C = Envelopes::N + 1;
		for (int i = 0; i < Envelopes::N; i++) {
			float x = colM(i, C);
			label(x, 13.5f, string::f("%d", i + 1), 8.f, ACC_SYS);
			addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<WhiteLight>>>(mm2px(Vec(x, 19.f)), module, Envelopes::BUTTON_PARAM + i, Envelopes::ENV_LIGHT + i));
			in(x, 32.f, Envelopes::GATE_INPUT + i, "GATE");
			sw3(x, 47.f, Envelopes::MODE_PARAM + i, "MODE");
			smallKnob(x, 62.f, Envelopes::A_PARAM + i, "A");
			smallKnob(x, 75.f, Envelopes::D_PARAM + i, "D");
			smallKnob(x, 88.f, Envelopes::S_PARAM + i, "S");
			smallKnob(x, 101.f, Envelopes::R_PARAM + i, "R");
			out(x, 115.f, Envelopes::ENV_OUTPUT + i, "OUT");
		}
		float x = colM(C - 1, C);
		in(x, 32.f, Envelopes::TIME_INPUT, "TIME CV");
		smallKnob(x, 47.f, Envelopes::TIME_PARAM, "TIME");
		out(x, 115.f, Envelopes::MAX_OUTPUT, "MAX");
	}

	void appendContextMenu(ui::Menu* menu) override {
		Envelopes* m = dynamic_cast<Envelopes*>(module);
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Output level", {"0 to 5 V (black to white)", "0 to 10 V"},
			[m]() { return (size_t) m->tenVolts; },
			[m](size_t i) { m->tenVolts = i == 1; }));
		menu->addChild(createIndexSubmenuItem("Shape", {"Curved", "Straight lines"},
			[m]() { return (size_t) m->straight; },
			[m](size_t i) { m->straight = i == 1; }));
	}
};

Model* modelEnvelopes = createModel<Envelopes, EnvelopesWidget>("Envelopes");

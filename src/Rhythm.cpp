#include "Theia.hpp"
#include "Widgets.hpp"

using namespace theia;

// These two make ordinary voltages and take no part in the picture shader, so they cost no GPU time.

// ---------------------------------------------------------------- Hits (finds drum hits in a track, and keeps time)

/** Reports sudden rises in the level of one frequency band. */
struct HitDetector {
	float fast = 0.f, recent = 0.f, peak = 0.f, hold = 0.f;
	bool armed = true;

	/** `x` is the rectified band. `sens` 0..1. Returns true on the sample where a hit starts. */
	bool process(float x, float sens, float dt) {
		fast += (x - fast) * dt / (x > fast ? 0.002f : 0.035f);
		recent += (fast - recent) * dt / 0.05f;
		// how far the level has jumped above what it was a moment ago: a held note gives next to nothing
		float rise = fast - recent;
		// the biggest recent jump sets the scale, so the input level hardly matters
		peak = std::max(rise, peak * (1.f - dt / 4.f));
		hold -= dt;
		float need = std::max(recent * (0.8f - 0.7f * sens), peak * (0.7f - 0.65f * sens)) + 0.0005f;
		if (!armed && hold <= 0.f && rise < 0.5f * need)
			armed = true;
		if (armed && rise > need) {
			armed = false;
			hold = 0.08f;
			return true;
		}
		return false;
	}
};

struct Hits : engine::Module {
	enum ParamId { ENUMS(SENS_PARAM, 3), TAP_PARAM, BPM_PARAM, RATE_PARAM, PARAMS_LEN };
	enum InputId { IN_INPUT, TAP_INPUT, INPUTS_LEN };
	enum OutputId { ENUMS(HIT_OUTPUT, 3), BEAT_OUTPUT, BAR_OUTPUT, RAMP_OUTPUT, OUTPUTS_LEN };
	enum LightId { ENUMS(HIT_LIGHT, 3), BEAT_LIGHT, LIGHTS_LEN };

	dsp::TBiquadFilter<float> filters[3][2];
	HitDetector detectors[3];
	dsp::PulseGenerator pulses[3], beatPulse, barPulse;
	dsp::SchmittTrigger tapTrigger;
	float sampleRate = 0.f;
	/** A snare holds the hat back for a moment, because it is heard in both bands. */
	float hatWait = -1.f, sinceSnare = 1.f;
	double phase = 0.0; // beats
	double sinceTap = 100.0;
	float taps[4] = {};
	int tapCount = 0;

	static float rateValue(int i) {
		static const float r[7] = {0.125f, 0.25f, 0.5f, 1.f, 2.f, 4.f, 8.f};
		return r[clamp(i, 0, 6)];
	}

	Hits() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		static const char* names[3] = {"Kick", "Snare", "Hat"};
		for (int i = 0; i < 3; i++) {
			configParam(SENS_PARAM + i, 0.f, 1.f, 0.5f, std::string(names[i]) + " sensitivity", "%", 0.f, 100.f);
			configOutput(HIT_OUTPUT + i, std::string(names[i]) + " trigger");
		}
		configButton(TAP_PARAM, "Tap the beat");
		configParam(BPM_PARAM, 40.f, 240.f, 120.f, "Tempo", " BPM");
		configSwitch(RATE_PARAM, 0.f, 6.f, 3.f, "Beats", {"Every 8 beats", "Every 4 beats", "Every 2 beats", "Every beat", "2 per beat", "4 per beat", "8 per beat"});
		configInput(IN_INPUT, "Audio");
		configInput(TAP_INPUT, "Tap (trigger or clock, one per beat)");
		configOutput(BEAT_OUTPUT, "Beat trigger");
		configOutput(BAR_OUTPUT, "Trigger every fourth beat trigger");
		configOutput(RAMP_OUTPUT, "Ramp that rises from 0 to 5 V over each beat");
	}

	void onReset(const ResetEvent& e) override {
		engine::Module::onReset(e);
		phase = 0.0;
		tapCount = 0;
		sinceTap = 100.0;
		for (HitDetector& d : detectors)
			d = HitDetector();
	}

	void tap() {
		// more than two seconds apart is a new count
		if (sinceTap > 2.0)
			tapCount = 0;
		else {
			for (int i = 3; i > 0; i--)
				taps[i] = taps[i - 1];
			taps[0] = (float) sinceTap;
			tapCount = std::min(tapCount + 1, 4);
			// a clear change of tempo starts the average again
			if (tapCount > 1 && std::fabs(taps[0] - taps[1]) > 0.2f * taps[1])
				tapCount = 1;
			float sum = 0.f;
			for (int i = 0; i < tapCount; i++)
				sum += taps[i];
			params[BPM_PARAM].setValue(clamp(60.f * tapCount / sum, 40.f, 240.f));
		}
		sinceTap = 0.0;
		// the tap is on the beat: go to the nearest one, without losing the place in the bar
		double r = rateValue((int) std::round(params[RATE_PARAM].getValue()));
		double before = std::floor(phase * r + 1e-9);
		phase = std::round(phase);
		double after = std::floor(phase * r + 1e-9);
		if (after > before)
			step((int64_t) after);
	}

	void step(int64_t n) {
		beatPulse.trigger(0.01f);
		if (n % 4 == 0)
			barPulse.trigger(0.01f);
		lights[BEAT_LIGHT].setBrightness(1.f);
	}

	void process(const ProcessArgs& args) override {
		const float dt = args.sampleTime;
		if (args.sampleRate != sampleRate) {
			sampleRate = args.sampleRate;
			typedef dsp::TBiquadFilter<float> F;
			for (int k = 0; k < 2; k++) {
				filters[0][k].setParameters(F::LOWPASS, std::min(140.f / sampleRate, 0.45f), 0.7f, 1.f);
				filters[1][k].setParameters(F::BANDPASS, std::min(2200.f / sampleRate, 0.45f), 0.9f, 1.f);
				filters[2][k].setParameters(F::HIGHPASS, std::min(8000.f / sampleRate, 0.45f), 0.7f, 1.f);
			}
		}
		bool hit[3] = {};
		if (inputs[IN_INPUT].isConnected()) {
			float x = 0.2f * inputs[IN_INPUT].getVoltageSum();
			for (int i = 0; i < 3; i++) {
				float v = std::fabs(filters[i][1].process(filters[i][0].process(x)));
				hit[i] = detectors[i].process(v, params[SENS_PARAM + i].getValue(), dt);
			}
		}
		sinceSnare = hit[1] ? 0.f : sinceSnare + dt;
		if (hit[2]) {
			hit[2] = false;
			hatWait = 0.006f;
		}
		if (hatWait >= 0.f) {
			hatWait -= dt;
			if (hatWait < 0.f)
				hit[2] = sinceSnare > 0.03f;
		}
		for (int i = 0; i < 3; i++) {
			if (hit[i])
				pulses[i].trigger(0.01f);
			outputs[HIT_OUTPUT + i].setVoltage(pulses[i].process(dt) ? 10.f : 0.f);
			lights[HIT_LIGHT + i].setBrightnessSmooth(hit[i] ? 1.f : 0.f, dt * (hit[i] ? 1e6f : 0.4f));
		}

		sinceTap = std::min(sinceTap + dt, 100.0);
		double r = rateValue((int) std::round(params[RATE_PARAM].getValue()));
		if (tapTrigger.process(std::max(inputs[TAP_INPUT].getVoltage(), params[TAP_PARAM].getValue() * 10.f), 0.1f, 1.f))
			tap();
		double before = std::floor(phase * r + 1e-9);
		phase += dt * params[BPM_PARAM].getValue() / 60.0;
		double after = std::floor(phase * r + 1e-9);
		if (after > before)
			step((int64_t) after);
		if (phase >= 256.0)
			phase -= 256.0;
		outputs[BEAT_OUTPUT].setVoltage(beatPulse.process(dt) ? 10.f : 0.f);
		outputs[BAR_OUTPUT].setVoltage(barPulse.process(dt) ? 10.f : 0.f);
		double q = phase * r;
		outputs[RAMP_OUTPUT].setVoltage(5.f * (float) (q - std::floor(q)));
		lights[BEAT_LIGHT].setBrightnessSmooth(0.f, dt * 0.4f);
	}
};

struct HitsWidget : TheiaWidget {
	HitsWidget(Hits* module) {
		begin(module, 8, "HITS", ACC_SYS);
		in(col(1, 3), 24.f, Hits::IN_INPUT, "AUDIO");
		static const char* names[3] = {"KICK", "SNARE", "HAT"};
		for (int i = 0; i < 3; i++) {
			smallKnob(col(i, 3), 42.f, Hits::SENS_PARAM + i, names[i]);
			addChild(createLightCentered<SmallLight<YellowLight>>(mm2px(Vec(col(i, 3), 49.5f)), module, Hits::HIT_LIGHT + i));
			out(col(i, 3), 61.f, Hits::HIT_OUTPUT + i, "TRIG");
		}
		divider(69.f);
		TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(2.5f, 71.f)));
		d->box.size = mm2px(Vec(W - 5.f, 6.f));
		d->color = ACC_SYS;
		d->text = [module]() { return string::f("%.1f BPM", module ? module->params[Hits::BPM_PARAM].getValue() : 120.f); };
		addChild(d);
		addParam(createLightParamCentered<VCVLightButton<MediumSimpleLight<YellowLight>>>(mm2px(Vec(colM(0, 4), 90.f)), module, Hits::TAP_PARAM, Hits::BEAT_LIGHT));
		label(colM(0, 4), 90.f - LABEL_DY, "TAP");
		in(colM(1, 4), 90.f, Hits::TAP_INPUT, "IN");
		smallKnob(colM(2, 4), 90.f, Hits::BPM_PARAM, "BPM");
		smallKnob(colM(3, 4), 90.f, Hits::RATE_PARAM, "RATE");
		out(col(0, 3), 110.f, Hits::BEAT_OUTPUT, "BEAT");
		out(col(1, 3), 110.f, Hits::BAR_OUTPUT, "BAR");
		out(col(2, 3), 110.f, Hits::RAMP_OUTPUT, "RAMP");
	}
};

Model* modelHits = createModel<Hits, HitsWidget>("Hits");

// ---------------------------------------------------------------- Motion (moves up to four things along a path, in time with a clock)

struct Motion : engine::Module {
	static const int N = 4;
	static const int PATHS = 8;
	enum ParamId { PATH_PARAM, SPEED_PARAM, WIDTH_PARAM, HEIGHT_PARAM, SPREAD_PARAM, GLIDE_PARAM, PARAMS_LEN };
	enum InputId { CLOCK_INPUT, RESET_INPUT, SPEED_INPUT, WIDTH_INPUT, HEIGHT_INPUT, SPREAD_INPUT, INPUTS_LEN };
	enum OutputId { ENUMS(X_OUTPUT, N), ENUMS(Y_OUTPUT, N), EDGE_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	dsp::SchmittTrigger clockTrigger, resetTrigger;
	dsp::PulseGenerator edgePulse;
	/** Cycles since the last reset. */
	double phase = 0.0;
	int64_t clocks = 0;
	double sinceClock = 0.0, period = 0.5;
	bool started = false;
	float x[N] = {}, y[N] = {};
	int64_t lastEdge = INT64_MIN;

	static const char* pathName(int i) {
		static const char* names[PATHS] = {"Circle", "Figure eight", "Bounce", "Square", "Side to side", "Star", "Wander", "Jump"};
		return names[clamp(i, 0, PATHS - 1)];
	}
	int path() {
		return clamp((int) std::round(params[PATH_PARAM].getValue()), 0, PATHS - 1);
	}
	/** Clocks per cycle when a clock is patched: the SPEED knob in seven steps. */
	int clocksPerCycle() {
		static const int n[7] = {64, 32, 16, 8, 4, 2, 1};
		return n[clamp((int) std::round((params[SPEED_PARAM].getValue() + 0.1f * inputs[SPEED_INPUT].getVoltage()) * 6.f), 0, 6)];
	}
	/** Cycles per second without a clock, 0.02 to 5. */
	float speed() {
		return 0.02f * std::pow(250.f, clamp(params[SPEED_PARAM].getValue() + 0.1f * inputs[SPEED_INPUT].getVoltage(), 0.f, 1.2f));
	}
	std::string readout() {
		std::string s = pathName(path());
		if (inputs[CLOCK_INPUT].isConnected())
			return s + string::f("  /%d", clocksPerCycle());
		return s + string::f("  %.1f s", 1.f / speed());
	}

	Motion() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		std::vector<std::string> names;
		for (int i = 0; i < PATHS; i++)
			names.push_back(pathName(i));
		configSwitch(PATH_PARAM, 0.f, PATHS - 1, 0.f, "Path", names);
		configParam(SPEED_PARAM, 0.f, 1.f, 0.5f, "Speed");
		configParam(WIDTH_PARAM, -1.f, 1.f, 0.6f, "Width", "%", 0.f, 100.f);
		configParam(HEIGHT_PARAM, -1.f, 1.f, 0.6f, "Height", "%", 0.f, 100.f);
		configParam(SPREAD_PARAM, 0.f, 1.f, 1.f, "Spacing of the four points along the path", "%", 0.f, 100.f);
		configParam(GLIDE_PARAM, 0.f, 1.f, 0.f, "Glide (smooths corners and jumps)", "%", 0.f, 100.f);
		configInput(CLOCK_INPUT, "Clock (unpatched: SPEED sets the time)");
		configInput(RESET_INPUT, "Reset (trigger): back to the start of the path");
		configInput(SPEED_INPUT, "Speed");
		configInput(WIDTH_INPUT, "Width (5 V = 100%)");
		configInput(HEIGHT_INPUT, "Height (5 V = 100%)");
		configInput(SPREAD_INPUT, "Spacing (5 V = 100%)");
		for (int i = 0; i < N; i++) {
			configOutput(X_OUTPUT + i, string::f("Point %d X, -5 to 5 V", i + 1));
			configOutput(Y_OUTPUT + i, string::f("Point %d Y, -5 to 5 V", i + 1));
		}
		configOutput(EDGE_OUTPUT, "Trigger: Bounce, point 1 hits an edge; Square and Star, a corner; Jump, a new place; other paths, a new cycle");
	}

	void restart() {
		phase = 0.0;
		clocks = 0;
		sinceClock = 0.0;
		lastEdge = INT64_MIN;
	}
	void onReset(const ResetEvent& e) override {
		engine::Module::onReset(e);
		restart();
		started = false;
	}

	/** Triangle wave, -1..1, starting at 0 and rising. */
	static float tri(double p) {
		p += 0.25;
		p -= std::floor(p);
		return (float) (1.0 - 4.0 * std::fabs(p - 0.5));
	}
	static float rnd(int64_t i, int salt) {
		uint32_t h = (uint32_t) i * 374761393u + (uint32_t) salt * 668265263u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return ((h ^ (h >> 16)) & 0xffffff) / (float) 0x7fffff - 1.f;
	}

	static void place(int path, double p, float& x, float& y) {
		const double tau = 2.0 * M_PI;
		switch (path) {
			case 0: x = (float) std::sin(tau * p); y = (float) -std::cos(tau * p); break;
			case 1: x = (float) std::sin(tau * p); y = (float) std::sin(2.0 * tau * p); break;
			// four crossings one way for three the other, so it repeats after four cycles
			case 2: x = tri(p); y = tri(0.75 * p + 0.1); break;
			case 3: {
				double q = 4.0 * (p - std::floor(p));
				float f = (float) (q - std::floor(q)) * 2.f - 1.f;
				int side = (int) q;
				x = side == 0 ? f : side == 1 ? 1.f : side == 2 ? -f : -1.f;
				y = side == 0 ? -1.f : side == 1 ? f : side == 2 ? 1.f : -f;
				break;
			}
			case 4: x = (float) std::sin(tau * p); y = 0.f; break;
			case 5: {
				double q = 5.0 * (p - std::floor(p));
				int i = (int) q;
				float f = (float) (q - i);
				double a = tau * 0.4 * i, b = tau * 0.4 * (i + 1);
				x = (float) ((1 - f) * std::sin(a) + f * std::sin(b));
				y = (float) -((1 - f) * std::cos(a) + f * std::cos(b));
				break;
			}
			case 6: {
				double q = 4.0 * p;
				int64_t i = (int64_t) std::floor(q);
				float f = (float) (q - i);
				// a smooth curve through one random place after another
				float v[2];
				for (int k = 0; k < 2; k++) {
					float a = rnd(i - 1, k), b = rnd(i, k), c = rnd(i + 1, k), d = rnd(i + 2, k);
					v[k] = clamp(b + 0.5f * f * (c - a + f * (2.f * a - 5.f * b + 4.f * c - d + f * (3.f * (b - c) + d - a))), -1.f, 1.f);
				}
				x = v[0];
				y = v[1];
				break;
			}
			default: {
				int64_t i = (int64_t) std::floor(4.0 * p + 1e-6);
				x = rnd(i, 3);
				y = rnd(i, 4);
			}
		}
	}

	/** Counts the moments EDGE reports. */
	static int64_t edges(int path, double p) {
		switch (path) {
			case 2: return (int64_t) (std::floor(2.0 * (p + 0.25)) + std::floor(2.0 * (0.75 * p + 0.35)));
			case 3: return (int64_t) std::floor(4.0 * p + 1e-6);
			case 5: return (int64_t) std::floor(5.0 * p + 1e-6);
			case 7: return (int64_t) std::floor(4.0 * p + 1e-6);
			default: return (int64_t) std::floor(p + 1e-6);
		}
	}

	void process(const ProcessArgs& args) override {
		const float dt = args.sampleTime;
		if (resetTrigger.process(inputs[RESET_INPUT].getVoltage(), 0.1f, 1.f))
			restart();
		if (inputs[CLOCK_INPUT].isConnected()) {
			bool tick = clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), 0.1f, 1.f);
			sinceClock += dt;
			if (tick) {
				if (started) {
					if (sinceClock > 0.001 && sinceClock < 20.0)
						period = sinceClock;
					clocks++;
				}
				started = true;
				sinceClock = 0.0;
			}
			// between clocks it moves on at the last known tempo, and waits if the next one is late
			phase = started ? (clocks + std::min(sinceClock / period, 0.99999)) / clocksPerCycle() : 0.0;
		}
		else {
			started = false;
			phase += dt * speed();
			if (phase >= 65536.0)
				phase -= 65536.0;
			// carry on from here if a clock is patched later
			clocks = (int64_t) std::floor(phase * clocksPerCycle());
			sinceClock = 0.0;
		}

		int kind = path();
		float w = clamp(params[WIDTH_PARAM].getValue() + 0.2f * inputs[WIDTH_INPUT].getVoltage(), -1.f, 1.f) * 5.f;
		float h = clamp(params[HEIGHT_PARAM].getValue() + 0.2f * inputs[HEIGHT_INPUT].getVoltage(), -1.f, 1.f) * 5.f;
		float spread = clamp(params[SPREAD_PARAM].getValue() + 0.2f * inputs[SPREAD_INPUT].getVoltage(), 0.f, 1.f);
		float glide = params[GLIDE_PARAM].getValue();
		float k = glide <= 0.f ? 1.f : 1.f - std::exp(-dt / (0.5f * glide * glide));
		for (int i = 0; i < N; i++) {
			if (!outputs[X_OUTPUT + i].isConnected() && !outputs[Y_OUTPUT + i].isConnected())
				continue;
			float px = 0.f, py = 0.f;
			// the random paths get four different walks, the others four places on one path
			double q = kind >= 6 ? phase + std::round(4.0 * 97.0 * i * spread) / 4.0 : phase + 0.25 * i * spread;
			place(kind, q, px, py);
			x[i] += (px * w - x[i]) * k;
			y[i] += (py * h - y[i]) * k;
			outputs[X_OUTPUT + i].setVoltage(x[i]);
			outputs[Y_OUTPUT + i].setVoltage(y[i]);
		}
		int64_t e = edges(kind, phase) * PATHS + kind;
		if (lastEdge != INT64_MIN && e != lastEdge && (e - lastEdge) % PATHS == 0)
			edgePulse.trigger(0.01f);
		lastEdge = e;
		outputs[EDGE_OUTPUT].setVoltage(edgePulse.process(dt) ? 10.f : 0.f);
	}
};

struct MotionWidget : TheiaWidget {
	MotionWidget(Motion* module) {
		begin(module, 10, "MOTION", ACC_SYS);
		TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(2.5f, 12.f)));
		d->box.size = mm2px(Vec(W - 5.f, 6.f));
		d->color = ACC_SYS;
		d->text = [module]() { return module ? module->readout() : std::string("Circle  3.2 s"); };
		addChild(d);
		smallKnob(col(0, 4), 29.f, Motion::PATH_PARAM, "PATH");
		static const char* names[4] = {"SPEED", "WIDTH", "HEIGHT", "SPREAD"};
		for (int i = 0; i < 3; i++) {
			smallKnob(col(i + 1, 4), 29.f, Motion::SPEED_PARAM + i, names[i]);
			in(col(i + 1, 4), 40.f, Motion::SPEED_INPUT + i, "");
		}
		in(col(0, 4), 55.f, Motion::CLOCK_INPUT, "CLOCK");
		in(col(1, 4), 55.f, Motion::RESET_INPUT, "RESET");
		smallKnob(col(2, 4), 55.f, Motion::GLIDE_PARAM, "GLIDE");
		smallKnob(col(3, 4), 55.f, Motion::SPREAD_PARAM, "SPREAD");
		in(col(3, 4), 66.f, Motion::SPREAD_INPUT, "");
		out(col(0, 4), 69.f, Motion::EDGE_OUTPUT, "EDGE");
		divider(76.f);
		for (int i = 0; i < Motion::N; i++) {
			out(col(i, 4), 91.f, Motion::X_OUTPUT + i, string::f("X %d", i + 1));
			out(col(i, 4), 109.f, Motion::Y_OUTPUT + i, string::f("Y %d", i + 1));
		}
	}
};

Model* modelMotion = createModel<Motion, MotionWidget>("Motion");

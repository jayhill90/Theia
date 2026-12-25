#include "Theia.hpp"
#include "Widgets.hpp"
#include "Video.hpp"
#include "Audio.hpp"
#include "Recorder.hpp"
#include <osdialog.h>

using namespace theia;

#define THEIA_ENUMS_END LIGHTS_LEN = 0

// ---------------------------------------------------------------- Soften (horizontal softener / enhancer)

struct Soften : TheiaModule {
	enum ParamId { AMOUNT_PARAM, WIDTH_PARAM, AXIS_PARAM, PARAMS_LEN };
	enum InputId { CV_INPUT, IN_INPUT, WIDTH_INPUT = IN_INPUT + 3, INPUTS_LEN };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN = OUT_OUTPUT + 3 };
	enum { THEIA_ENUMS_END };

	Soften() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(AMOUNT_PARAM, -1.f, 1.f, 0.5f, "Enhance < > soften");
		configParam(WIDTH_PARAM, 0.f, 1.f, 0.3f, "Filter width");
		configSwitch(AXIS_PARAM, 0.f, 1.f, 0.f, "Works", {"Along each line", "Down each column"});
		configInput(CV_INPUT, "Amount");
		configInput(WIDTH_INPUT, "Filter width");
		for (int i = 0; i < 3; i++) {
			configInput(IN_INPUT + i, string::f("Signal %d", i + 1));
			configOutput(OUT_OUTPUT + i, string::f("Filtered %d", i + 1));
		}
		for (int i = 0; i < 3; i++)
			configBypass(IN_INPUT + i, OUT_OUTPUT + i);
		rgbIn(IN_INPUT, IN_INPUT + 1, IN_INPUT + 2);
		rgbOut(OUT_OUTPUT, OUT_OUTPUT + 1, OUT_OUTPUT + 2);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int i = clamp(o, 0, 2);
		if (!b.isConnected(this, IN_INPUT + i))
			return "0.0";
		std::string f = b.func(this, IN_INPUT + i, 5);
		// tap spacing: 1 px .. 3% of the line
		std::string d = b.shared(this, "d", "vec2", [&]() {
			std::string wd = b.tmp("clamp(" + b.par(this, WIDTH_PARAM) + " + " + b.in(this, WIDTH_INPUT) + ", 0.0, 1.0)");
			std::string k = "0.03 * " + wd + " * " + wd;
			return "mix(vec2(1.0 / uRes.x + " + k + ", 0.0), vec2(0.0, 1.0 / uRes.y + " + k + " * uRes.x / uRes.y), " + b.par(this, AXIS_PARAM) + ")";
		});
		std::string a = b.shared(this, "a", "float", [&]() {
			return "clamp(" + b.par(this, AMOUNT_PARAM) + " + " + b.in(this, CV_INPUT) + ", -1.0, 1.0)";
		});
		std::string c = b.tmp(f + "(p)");
		std::string blur = b.tmp("0.4 * " + c + " + 0.24 * (" + f + "(p - " + d + ") + " + f + "(p + " + d + ")) + 0.06 * (" + f + "(p - 2.0 * " + d + ") + " + f + "(p + 2.0 * " + d + "))");
		return c + " + (" + blur + " - " + c + ") * " + a + " * (" + a + " >= 0.0 ? 1.0 : 3.0)";
	}
};

struct SoftenWidget : TheiaWidget {
	SoftenWidget(Soften* module) {
		begin(module, 8, "SOFTEN", ACC_SPACE);
		knob(col(0, 2), 27.f, Soften::AMOUNT_PARAM, "SHARP SOFT");
		knob(col(1, 2), 27.f, Soften::WIDTH_PARAM, "WIDTH");
		in(col(0, 2), 45.f, Soften::CV_INPUT, "CV");
		in(col(1, 2), 45.f, Soften::WIDTH_INPUT, "CV");
		divider(55.f);
		for (int i = 0; i < 3; i++) {
			float y = 68.f + 18.f * i;
			if (i == 0) {
				sw2(col(0, 1), y, Soften::AXIS_PARAM, "V");
				label(col(0, 1), y + 6.f, "H", 7.5f);
			}
			in(col(0, 2), y, Soften::IN_INPUT + i, "IN");
			out(col(1, 2), y, Soften::OUT_OUTPUT + i, "OUT");
		}
	}
};

Model* modelSoften = createModel<Soften, SoftenWidget>("Soften");

// ---------------------------------------------------------------- Bent (overdriven, misbehaving enhancer)

struct Bent : TheiaModule {
	enum ParamId { DRIVE_PARAM, DELAY_PARAM, RING_PARAM, AXIS_PARAM, PARAMS_LEN };
	enum InputId { CV_INPUT, IN_INPUT, DELAY_INPUT = IN_INPUT + 3, RING_INPUT, INPUTS_LEN };
	enum OutputId { OUT_OUTPUT, OUTPUTS_LEN = OUT_OUTPUT + 3 };
	enum { THEIA_ENUMS_END };

	Bent() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(DRIVE_PARAM, 0.f, 1.f, 0.3f, "Drive");
		configParam(DELAY_PARAM, 0.f, 1.f, 0.2f, "Delay");
		configParam(RING_PARAM, 0.f, 1.f, 0.f, "Ringing");
		configSwitch(AXIS_PARAM, 0.f, 1.f, 0.f, "Works", {"Along each line", "Down each column"});
		configInput(CV_INPUT, "Drive");
		configInput(DELAY_INPUT, "Delay");
		configInput(RING_INPUT, "Ringing");
		for (int i = 0; i < 3; i++) {
			configInput(IN_INPUT + i, string::f("Signal %d", i + 1));
			configOutput(OUT_OUTPUT + i, string::f("Bent %d", i + 1));
		}
		for (int i = 0; i < 3; i++)
			configBypass(IN_INPUT + i, OUT_OUTPUT + i);
		rgbIn(IN_INPUT, IN_INPUT + 1, IN_INPUT + 2);
		rgbOut(OUT_OUTPUT, OUT_OUTPUT + 1, OUT_OUTPUT + 2);
		initTaps();
	}

	std::string emit(Builder& b, int o) override {
		int i = clamp(o, 0, 2);
		if (!b.isConnected(this, IN_INPUT + i))
			return "0.0";
		std::string f = b.func(this, IN_INPUT + i, 3);
		std::string d = b.shared(this, "d", "vec2", [&]() {
			std::string dl = b.tmp("clamp(" + b.par(this, DELAY_PARAM) + " + " + b.in(this, DELAY_INPUT) + ", 0.0, 1.0)");
			std::string k = "0.12 * " + dl + " * " + dl;
			return "mix(vec2(1.0 / uRes.x + " + k + ", 0.0), vec2(0.0, 1.0 / uRes.y + " + k + " * uRes.x / uRes.y), " + b.par(this, AXIS_PARAM) + ")";
		});
		std::string g = b.shared(this, "g", "float", [&]() {
			return "12.0 * max(" + b.par(this, DRIVE_PARAM) + " + " + b.in(this, CV_INPUT) + ", 0.0)";
		});
		std::string c = b.tmp(f + "(p)");
		std::string c1 = b.tmp(f + "(p - " + d + ")");
		std::string c2 = b.tmp(f + "(p - 2.0 * " + d + ")");
		// edge signal overdriven back into the picture, with an echo of itself, then folded like a clipping op-amp that wraps
		return "fold(" + c + " + " + g + " * (" + c + " - " + c1 + ") + 4.0 * max(" + b.par(this, RING_PARAM) + " + " + b.in(this, RING_INPUT) + ", 0.0) * (" + c1 + " - " + c2 + ") * sin(40.0 * " + c2 + "))";
	}
};

struct BentWidget : TheiaWidget {
	BentWidget(Bent* module) {
		begin(module, 8, "BENT", ACC_SPACE);
		smallKnob(col(0, 3), 26.f, Bent::DRIVE_PARAM, "DRIVE");
		smallKnob(col(1, 3), 26.f, Bent::DELAY_PARAM, "DELAY");
		smallKnob(col(2, 3), 26.f, Bent::RING_PARAM, "RING");
		in(col(0, 3), 43.f, Bent::CV_INPUT, "CV");
		in(col(1, 3), 43.f, Bent::DELAY_INPUT, "CV");
		in(col(2, 3), 43.f, Bent::RING_INPUT, "CV");
		divider(55.f);
		for (int i = 0; i < 3; i++) {
			float y = 68.f + 18.f * i;
			if (i == 0) {
				sw2(col(0, 1), y, Bent::AXIS_PARAM, "V");
				label(col(0, 1), y + 6.f, "H", 7.5f);
			}
			in(col(0, 2), y, Bent::IN_INPUT + i, "IN");
			out(col(1, 2), y, Bent::OUT_OUTPUT + i, "OUT");
		}
	}
};

Model* modelBent = createModel<Bent, BentWidget>("Bent");

// ---------------------------------------------------------------- Feedback (previous output frame)

struct Feedback : TheiaModule {
	enum ParamId { ZOOM_PARAM, ROTATE_PARAM, X_PARAM, Y_PARAM, PARAMS_LEN };
	enum InputId { ZOOM_INPUT, ROTATE_INPUT, X_INPUT, Y_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, LUMA_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	Feedback() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(ZOOM_PARAM, -1.f, 1.f, 0.f, "Zoom", "x", 2.f);
		configParam(ROTATE_PARAM, -180.f, 180.f, 0.f, "Rotate", " deg");
		configParam(X_PARAM, -1.f, 1.f, 0.f, "X shift");
		configParam(Y_PARAM, -1.f, 1.f, 0.f, "Y shift");
		configInput(ZOOM_INPUT, "Zoom");
		configInput(ROTATE_INPUT, "Rotate (5 V = full turn)");
		configInput(X_INPUT, "X shift");
		configInput(Y_INPUT, "Y shift");
		configOutput(R_OUTPUT, "Previous frame red");
		configOutput(G_OUTPUT, "Previous frame green");
		configOutput(B_OUTPUT, "Previous frame blue");
		configOutput(LUMA_OUTPUT, "Previous frame luma");
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	/** The picture goes round once per frame. In matched formats a slower frame rate turns it further each time. */
	float tempo = 1.f;
	void frame(const FrameInfo& fi) override {
		tempo = (float) fi.tempo;
	}

	std::string emit(Builder& b, int o) override {
		std::string c = b.shared(this, "c", "vec3", [&]() {
			std::string k = b.uni([this]() { return tempo; });
			std::string ang = b.tmp(k + " * (0.0174532925 * " + b.par(this, ROTATE_PARAM) + " + 6.2831853 * " + b.in(this, ROTATE_INPUT) + ")");
			std::string zoom = b.tmp("exp2(" + k + " * (" + b.par(this, ZOOM_PARAM) + " + " + b.in(this, ZOOM_INPUT) + "))");
			std::string asp = "(uRes.x / uRes.y)";
			std::string q = b.tmp("(p - 0.5) * vec2(" + asp + ", 1.0) / " + zoom, "vec2");
			std::string r = b.tmp("vec2(" + q + ".x * cos(" + ang + ") - " + q + ".y * sin(" + ang + "), " + q + ".x * sin(" + ang + ") + " + q + ".y * cos(" + ang + "))", "vec2");
			return "prevFrameOf(" + b.prev() + ", " + r + " / vec2(" + asp + ", 1.0) + 0.5 - 0.5 * " + k + " * vec2(" + b.par(this, X_PARAM) + " + " + b.in(this, X_INPUT) + ", " + b.par(this, Y_PARAM) + " + " + b.in(this, Y_INPUT) + "))";
		});
		switch (o) {
			case R_OUTPUT: return c + ".r";
			case G_OUTPUT: return c + ".g";
			case B_OUTPUT: return c + ".b";
			default: return "dot(" + c + ", vec3(0.299, 0.587, 0.114))";
		}
	}
};

struct FeedbackWidget : TheiaWidget {
	FeedbackWidget(Feedback* module) {
		begin(module, 8, "FEEDBACK", ACC_SPACE);
		smallKnob(col(0, 2), 25.f, Feedback::ZOOM_PARAM, "ZOOM");
		smallKnob(col(1, 2), 25.f, Feedback::ROTATE_PARAM, "ROTATE");
		in(col(0, 2), 40.f, Feedback::ZOOM_INPUT, "");
		in(col(1, 2), 40.f, Feedback::ROTATE_INPUT, "");
		smallKnob(col(0, 2), 56.f, Feedback::X_PARAM, "X");
		smallKnob(col(1, 2), 56.f, Feedback::Y_PARAM, "Y");
		in(col(0, 2), 71.f, Feedback::X_INPUT, "");
		in(col(1, 2), 71.f, Feedback::Y_INPUT, "");
		divider(79.f);
		out(colM(0, 4), 96.f, Feedback::R_OUTPUT, "R");
		out(colM(1, 4), 96.f, Feedback::G_OUTPUT, "G");
		out(colM(2, 4), 96.f, Feedback::B_OUTPUT, "B");
		out(colM(3, 4), 96.f, Feedback::LUMA_OUTPUT, "Y");
	}
};

Model* modelFeedback = createModel<Feedback, FeedbackWidget>("Feedback");

// ---------------------------------------------------------------- Image (still image / video file source)

struct StillImage : TheiaModule {
	enum ParamId { ZOOM_PARAM, X_PARAM, Y_PARAM, RATE_PARAM, LOOP_PARAM, PARAMS_LEN };
	enum InputId { ZOOM_INPUT, X_INPUT, Y_INPUT, RATE_INPUT, RESTART_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, LUMA_OUTPUT, END_OUTPUT, LEFT_OUTPUT, RIGHT_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	// UI-thread state
	std::string path;
	bool pathDirty = false;
	unsigned tex = 0;
	int imgW = 1, imgH = 1;
	float sx = 1.f, sy = 1.f;
	// video playback bookkeeping, UI thread
	bool isVideo = false;
	bool videoFailed = false;
	double patchFps = 60.0;
	/** Largest size worth decoding video at: the picture size, at least 1280x720. */
	int boxW = 1280, boxH = 720;
	int64_t lastVideoFrame = -1;
	int pendingFrames = 0;
	double pendingAcc = 0.0;
	/** Set by the engine when RESTART is triggered, cleared by the widget. */
	std::atomic<bool> restartReq{false};
	dsp::SchmittTrigger restartTrigger;
	/** A play-once video has finished and is holding its last frame. UI thread. */
	bool videoEnded = false;

	// audio file playback, on the engine thread
	bool isAudio = false; // UI thread
	std::shared_ptr<AudioClip> clip;
	/** Held by the UI only while it swaps `clip`; the engine never waits for it. */
	std::mutex clipMutex;
	double audioPos = 0.0;
	float audioGain = 0.f;
	std::atomic<bool> audioRestart{false};
	std::atomic<bool> audioEnded{false};
	/** Position in seconds, for the display. */
	std::atomic<float> audioTime{0.f};

	/** UI thread. The old clip is freed here, never on the engine thread. */
	void setClip(std::shared_ptr<AudioClip> c) {
		{
			std::lock_guard<std::mutex> lock(clipMutex);
			std::swap(clip, c);
			audioPos = 0.0;
			audioEnded = false;
			audioTime = 0.f;
		}
	}

	bool isVoltageOutput(int o) override {
		return o == LEFT_OUTPUT || o == RIGHT_OUTPUT;
	}

	StillImage() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configParam(ZOOM_PARAM, -2.f, 2.f, 0.f, "Zoom", "x", 2.f);
		configParam(X_PARAM, -1.f, 1.f, 0.f, "X scroll");
		configParam(Y_PARAM, -1.f, 1.f, 0.f, "Y scroll");
		configInput(ZOOM_INPUT, "Zoom");
		configInput(X_INPUT, "X scroll");
		configInput(Y_INPUT, "Y scroll");
		configParam(RATE_PARAM, 0.f, 4.f, 1.f, "Playback speed (0 = paused)", "x");
		configInput(RATE_INPUT, "Playback speed (CV)");
		configSwitch(LOOP_PARAM, 0.f, 1.f, 1.f, "Playback", {"Play once (video holds its last frame)", "Loop"});
		configInput(RESTART_INPUT, "Restart (trigger)");
		configOutput(END_OUTPUT, "End (high once a play-once file has finished)");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		configOutput(LUMA_OUTPUT, "Luma");
		configOutput(LEFT_OUTPUT, "Audio left (sound of an audio file)");
		configOutput(RIGHT_OUTPUT, "Audio right (sound of an audio file)");
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	void process(const ProcessArgs& args) override {
		TheiaModule::process(args);
		bool trig = restartTrigger.process(inputs[RESTART_INPUT].getVoltage(), 0.1f, 1.f);
		if (trig) {
			restartReq.store(true, std::memory_order_relaxed);
			audioRestart.store(true, std::memory_order_relaxed);
		}
		playAudio(args);
	}

	void playAudio(const ProcessArgs& args) {
		std::unique_lock<std::mutex> lock(clipMutex, std::try_to_lock);
		if (!lock.owns_lock() || !clip) {
			outputs[LEFT_OUTPUT].setVoltage(0.f);
			outputs[RIGHT_OUTPUT].setVoltage(0.f);
			return;
		}
		if (audioRestart.load(std::memory_order_relaxed)) {
			audioRestart.store(false, std::memory_order_relaxed);
			audioPos = 0.0;
			audioEnded.store(false, std::memory_order_relaxed);
		}
		bool loop = params[LOOP_PARAM].getValue() > 0.5f;
		bool done = clip->complete.load(std::memory_order_acquire);
		int64_t n = clip->count();
		float rate = clamp(params[RATE_PARAM].getValue() + 0.8f * cvVoltage(RATE_INPUT), 0.f, 4.f);
		float l = 0.f, r = 0.f;
		bool playing = false;
		if (n > 0) {
			if (done && audioPos >= (double) n) {
				if (loop) {
					audioPos = std::fmod(audioPos, (double) n);
					audioEnded.store(false, std::memory_order_relaxed);
				}
				else {
					audioPos = (double) n;
					audioEnded.store(true, std::memory_order_relaxed);
				}
			}
			int64_t i = (int64_t) audioPos;
			// while the file is still being read, wait for it rather than play a gap
			if (i < n && (done || i + 2 < n)) {
				playing = rate > 0.f;
				float f = (float) (audioPos - (double) i);
				auto get = [&](int64_t k, int ch) {
					if (k < 0)
						k = (loop && done) ? k + n : 0;
					else if (k >= n)
						k = loop ? k % n : n - 1;
					return clip->at(clamp64(k, n), ch);
				};
				// 4-point Hermite; at normal speed and matching sample rates f is 0 and the file comes out unchanged
				auto interp = [&](int ch) {
					float b = get(i, ch);
					if (f == 0.f)
						return b;
					float a = get(i - 1, ch), c = get(i + 1, ch), d = get(i + 2, ch);
					float c1 = 0.5f * (c - a), c2 = a - 2.5f * b + 2.f * c - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - c);
					return ((c3 * f + c2) * f + c1) * f + b;
				};
				l = interp(0);
				r = interp(1);
				audioPos += (double) rate * clip->rate * args.sampleTime;
			}
		}
		// fade over about 2 ms when playback pauses or resumes, so it does not click or hold a DC level
		float goal = playing ? 1.f : 0.f;
		audioGain += clamp(goal - audioGain, -500.f * args.sampleTime, 500.f * args.sampleTime);
		outputs[LEFT_OUTPUT].setVoltage(5.f * audioGain * l);
		outputs[RIGHT_OUTPUT].setVoltage(5.f * audioGain * r);
		// works with or without an Output module in the patch
		outputs[END_OUTPUT].setVoltage(audioEnded.load(std::memory_order_relaxed) ? 5.f : 0.f);
		audioTime.store((float) (audioPos / clip->rate), std::memory_order_relaxed);
	}

	static int64_t clamp64(int64_t k, int64_t n) {
		return std::max((int64_t) 0, std::min(k, n - 1));
	}

	void frame(const FrameInfo& fi) override {
		// how many video frames the picture has moved on; the widget feeds that many decoded frames
		patchFps = fi.fps;
		boxW = std::max(fi.w, 1280);
		boxH = std::max(fi.h, 720);
		if (lastVideoFrame >= 0 && fi.frame > lastVideoFrame) {
			// playback speed: below 1 frames are held, above 1 frames are skipped
			double rate = clamp(params[RATE_PARAM].getValue() + 0.8f * cvVoltage(RATE_INPUT), 0.f, 4.f);
			pendingAcc += rate * (double) std::min(fi.frame - lastVideoFrame, (int64_t) 8);
			int n = (int) std::floor(pendingAcc);
			pendingAcc -= n;
			pendingFrames = std::min(pendingFrames + n, 16);
		}
		lastVideoFrame = fi.frame;
		// cover-fit the image into the frame
		float fa = (float) fi.w / fi.h;
		float ia = (float) imgW / std::max(imgH, 1);
		sx = 1.f;
		sy = 1.f;
		if (fa > ia)
			sy = ia / fa;
		else
			sx = fa / ia;
	}

	std::string emit(Builder& b, int o) override {
		if (o == END_OUTPUT)
			return b.uni([this]() { return (videoEnded || audioEnded.load(std::memory_order_relaxed)) ? 1.f : 0.f; });
		if (isVoltageOutput(o))
			return "0.0";
		std::string c = b.shared(this, "c", "vec3", [&]() {
			std::string s = b.sampler([this]() { return tex; });
			std::string ux = b.uni([this]() { return sx; });
			std::string uy = b.uni([this]() { return sy; });
			std::string have = b.uni([this]() { return tex ? 1.f : 0.f; });
			return "texture2D(" + s + ", (p - 0.5) * vec2(" + ux + ", " + uy + ") / exp2(" + b.par(this, ZOOM_PARAM) + " + " + b.in(this, ZOOM_INPUT) + ") + 0.5 + vec2(" + b.par(this, X_PARAM) + " + " + b.in(this, X_INPUT) + ", " + b.par(this, Y_PARAM) + " + " + b.in(this, Y_INPUT) + ")).rgb * " + have;
		});
		switch (o) {
			case R_OUTPUT: return c + ".r";
			case G_OUTPUT: return c + ".g";
			case B_OUTPUT: return c + ".b";
			default: return "dot(" + c + ", vec3(0.299, 0.587, 0.114))";
		}
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "path", json_string(path.c_str()));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		json_t* pathJ = json_object_get(rootJ, "path");
		if (pathJ) {
			path = json_string_value(pathJ);
			pathDirty = true;
		}
	}
};

struct ImageWidget : TheiaWidget {
	int img = -1;
	GLuint videoTex = 0;
	int videoW = 0, videoH = 0;
	VideoReader reader;
	double readerFps = 0.0;
	bool readerLoop = true;
	int readerW = 0, readerH = 0;

	ImageWidget(StillImage* module) {
		begin(module, 8, "SOURCE", ACC_GEN);
		TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(2.5f, 12.5f)));
		d->box.size = mm2px(Vec(W - 5.f, 6.f));
		d->color = ACC_GEN;
		d->size = 7.5f;
		d->text = [module]() {
			if (!module || module->path.empty())
				return std::string("right-click: load");
			if (module->videoFailed)
				return std::string(module->isAudio ? "audio failed / no ffmpeg" : "video failed / no ffmpeg");
			if (module->isAudio) {
				int t = (int) module->audioTime.load(std::memory_order_relaxed);
				return string::f("%d:%02d ", t / 60, t % 60) + system::getFilename(module->path);
			}
			if (!module->tex)
				return std::string(module->isVideo ? "loading..." : "load failed");
			return system::getFilename(module->path);
		};
		addChild(d);
		smallKnob(colM(0, 4), 33.f, StillImage::ZOOM_PARAM, "ZOOM");
		smallKnob(colM(1, 4), 33.f, StillImage::X_PARAM, "X");
		smallKnob(colM(2, 4), 33.f, StillImage::Y_PARAM, "Y");
		smallKnob(colM(3, 4), 33.f, StillImage::RATE_PARAM, "RATE");
		in(colM(0, 4), 49.f, StillImage::ZOOM_INPUT, "");
		in(colM(1, 4), 49.f, StillImage::X_INPUT, "");
		in(colM(2, 4), 49.f, StillImage::Y_INPUT, "");
		in(colM(3, 4), 49.f, StillImage::RATE_INPUT, "");
		sw2(colM(0, 4), 66.f, StillImage::LOOP_PARAM, "LOOP");
		label(colM(0, 4), 72.f, "ONCE", 6.f, COL_DIM);
		in(colM(1, 4) + 3.f, 66.f, StillImage::RESTART_INPUT, "RESTART");
		out(colM(3, 4), 66.f, StillImage::END_OUTPUT, "END");
		divider(78.f);
		out(colM(0, 4), 91.f, StillImage::R_OUTPUT, "R");
		out(colM(1, 4), 91.f, StillImage::G_OUTPUT, "G");
		out(colM(2, 4), 91.f, StillImage::B_OUTPUT, "B");
		out(colM(3, 4), 91.f, StillImage::LUMA_OUTPUT, "Y");
		out(colM(1, 4), 109.f, StillImage::LEFT_OUTPUT, "AUD L");
		out(colM(2, 4), 109.f, StillImage::RIGHT_OUTPUT, "AUD R");
	}

	void unload(StillImage* m) {
		reader.stop();
		readerFps = 0.0;
		if (m) {
			m->tex = 0;
			m->videoFailed = false;
			m->videoEnded = false;
			m->setClip(NULL);
		}
		if (img >= 0 && APP->window && APP->window->vg)
			nvgDeleteImage(APP->window->vg, img);
		img = -1;
		if (videoTex)
			glDeleteTextures(1, &videoTex);
		videoTex = 0;
		videoW = videoH = 0;
	}

	~ImageWidget() {
		unload(dynamic_cast<StillImage*>(module));
	}

	void uploadVideoFrame(StillImage* m, const VideoReader::Frame& f) {
		GLint prevTex = 0, prevAlign = 4, prevRowLen = 0;
		glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevAlign);
		glGetIntegerv(GL_UNPACK_ROW_LENGTH, &prevRowLen);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
		if (!videoTex || f.w != videoW || f.h != videoH) {
			if (videoTex)
				glDeleteTextures(1, &videoTex);
			glGenTextures(1, &videoTex);
			glBindTexture(GL_TEXTURE_2D, videoTex);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, f.w, f.h, 0, GL_RGB, GL_UNSIGNED_BYTE, f.rgb.data());
			videoW = f.w;
			videoH = f.h;
		}
		else {
			glBindTexture(GL_TEXTURE_2D, videoTex);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, f.w, f.h, GL_RGB, GL_UNSIGNED_BYTE, f.rgb.data());
		}
		glBindTexture(GL_TEXTURE_2D, prevTex);
		glPixelStorei(GL_UNPACK_ALIGNMENT, prevAlign);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, prevRowLen);
		m->imgW = f.w;
		m->imgH = f.h;
		m->tex = videoTex;
	}

	void step() override {
		StillImage* m = dynamic_cast<StillImage*>(module);
		if (m && m->pathDirty) {
			m->pathDirty = false;
			unload(m);
			m->isVideo = !m->path.empty() && VideoReader::isVideoPath(m->path);
			m->isAudio = !m->path.empty() && AudioClip::isAudioPath(m->path);
			m->pendingFrames = 1;
			if (m->isAudio) {
				std::string ff = Recorder::findFfmpeg("");
				if (ff.empty() || !system::exists(m->path)) {
					m->videoFailed = true;
				}
				else {
					// decode at Rack's own rate when it is 44.1 or 48 kHz, so nothing is resampled at normal speed
					int rate = clamp((int) std::round(APP->engine->getSampleRate()), 44100, 48000);
					m->setClip(std::make_shared<AudioClip>(ff, m->path, rate));
				}
			}
			else if (!m->path.empty() && !m->isVideo) {
				NVGcontext* vg = APP->window->vg;
				img = nvgCreateImage(vg, m->path.c_str(), NVG_IMAGE_REPEATX | NVG_IMAGE_REPEATY);
				if (img > 0) {
					nvgImageSize(vg, img, &m->imgW, &m->imgH);
					m->tex = nvglImageHandleGL2(vg, img);
				}
				else {
					img = -1;
				}
			}
		}
		if (m && m->isAudio && m->clip && m->clip->failed.load())
			m->videoFailed = true;
		if (m && m->isVideo && !m->videoFailed) {
			// (re)start the decoder at the patch frame rate
			bool loop = m->params[StillImage::LOOP_PARAM].getValue() > 0.5f;
			bool restart = m->restartReq.exchange(false);
			if (readerFps != m->patchFps || readerLoop != loop || readerW != m->boxW || readerH != m->boxH || restart) {
				std::string ff = Recorder::findFfmpeg("");
				if (ff.empty() || !system::exists(m->path)) {
					m->videoFailed = true;
				}
				else {
					reader.start(ff, m->path, m->patchFps, loop, m->boxW, m->boxH);
					readerW = m->boxW;
					readerH = m->boxH;
					readerFps = m->patchFps;
					readerLoop = loop;
					m->pendingFrames = std::max(m->pendingFrames, 1);
				}
			}
			if (reader.failed.load())
				m->videoFailed = true;
			// advance by as many frames as the picture did; show the newest
			VideoReader::Frame f, latest;
			bool got = false;
			while (m->pendingFrames > 0 && reader.pop(f)) {
				m->pendingFrames--;
				latest = std::move(f);
				got = true;
			}
			if (got)
				uploadVideoFrame(m, latest);
			// END goes high only when the last frame is on screen, not when decoding finishes
			m->videoEnded = reader.drained();
		}
		TheiaWidget::step();
	}

	void appendContextMenu(ui::Menu* menu) override {
		StillImage* m = dynamic_cast<StillImage*>(module);
		if (!m)
			return;
		TheiaWidget::appendContextMenu(menu);
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuItem("Load image, video or audio...", "", [m]() {
			// no comma in the name: osdialog aborts on it
			osdialog_filters* filters = osdialog_filters_parse("Image / video / audio:png,jpg,jpeg,bmp,tga,gif,mp4,mov,m4v,mkv,avi,webm,mpg,mpeg,wav,aif,aiff,aifc,flac,mp3,m4a,aac,ogg,oga,opus,wma,caf");
			char* p = osdialog_file(OSDIALOG_OPEN, NULL, NULL, filters);
			osdialog_filters_free(filters);
			if (p) {
				m->path = p;
				m->pathDirty = true;
				std::free(p);
			}
		}));
		menu->addChild(createMenuItem("Restart", "", [m]() {
			if (m->isAudio)
				m->audioRestart = true;
			else
				m->pathDirty = true;
		}, !m->isVideo && !m->isAudio));
		menu->addChild(createMenuItem("Clear", "", [m]() {
			m->path = "";
			m->pathDirty = true;
		}));
	}
};

Model* modelImage = createModel<StillImage, ImageWidget>("Image");

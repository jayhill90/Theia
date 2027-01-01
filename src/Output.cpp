#include <cstring>
#include "Theia.hpp"
#include "Widgets.hpp"
#include "Recorder.hpp"
#include <osdialog.h>

using namespace theia;

// Texture sharing with other applications: Syphon on macOS, Spout on Windows.
#if defined THEIA_SYPHON || defined THEIA_SPOUT
#define THEIA_SHARE 1
extern "C" {
void* theiaShareCreate(const char* name);
void theiaSharePublish(void* server, unsigned tex, int w, int h);
void theiaShareDestroy(void* server);
}
#endif

// ---------------------------------------------------------------- module

struct TheiaOutput : TheiaModule {
	enum ParamId { WINDOW_PARAM, FULL_PARAM, REC_PARAM, SYPHON_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, L_INPUT, RIGHT_INPUT, START_INPUT, STOP_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, Y_OUTPUT, OUTPUTS_LEN };
	enum LightId { WINDOW_LIGHT, FULL_LIGHT, REC_LIGHT, SYPHON_LIGHT, LIGHTS_LEN };

	AudioRing audioRing;
	std::atomic<bool> audioOn{false};
	/** This Output's most recent finished frame, set by its renderer. UI thread. */
	unsigned frameTex = 0;

	// settings, UI thread
	int monitor = 0;
	int codec = Recorder::H264;
	bool vsync = false;
	/** Keep the output window above other windows. */
	bool onTop = false;
	std::string ffmpegPath;
	std::string recordDir;
	/** 0 = 8 bits per colour, 1 = 16-bit float for the picture and picture memories (smoother feedback). */
	int precision = 1;
	/** 0, 1, 2 = 96, 192, 384 steps per line for Counter, Shift, Latch and clocked oscillators. */
	int logicDetail = 0;
	/** Record every frame in order, driving the engine one video frame at a time. */
	bool exactRec = false;
	/** The START jack: false = a trigger starts recording (and stops it, if nothing is patched to STOP); true = records while the voltage is high. */
	bool startIsGate = false;
	dsp::SchmittTrigger startTrigger, stopTrigger;
	bool startHigh = false;

	TheiaOutput() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(WINDOW_PARAM, 0.f, 1.f, 0.f, "Output window", {"Closed", "Open"});
		configSwitch(FULL_PARAM, 0.f, 1.f, 0.f, "Fullscreen (F or Esc in the output window)", {"Off", "On"});
		configSwitch(REC_PARAM, 0.f, 1.f, 0.f, "Record to file", {"Stopped", "Recording"});
		configSwitch(SYPHON_PARAM, 0.f, 1.f, 0.f, "Share the picture with other apps (Syphon on macOS, Spout on Windows)", {"Off", "On"});
		configInput(R_INPUT, "Red (alone: monochrome)");
		configInput(G_INPUT, "Green");
		configInput(B_INPUT, "Blue");
		configInput(L_INPUT, "Audio left (recorded)");
		configInput(RIGHT_INPUT, "Audio right (recorded)");
		configInput(START_INPUT, "Start recording (trigger; also stops it when nothing is patched to STOP)");
		configInput(STOP_INPUT, "Stop recording (trigger)");
		configOutput(R_OUTPUT, "Red of this picture, for further processing");
		configOutput(G_OUTPUT, "Green of this picture, for further processing");
		configOutput(B_OUTPUT, "Blue of this picture, for further processing");
		configOutput(Y_OUTPUT, "This picture in black and white (luma), for further processing");
		configBypass(R_INPUT, R_OUTPUT);
		configBypass(G_INPUT, G_OUTPUT);
		configBypass(B_INPUT, B_OUTPUT);
		rgbIn(R_INPUT, G_INPUT, B_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	/** One colour channel of the picture as patched: with only R connected the picture is monochrome. */
	std::string channel(Builder& b, int ch) {
		bool mono = !b.isConnected(this, G_INPUT) && !b.isConnected(this, B_INPUT);
		if (ch == 0 || mono)
			return b.in(this, R_INPUT);
		return b.in(this, ch == 1 ? G_INPUT : B_INPUT);
	}

	/** Thru outputs: the finished picture's channels, so it can be processed again and sent to another Output. */
	std::string emit(Builder& b, int o) override {
		// Anything upstream of these jacks belongs to this Output's picture, so a Feedback module
		// in that chain must read this Output's frames, not those of the Output doing the rendering.
		if (!b.outputSamplers.count(id))
			b.outputSamplers[id] = b.sampler([this]() { return frameTex; });
		b.prevStack.push_back(b.outputSamplers[id]);
		std::string e = emitThru(b, o);
		b.prevStack.pop_back();
		return e;
	}

	std::string emitThru(Builder& b, int o) {
		if (o == Y_OUTPUT) {
			std::string c = b.shared(this, "rgb", "vec3", [&]() {
				return "clamp(vec3(" + channel(b, 0) + ", " + channel(b, 1) + ", " + channel(b, 2) + "), 0.0, 1.0)";
			});
			return "dot(" + c + ", vec3(0.299, 0.587, 0.114))";
		}
		return "clamp(" + channel(b, clamp(o, 0, 2)) + ", 0.0, 1.0)";
	}

	void process(const ProcessArgs& args) override {
		tapInputs(args);
		probeOutputs(args);
		if (audioOn.load(std::memory_order_relaxed) && !audioRing.full()) {
			dsp::Frame<2> f;
			f.samples[0] = inputs[L_INPUT].getVoltage() * 0.1f;
			f.samples[1] = inputs[RIGHT_INPUT].isConnected() ? inputs[RIGHT_INPUT].getVoltage() * 0.1f : f.samples[0];
			audioRing.push(f);
		}
		// Recording from a clock's RUN output, a MIDI start and stop, or any gate. The display starts and stops
		// the recorder when it sees the button change, so this only has to press the button.
		if (inputs[START_INPUT].isConnected()) {
			bool rose = startTrigger.process(inputs[START_INPUT].getVoltage(), 0.1f, 1.f);
			bool high = startTrigger.isHigh();
			if (startIsGate) {
				if (rose)
					params[REC_PARAM].setValue(1.f);
				else if (startHigh && !high)
					params[REC_PARAM].setValue(0.f);
			}
			else if (rose) {
				bool toggles = !inputs[STOP_INPUT].isConnected();
				params[REC_PARAM].setValue((toggles && params[REC_PARAM].getValue() > 0.5f) ? 0.f : 1.f);
			}
			startHigh = high;
		}
		else {
			startHigh = false;
		}
		if (inputs[STOP_INPUT].isConnected() && stopTrigger.process(inputs[STOP_INPUT].getVoltage(), 0.1f, 1.f))
			params[REC_PARAM].setValue(0.f);
		lights[WINDOW_LIGHT].setBrightness(params[WINDOW_PARAM].getValue());
		lights[FULL_LIGHT].setBrightness(params[FULL_PARAM].getValue());
		lights[REC_LIGHT].setBrightness(params[REC_PARAM].getValue());
		lights[SYPHON_LIGHT].setBrightness(params[SYPHON_PARAM].getValue());
	}

	void paramsFromJson(json_t* rootJ) override {
		Module::paramsFromJson(rootJ);
		// never start recording just because a patch was opened
		params[REC_PARAM].setValue(0.f);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "monitor", json_integer(monitor));
		json_object_set_new(rootJ, "codec", json_integer(codec));
		json_object_set_new(rootJ, "vsync", json_boolean(vsync));
		json_object_set_new(rootJ, "onTop", json_boolean(onTop));
		json_object_set_new(rootJ, "ffmpegPath", json_string(ffmpegPath.c_str()));
		json_object_set_new(rootJ, "recordDir", json_string(recordDir.c_str()));
		json_object_set_new(rootJ, "precision", json_integer(precision));
		json_object_set_new(rootJ, "logicDetail", json_integer(logicDetail));
		json_object_set_new(rootJ, "exactRec", json_boolean(exactRec));
		json_object_set_new(rootJ, "startIsGate", json_boolean(startIsGate));
		return rootJ;
	}

	void dataFromJson(json_t* rootJ) override {
		json_t* j;
		if ((j = json_object_get(rootJ, "monitor")))
			monitor = json_integer_value(j);
		if ((j = json_object_get(rootJ, "codec")))
			codec = clamp((int) json_integer_value(j), 0, (int) Recorder::NUM_CODECS - 1);
		if ((j = json_object_get(rootJ, "vsync")))
			vsync = json_boolean_value(j);
		if ((j = json_object_get(rootJ, "onTop")))
			onTop = json_boolean_value(j);
		if ((j = json_object_get(rootJ, "ffmpegPath")))
			ffmpegPath = json_string_value(j);
		if ((j = json_object_get(rootJ, "recordDir")))
			recordDir = json_string_value(j);
		if ((j = json_object_get(rootJ, "precision")))
			precision = clamp((int) json_integer_value(j), 0, 1);
		if ((j = json_object_get(rootJ, "logicDetail")))
			logicDetail = clamp((int) json_integer_value(j), 0, 2);
		if ((j = json_object_get(rootJ, "exactRec")))
			exactRec = json_boolean_value(j);
		if ((j = json_object_get(rootJ, "startIsGate")))
			startIsGate = json_boolean_value(j);
	}
};

// ---------------------------------------------------------------- GL helpers

/** Saves and restores the GL state Rack and NanoVG rely on around our raw GL work. */
struct GLStateGuard {
	GLint fbo = 0, prog = 0, activeTex = 0;
	GLStateGuard() {
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
		glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
		glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTex);
		glPushAttrib(GL_ALL_ATTRIB_BITS);
		glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
	}
	~GLStateGuard() {
		glPopClientAttrib();
		glPopAttrib();
		glUseProgram(prog);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glActiveTexture(activeTex);
	}
};

static GLuint compileShader(GLenum type, const std::string& src, std::string& log) {
	GLuint s = glCreateShader(type);
	const char* c = src.c_str();
	glShaderSource(s, 1, &c, NULL);
	glCompileShader(s);
	GLint ok = 0;
	glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char buf[4096];
		GLsizei n = 0;
		glGetShaderInfoLog(s, sizeof(buf), &n, buf);
		log.assign(buf, n);
		glDeleteShader(s);
		return 0;
	}
	return s;
}

static GLuint linkProgram(const std::string& vsSrc, const std::string& fsSrc, std::string& log) {
	GLuint vs = compileShader(GL_VERTEX_SHADER, vsSrc, log);
	if (!vs)
		return 0;
	GLuint fs = compileShader(GL_FRAGMENT_SHADER, fsSrc, log);
	if (!fs) {
		glDeleteShader(vs);
		return 0;
	}
	GLuint p = glCreateProgram();
	glAttachShader(p, vs);
	glAttachShader(p, fs);
	glLinkProgram(p);
	glDeleteShader(vs);
	glDeleteShader(fs);
	GLint ok = 0;
	glGetProgramiv(p, GL_LINK_STATUS, &ok);
	if (!ok) {
		char buf[4096];
		GLsizei n = 0;
		glGetProgramInfoLog(p, sizeof(buf), &n, buf);
		log.assign(buf, n);
		glDeleteProgram(p);
		return 0;
	}
	return p;
}

static void drawQuad(float sx, float sy) {
	glBegin(GL_QUADS);
	glTexCoord2f(0.f, 0.f);
	glVertex2f(-sx, -sy);
	glTexCoord2f(1.f, 0.f);
	glVertex2f(sx, -sy);
	glTexCoord2f(1.f, 1.f);
	glVertex2f(sx, sy);
	glTexCoord2f(0.f, 1.f);
	glVertex2f(-sx, sy);
	glEnd();
}

// ---------------------------------------------------------------- renderer

/** One compiled shader with the bindings it needs each frame. */
/** Finished shader programs that are not in use at the moment, by source. Unplugging a cable and plugging
it back, or a change that leaves a shader as it was, then costs no compiling. */
struct ProgramShelf {
	std::vector<std::pair<std::string, GLuint>> items;

	void put(const std::string& source, GLuint prog) {
		items.push_back(std::make_pair(source, prog));
	}
	GLuint take(const std::string& source) {
		for (size_t i = 0; i < items.size(); i++) {
			if (items[i].first == source) {
				GLuint p = items[i].second;
				items.erase(items.begin() + i);
				return p;
			}
		}
		return 0;
	}
	void trim(size_t keep) {
		while (items.size() > keep) {
			glDeleteProgram(items.front().second);
			items.erase(items.begin());
		}
	}
};

struct Pass {
	GLuint prog = 0;
	std::string source;
	ProgramShelf* shelf = NULL;
	std::vector<UniformBinding> uniforms;
	std::vector<SamplerBinding> samplers;
	GLint locRes = -1, locHAct = -1, locCv = -1, locPrev = -1, locN = -1, locPad = -1;

	bool build(const std::string& fs, const Builder& b, const char* what) {
		destroy();
		std::string log;
		prog = shelf ? shelf->take(fs) : 0;
		if (!prog)
			prog = linkProgram(VERTEX_SHADER, fs, log);
		if (!prog) {
			WARN("Theia: %s shader failed to build:\n%s\n---- source ----\n%s", what, log.c_str(), fs.c_str());
			return false;
		}
		source = fs;
		uniforms = b.uniforms;
		samplers = b.samplers;
		for (UniformBinding& u : uniforms)
			u.loc = glGetUniformLocation(prog, u.name.c_str());
		for (SamplerBinding& sm : samplers)
			sm.loc = glGetUniformLocation(prog, sm.name.c_str());
		locRes = glGetUniformLocation(prog, "uRes");
		locHAct = glGetUniformLocation(prog, "uHAct");
		locCv = glGetUniformLocation(prog, "uCv");
		locPrev = glGetUniformLocation(prog, "uPrev");
		locN = glGetUniformLocation(prog, "uProbeN");
		locPad = glGetUniformLocation(prog, "uPad");
		return true;
	}

	void destroy() {
		if (prog && shelf)
			shelf->put(source, prog);
		else if (prog)
			glDeleteProgram(prog);
		prog = 0;
		source.clear();
		uniforms.clear();
		samplers.clear();
	}
};

/** Picture memory owned by a module with hasBuffer(). */
struct BufferTarget {
	TheiaModule* module = NULL;
	GLuint tex[2] = {0, 0};
	int cur = 0, w = 0, h = 0;
	bool live = false;
	bool hi = false;
	/** Frame history (see TheiaModule::historyFrames): tex[0] is one tile, `atlas` the sheet of past frames. */
	int hist = 0;
	GLuint atlas = 0;
	int tw = 0, th = 0, idx = 0;
	Pass pass;
};

/** Numbers the video frames. Counted from the start of the engine the number depends on the frame rate and the
sample rate, so changing either would throw everything that moves far back or ahead. This count just carries on.
All Outputs share it, because they share the modules. */
struct FrameCount {
	engine::Engine* engine = NULL;
	double fps = 0.0, sr = 0.0;
	int64_t shift = 0, newest = 0, newestAbs = 0;

	int64_t number(int64_t abs, double f, double s) {
		if (engine != APP->engine) {
			engine = APP->engine;
			shift = 0;
			newest = newestAbs = abs;
		}
		else if (f != fps || s != sr || abs < newestAbs - (int64_t) f) {
			shift = newest + 1 - abs;
			newestAbs = abs;
		}
		fps = f;
		sr = s;
		newestAbs = std::max(newestAbs, abs);
		newest = std::max(newest, abs + shift);
		return abs + shift;
	}
};
static FrameCount frameCount;

struct Renderer : PassHost {
	/** Part of the patch drawn into a texture before the picture itself, see Builder::func. */
	struct PrePass {
		GLuint tex = 0;
		int w = 0, h = 0;
		bool building = false, bad = false;
		Pass pass;
		/** A scan result (Builder::scanned): one texel per sample and line, or per column and sample. */
		bool scan = false;
		std::function<float()> axis;
		int steps = 96;
	};
	std::map<std::pair<int64_t, int>, PrePass> prePasses;
	/** In drawing order: each one only needs those before it. */
	std::vector<PrePass*> preOrder;
	bool preOk = true;
	/** Extra pixels around these textures, because effects also look a little past the edges of the picture. */
	int padW() const {
		return (w + 11) / 12;
	}
	int padH() const {
		return (h + 11) / 12;
	}

	TheiaOutput* module = NULL;
	GLuint fbo = 0, tex[2] = {0, 0}, cvTex = 0;
	int cur = 0, w = 0, h = 0;
	double fps = 60.0;
	Graph graph;
	uint64_t sig = 0;
	bool compiled = false;
	/** Float render targets in use / known to work on this graphics driver. */
	bool hi = false, floatOk = true;
	int builtDetail = -1;
	bool shaderError = false;
	ProgramShelf shelf;
	Pass mainPass, probePass;
	std::map<int64_t, BufferTarget> buffers;
	std::vector<CvSlot> cvSlots;
	std::vector<TheiaModule*> modules;
	// voltage probe of video outputs
	struct ProbeTarget {
		TheiaModule* module;
		int outputId;
	};
	GLuint probeTex = 0, probeFbo = 0;
	std::vector<ProbeTarget> probes;
	std::vector<uint8_t> probePixels;
	/** The scan is fetched one frame after it was drawn, so that nothing has to wait for the graphics card. */
	struct ProbeFetch {
		GLuint pbo = 0;
		std::vector<ProbeTarget> targets;
	};
	ProbeFetch fetches[2];
	int fetchNext = 0;
	int64_t lastFrame = INT64_MIN;
	/** Video frames elapsed at the last step() that rendered. */
	int advance = 0;
	std::vector<float> cvData;

	int scanSteps() const {
		return 96 << clamp(module ? module->logicDetail : 0, 0, 2);
	}

	static void makeTexture(GLuint& t, int tw, int th, GLint wrap, bool hiPrec = false) {
		glGenTextures(1, &t);
		glBindTexture(GL_TEXTURE_2D, t);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
		// 0x881A = GL_RGBA16F
		glTexImage2D(GL_TEXTURE_2D, 0, hiPrec ? 0x881A : GL_RGBA8, tw, th, 0, GL_RGBA, hiPrec ? GL_FLOAT : GL_UNSIGNED_BYTE, NULL);
	}

	void clearTexture(GLuint t) {
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
		glClearColor(0.f, 0.f, 0.f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
	}

	/** Copy what a texture held into its replacement of another size, so that trails and stored pictures survive
	a change of format. Leaves `fbo` bound for drawing. */
	void carryOver(GLuint from, int fw, int fh, GLuint to, int tw, int th) {
		if (!from || !to || fw <= 0 || fh <= 0)
			return;
		GLuint reader = 0;
		glGenFramebuffers(1, &reader);
		glDisable(GL_SCISSOR_TEST);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, reader);
		glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, from, 0);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, to, 0);
		// nearest: some modules keep numbers in there, which must not be mixed
		if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
			glBlitFramebuffer(0, 0, fw, fh, 0, 0, tw, th, GL_COLOR_BUFFER_BIT, GL_NEAREST);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glDeleteFramebuffers(1, &reader);
	}

	void ensureTargets(int nw, int nh) {
		if (!fbo)
			glGenFramebuffers(1, &fbo);
		hi = module && module->precision == 1 && floatOk;
		GLuint last = tex[0] ? tex[cur] : 0;
		if (last)
			glDeleteTextures(1, &tex[cur ^ 1]);
		tex[0] = tex[1] = 0;
		for (int attempt = 0; attempt < 2; attempt++) {
			if (tex[0])
				glDeleteTextures(2, tex);
			bool ok = true;
			for (int i = 0; i < 2; i++) {
				makeTexture(tex[i], nw, nh, GL_CLAMP_TO_EDGE, hi);
				clearTexture(tex[i]);
				if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
					ok = false;
			}
			if (ok || !hi)
				break;
			// this driver cannot render to float textures: stay with 8 bits
			WARN("Theia: 16-bit picture not available on this graphics driver, using 8-bit");
			floatOk = false;
			hi = false;
		}
		if (last) {
			carryOver(last, w, h, tex[0], nw, nh);
			glDeleteTextures(1, &last);
		}
		if (!cvTex) {
			glGenTextures(1, &cvTex);
			glBindTexture(GL_TEXTURE_2D, cvTex);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			cvData.assign(CV_ROWS * CV_COLS, 0.f);
			glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE32F_ARB, CV_COLS, CV_ROWS, 0, GL_LUMINANCE, GL_FLOAT, cvData.data());
		}
		w = nw;
		h = nh;
		cur = 0;
	}

	/** (Re)create a module's picture memory at the current size. */
	void ensureBuffer(BufferTarget& t) {
		// a module may ask for a smaller memory than the picture
		int bw = w, bh = h;
		if (t.hist <= 0) {
			t.module->bufferSize(bw, bh);
			bw = clamp(bw, 1, w);
			bh = clamp(bh, 1, h);
		}
		if (t.tex[0] && t.w == bw && t.h == bh && t.hi == hi)
			return;
		GLuint last = t.hist > 0 ? t.atlas : t.tex[t.cur];
		int lastW = t.hist > 0 ? t.tw * HIST_COLS : t.w, lastH = t.hist > 0 ? t.th * HIST_ROWS : t.h;
		for (int i = 0; i < 2; i++) {
			if (t.tex[i] && t.tex[i] != last)
				glDeleteTextures(1, &t.tex[i]);
			t.tex[i] = 0;
		}
		if (t.atlas && t.atlas != last)
			glDeleteTextures(1, &t.atlas);
		t.atlas = 0;
		if (t.hist > 0) {
			// half-size tiles, as far as this graphics card's texture size and memory allow
			GLint maxTex = 4096;
			glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
			t.tw = std::max(std::min(w / 2, (int) maxTex / HIST_COLS), 1);
			t.th = std::max(std::min(h / 2, (int) maxTex / HIST_ROWS), 1);
			for (;;) {
				for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; i++) {}
				makeTexture(t.atlas, t.tw * HIST_COLS, t.th * HIST_ROWS, GL_CLAMP_TO_EDGE);
				if (glGetError() == GL_NO_ERROR || t.tw < 256 || t.th < 256)
					break;
				glDeleteTextures(1, &t.atlas);
				t.tw /= 2;
				t.th /= 2;
			}
			clearTexture(t.atlas);
			makeTexture(t.tex[0], t.tw, t.th, GL_CLAMP_TO_EDGE);
			clearTexture(t.tex[0]);
			if (last)
				carryOver(last, lastW, lastH, t.atlas, t.tw * HIST_COLS, t.th * HIST_ROWS);
			else
				t.idx = 0;
			t.module->historyTex = t.atlas;
			t.module->historyLatest = (float) t.idx;
		}
		else {
			for (int i = 0; i < 2; i++) {
				makeTexture(t.tex[i], bw, bh, t.module->bufferRepeat() ? GL_REPEAT : GL_CLAMP_TO_EDGE, hi);
				clearTexture(t.tex[i]);
				if (t.module->bufferMipmaps()) {
					glBindTexture(GL_TEXTURE_2D, t.tex[i]);
					glGenerateMipmap(GL_TEXTURE_2D);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
					const char* card = (const char*) glGetString(GL_RENDERER);
					bool software = card && std::strstr(card, "llvmpipe"); // far too slow without a graphics card
					if (!software && glewIsSupported("GL_EXT_texture_filter_anisotropic")) {
						GLfloat most = 1.f;
						glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &most);
						glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(most, 8.f));
					}
				}
			}
			carryOver(last, lastW, lastH, t.tex[0], bw, bh);
			if (last && t.module->bufferMipmaps()) {
				glBindTexture(GL_TEXTURE_2D, t.tex[0]);
				glGenerateMipmap(GL_TEXTURE_2D);
			}
		}
		if (last)
			glDeleteTextures(1, &last);
		t.w = bw;
		t.h = bh;
		t.hi = hi;
		t.cur = 0;
		t.module->bufferTex = t.tex[0];
	}

	std::string request(Builder& b, TheiaModule* source, int outputId) override {
		if (!preOk || w <= 0)
			return "";
		// the three colours of an output group share a texture
		std::vector<int> outs(1, outputId);
		int channel = 0;
		for (size_t k = 0; k + 2 < source->rgbOuts.size(); k += 3) {
			for (int c = 0; c < 3; c++) {
				if (source->rgbOuts[k + c] == outputId) {
					outs.assign(source->rgbOuts.begin() + k, source->rgbOuts.begin() + k + 3);
					channel = c;
				}
			}
		}
		auto key = std::make_pair(source->id, outs[0]);
		if (!prePasses.count(key)) {
			// up to half a gigabyte of them
			if (prePasses.size() >= (size_t) clamp((int) (512e6 / ((double) w * h * 8.0)), 4, 24))
				return "";
			PrePass& n = prePasses[key];
			n.building = true;
			n.pass.shelf = &shelf;
			Builder pb;
			pb.graph = b.graph;
			pb.scanSteps = b.scanSteps;
			pb.cvSlots = b.cvSlots;
			pb.inProgress = b.inProgress;
			pb.host = this;
			std::vector<std::string> x;
			for (int o : outs)
				x.push_back(pb.out(source, o));
			n.bad = !n.pass.build(pb.passFragment(x), pb, "part");
			n.building = false;
			b.cvSlots = pb.cvSlots;
			b.modules.insert(pb.modules.begin(), pb.modules.end());
			if (!n.bad)
				preOrder.push_back(&n);
		}
		PrePass* pp = &prePasses[key];
		if (pp->bad)
			return "";
		// a loop of cables: black, as everywhere else
		if (pp->building)
			return "0.0";
		static const char* ch[3] = {".r", ".g", ".b"};
		std::string s = b.sampler(string::f("pre%lld_%d", (long long) key.first, key.second), [pp]() { return pp->tex; });
		return "partOf(" + s + ", p)" + ch[channel];
	}

	std::string requestScan(Builder& b, TheiaModule* m, int slot, const std::function<std::string(Builder&)>& make, const std::function<float()>& axis) override {
		if (!preOk || w <= 0)
			return "";
		auto key = std::make_pair(m->id, -1 - slot);
		if (!prePasses.count(key)) {
			PrePass& n = prePasses[key];
			n.scan = true;
			n.axis = axis;
			n.steps = b.scanSteps;
			n.pass.shelf = &shelf;
			Builder pb;
			pb.graph = b.graph;
			pb.scanSteps = b.scanSteps;
			pb.cvSlots = b.cvSlots;
			pb.inProgress = b.inProgress;
			pb.host = this;
			std::string ax = pb.uni(axis);
			std::string x = make(pb);
			n.bad = !n.pass.build(pb.scanFragment(x, ax), pb, "scan");
			b.cvSlots = pb.cvSlots;
			b.modules.insert(pb.modules.begin(), pb.modules.end());
			if (!n.bad)
				preOrder.push_back(&n);
		}
		PrePass* pp = &prePasses[key];
		if (pp->bad)
			return "";
		return b.sampler(string::f("scan%lld_%d", (long long) key.first, slot), [pp]() { return pp->tex; });
	}

	// ---- lines drawn as shapes (PassHost::polyline)
	struct LineTarget {
		GLuint tex = 0;
		int w = 0, h = 0;
	};
	std::map<int64_t, LineTarget> lines;
	GLuint lineProg = 0;

	bool canPolyline() override {
		return preOk;
	}

	const float* cvRow(TheiaModule* m, int inputId) override {
		for (size_t i = 0; i < cvSlots.size(); i++) {
			if (cvSlots[i].module == m && cvSlots[i].inputId == inputId && (i + 1) * CV_COLS <= cvData.size())
				return &cvData[i * CV_COLS];
		}
		return NULL;
	}

	unsigned polyline(TheiaModule* m, const float* xy, int n, float radius) override {
		if (!preOk || w <= 0 || !fbo)
			return 0;
		if (!lineProg) {
			std::string log;
			lineProg = linkProgram(
				"#version 120\nuniform vec2 uScale;\nvarying vec2 vQ;\nvarying vec4 vSeg;\n"
				"void main() {\n  vQ = gl_Vertex.xy;\n  vSeg = gl_MultiTexCoord0;\n  gl_Position = vec4(gl_Vertex.xy * uScale, 0.0, 1.0);\n}\n",
				"#version 120\nvarying vec2 vQ;\nvarying vec4 vSeg;\n"
				"void main() {\n  vec2 va = vQ - vSeg.xy, vb = vSeg.zw - vSeg.xy;\n"
				"  float vh = clamp(dot(va, vb) / max(dot(vb, vb), 0.0000001), 0.0, 1.0);\n"
				"  gl_FragColor = vec4(min(length(va - vb * vh), 1.0));\n}\n", log);
			if (!lineProg) {
				WARN("Theia: line shader failed to build:\n%s", log.c_str());
				preOk = false;
				compiled = false;
				return 0;
			}
		}
		LineTarget& t = lines[m->id];
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		if (!t.tex || t.w != w || t.h != h) {
			if (t.tex)
				glDeleteTextures(1, &t.tex);
			glActiveTexture(GL_TEXTURE0);
			makeTexture(t.tex, w, h, GL_CLAMP_TO_EDGE, true);
			t.w = w;
			t.h = h;
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
			if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
				WARN("Theia: cannot draw lines into textures on this graphics driver");
				preOk = false;
				compiled = false;
				return 0;
			}
		}
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
		glViewport(0, 0, w, h);
		// far from the line everywhere, then each piece of the line brings its surroundings nearer
		glClearColor(1.f, 1.f, 1.f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
		glUseProgram(lineProg);
		glUniform2f(glGetUniformLocation(lineProg, "uScale"), 2.f * h / w, 2.f);
		glEnable(GL_BLEND);
		glBlendEquation(GL_MIN);
		glBegin(GL_QUADS);
		for (int i = 0; i + 1 < n; i++) {
			float ax = xy[2 * i], ay = xy[2 * i + 1], bx = xy[2 * i + 2], by = xy[2 * i + 3];
			if (!std::isfinite(ax + ay + bx + by))
				continue;
			float dx = bx - ax, dy = by - ay, len = std::sqrt(dx * dx + dy * dy);
			if (len > 1e-6f) {
				dx *= radius / len;
				dy *= radius / len;
			}
			else {
				dx = radius;
				dy = 0.f;
			}
			glMultiTexCoord4f(GL_TEXTURE0, ax, ay, bx, by);
			glVertex2f(ax - dx + dy, ay - dy - dx);
			glVertex2f(bx + dx + dy, by + dy - dx);
			glVertex2f(bx + dx - dy, by + dy + dx);
			glVertex2f(ax - dx - dy, ay - dy + dx);
		}
		glEnd();
		glBlendEquation(GL_FUNC_ADD);
		glDisable(GL_BLEND);
		return t.tex;
	}

	void dropLines(bool all) {
		for (auto it = lines.begin(); it != lines.end();) {
			bool used = false;
			for (TheiaModule* m : modules)
				used = used || m->id == it->first;
			if (all || !used) {
				if (it->second.tex)
					glDeleteTextures(1, &it->second.tex);
				it = lines.erase(it);
			}
			else {
				++it;
			}
		}
	}

	void dropPrePasses() {
		for (auto& kv : prePasses) {
			kv.second.pass.destroy();
			if (kv.second.tex)
				glDeleteTextures(1, &kv.second.tex);
		}
		prePasses.clear();
		preOrder.clear();
	}

	void drawPrePasses(GLuint prevTex) {
		for (PrePass* pp : preOrder) {
			glBindFramebuffer(GL_FRAMEBUFFER, fbo);
			if (pp->scan) {
				bool columns = pp->axis() > 0.5f;
				int tw = columns ? w : pp->steps + 1, th = columns ? pp->steps + 1 : h;
				if (!pp->tex || pp->w != tw || pp->h != th) {
					if (pp->tex)
						glDeleteTextures(1, &pp->tex);
					glActiveTexture(GL_TEXTURE0);
					makeTexture(pp->tex, tw, th, GL_REPEAT, true);
					// every pixel reads exactly one texel: these are counts and bits, which must not be mixed
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
					pp->w = tw;
					pp->h = th;
					glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pp->tex, 0);
					if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
						WARN("Theia: cannot draw parts of the patch into textures on this graphics driver");
						preOk = false;
						compiled = false;
						return;
					}
				}
				glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pp->tex, 0);
				glViewport(0, 0, tw, th);
				bindPass(pp->pass, prevTex);
				drawQuad(1.f, 1.f);
				continue;
			}
			if (!pp->tex || pp->w != w || pp->h != h) {
				if (pp->tex)
					glDeleteTextures(1, &pp->tex);
				glActiveTexture(GL_TEXTURE0);
				makeTexture(pp->tex, w + 2 * padW(), h + 2 * padH(), GL_CLAMP_TO_EDGE, true);
				pp->w = w;
				pp->h = h;
				glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pp->tex, 0);
				if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
					// this driver cannot do it: go back to one big shader
					WARN("Theia: cannot draw parts of the patch into textures on this graphics driver");
					preOk = false;
					compiled = false;
					return;
				}
			}
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pp->tex, 0);
			glViewport(0, 0, w + 2 * padW(), h + 2 * padH());
			bindPass(pp->pass, prevTex);
			drawQuad(1.f, 1.f);
		}
	}

	void compile() {
		dropPrePasses();
		mainPass.shelf = probePass.shelf = &shelf;
		for (ProbeFetch& f : fetches)
			f.targets.clear();
		mainPass.destroy();
		probePass.destroy();
		probes.clear();
		for (auto& kv : buffers) {
			kv.second.pass.destroy();
			kv.second.live = false;
		}
		cvSlots.clear();
		modules.clear();

		Builder b;
		b.graph = &graph;
		b.host = this;
		b.scanSteps = scanSteps();
		builtDetail = module->logicDetail;
		std::string r = "0.0", g = "0.0", bl = "0.0";
		if (!module->isBypassed()) {
			r = module->channel(b, 0);
			g = module->channel(b, 1);
			bl = module->channel(b, 2);
		}
		shaderError = !mainPass.build(b.fragment(r, g, bl), b, "main");
		if (shaderError)
			return;
		cvSlots = b.cvSlots;
		std::set<TheiaModule*> used = b.modules;

		// Tiny second shader: every cabled video output scanned along the frame diagonal,
		// read back each frame and played out of the port as a voltage.
		{
			Builder pb;
			pb.graph = &graph;
			pb.host = this;
			pb.scanSteps = scanSteps();
			pb.cvSlots = cvSlots; // keep CV texture rows identical between shaders
			std::vector<ProbeTarget> targets;
			std::vector<std::string> exprs;
			std::set<std::pair<int64_t, int>> seen;
			for (const auto& kv : graph.bySink) {
				TheiaModule* t = videoSource(kv.second);
				int o = kv.second.outputId;
				if (!t || o < 0 || o >= 32 || o >= (int) t->outputs.size() || (int) targets.size() >= PROBE_MAX)
					continue;
				if (!seen.insert(std::make_pair(t->id, o)).second)
					continue;
				ProbeTarget pt;
				pt.module = t;
				pt.outputId = o;
				targets.push_back(pt);
				exprs.push_back(pb.out(t, o));
			}
			if (!targets.empty() && probePass.build(pb.probeFragment(exprs), pb, "probe")) {
				probes = targets;
				cvSlots = pb.cvSlots;
				used.insert(pb.modules.begin(), pb.modules.end());
				for (const ProbeTarget& pt : probes)
					pt.module->probeMask.fetch_or(1u << pt.outputId);
			}
		}

		// Modules that only watch (Monitor) run even with nothing patched to their outputs.
		for (TheiaModule* m : graph.theiaModules) {
			if (m->isSink() && !m->isBypassed())
				used.insert(m);
		}
		// One more shader per module that keeps its own picture memory. Building one can pull in
		// further modules, so repeat until nothing new turns up.
		std::set<TheiaModule*> done;
		for (bool again = true; again;) {
			again = false;
			std::vector<TheiaModule*> list(used.begin(), used.end());
			for (TheiaModule* m : list) {
				int hist = clamp(m->historyFrames(), 0, HIST_COLS * HIST_ROWS);
				if ((!m->hasBuffer() && hist <= 0) || done.count(m))
					continue;
				done.insert(m);
				Builder bb;
				bb.graph = &graph;
				bb.host = this;
				bb.scanSteps = scanSteps();
				bb.cvSlots = cvSlots;
				std::string rgb = m->emitBuffer(bb);
				std::string alpha = m->emitBufferAlpha(bb);
				BufferTarget& t = buffers[m->id];
				t.module = m;
				t.pass.shelf = &shelf;
				if (t.hist != hist) {
					// changed kind: force the textures to be made again
					t.hist = hist;
					t.w = 0;
				}
				if (t.pass.build(bb.bufferFragment(rgb, alpha), bb, "buffer")) {
					t.live = true;
					ensureBuffer(t);
					cvSlots = bb.cvSlots;
					size_t before = used.size();
					used.insert(bb.modules.begin(), bb.modules.end());
					if (used.size() != before)
						again = true;
				}
			}
		}
		for (auto it = buffers.begin(); it != buffers.end();) {
			if (!it->second.live) {
				if (it->second.tex[0])
					glDeleteTextures(2, it->second.tex);
				if (it->second.atlas)
					glDeleteTextures(1, &it->second.atlas);
				it = buffers.erase(it);
			}
			else {
				++it;
			}
		}
		modules.assign(used.begin(), used.end());
		dropLines(false);

		// Tell each module which inputs carry video (so they are not read as CV)...
		std::map<int64_t, uint32_t> vmask;
		for (const auto& kv : graph.bySink) {
			if (kv.first.second < 32 && videoSource(kv.second))
				vmask[kv.first.first] |= 1u << kv.first.second;
		}
		for (TheiaModule* m : graph.theiaModules)
			m->videoMask.store(vmask.count(m->id) ? vmask[m->id] : 0u);
		// ...and ask the engine side to start recording the CV inputs the shaders read.
		for (const CvSlot& sl : cvSlots)
			sl.module->tapMask.fetch_or(1u << sl.inputId);
	}

	void bindPass(Pass& ps, GLuint prevTex) {
		glUseProgram(ps.prog);
		glUniform2f(ps.locRes, (float) w, (float) h);
		glUniform1f(ps.locHAct, H_ACTIVE);
		glUniform2f(ps.locPad, (float) padW(), (float) padH());
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, cvTex);
		glUniform1i(ps.locCv, 0);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, prevTex);
		glUniform1i(ps.locPrev, 1);
		for (size_t i = 0; i < ps.samplers.size() && i < 14; i++) {
			glActiveTexture(GL_TEXTURE2 + (GLenum) i);
			glBindTexture(GL_TEXTURE_2D, ps.samplers[i].get());
			glUniform1i(ps.samplers[i].loc, 2 + (int) i);
		}
		for (UniformBinding& u : ps.uniforms) {
			if (u.loc >= 0)
				glUniform1f(u.loc, u.get());
		}
	}

	void runProbe(GLuint prevTex) {
		if (!probePass.prog || probes.empty())
			return;
		int n = (int) probes.size();
		if (!probeTex) {
			glGenTextures(1, &probeTex);
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, probeTex);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, PROBE_MAX, PROBE_N, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
			glGenFramebuffers(1, &probeFbo);
			glBindFramebuffer(GL_FRAMEBUFFER, probeFbo);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, probeTex, 0);
		}
		glBindFramebuffer(GL_FRAMEBUFFER, probeFbo);
		glViewport(0, 0, n, PROBE_N);
		bindPass(probePass, prevTex);
		glUniform1f(probePass.locN, (float) n);
		drawQuad(1.f, 1.f);
		size_t bytes = (size_t) PROBE_MAX * PROBE_N * 4;
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glPixelStorei(GL_PACK_ROW_LENGTH, 0);
		ProbeFetch& f = fetches[fetchNext];
		if (!f.pbo) {
			glGenBuffers(1, &f.pbo);
			glBindBuffer(GL_PIXEL_PACK_BUFFER, f.pbo);
			glBufferData(GL_PIXEL_PACK_BUFFER, bytes, NULL, GL_STREAM_READ);
		}
		glBindBuffer(GL_PIXEL_PACK_BUFFER, f.pbo);
		glReadPixels(0, 0, n, PROBE_N, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		f.targets = probes;
		// now the one from the frame before
		fetchNext ^= 1;
		ProbeFetch& e = fetches[fetchNext];
		n = (int) e.targets.size();
		if (n > 0) {
			probePixels.resize((size_t) n * PROBE_N * 4);
			glBindBuffer(GL_PIXEL_PACK_BUFFER, e.pbo);
			glGetBufferSubData(GL_PIXEL_PACK_BUFFER, 0, probePixels.size(), probePixels.data());
		}
		glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		for (int k = 0; k < n; k++) {
			TheiaModule* m = e.targets[k].module;
			float* d = &m->probe[e.targets[k].outputId * PROBE_N];
			for (int j = 0; j < PROBE_N; j++) {
				// row 0 of the readback is the bottom of the scan
				const uint8_t* px = &probePixels[((size_t)(PROBE_N - 1 - j) * n + k) * 4];
				d[j] = (px[0] + px[1] / 255.f) / 255.f * 4.f - 1.f;
			}
			m->probeFps.store((float) fps, std::memory_order_relaxed);
		}
	}

	/** `vf` counts from the start of the engine. With `match`, a picture shows the last 1/60 s of the signals in
	every format, so that sound draws as many bars at 30 frames per second as at 60. */
	void uploadCv(double sr, int64_t vf, bool match) {
		if (cvSlots.empty())
			return;
		double spf = sr / fps;
		for (size_t i = 0; i < cvSlots.size(); i++) {
			double span = match && !cvSlots[i].wholeFrame ? sr / 60.0 : spf;
			double start = (double) (vf + 1) * spf - span;
			TheiaModule* m = cvSlots[i].module;
			CvTap& t = m->taps[cvSlots[i].inputId];
			int64_t pos = (int64_t) t.pos.load(std::memory_order_relaxed);
			int64_t tf = m->tapFrame.load(std::memory_order_relaxed);
			float* row = &cvData[i * CV_COLS];
			for (int c = 0; c < CV_COLS; c++) {
				int64_t e = (int64_t) (start + (c + 0.5) / CV_COLS * span);
				int64_t back = std::min(std::max(tf - e, (int64_t) 0), (int64_t) TAP_SIZE - 1);
				row[c] = t.buf[(uint32_t)(pos - 1 - back) & (TAP_SIZE - 1)] * 0.2f;
			}
		}
		glBindTexture(GL_TEXTURE_2D, cvTex);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, CV_COLS, (GLsizei) cvSlots.size(), GL_LUMINANCE, GL_FLOAT, cvData.data());
	}

	/** The engine's position right now. The engine works in blocks as long as the sound card's buffer, so its
	own count stands still and then jumps; counting on in real time keeps the picture moving in between. */
	int64_t engineNow(bool live) {
		engine::Engine* eng = APP->engine;
		int64_t f = eng->getBlockFrame();
		if (!live)
			return f;
		double left = (double) eng->getBlockFrames() * 0.999;
		double since = (system::getTime() - eng->getBlockTime()) * eng->getSampleRate();
		return f + (int64_t) std::min(std::max(since, 0.0), left);
	}

	/** Returns true if a new frame was rendered into tex[cur]. `live` is false when the engine is not running in real time. */
	bool step(bool live = true) {
		graph.scan();
		int fi = graph.sync ? clamp(graph.sync->formatIndex(), 0, (int) formats().size() - 1) : 0;
		const VideoFormat& fmt = formats()[fi];
		GLStateGuard guard;
		bool dirty = false;
		bool wantHi = module->precision == 1 && floatOk;
		bool resized = fmt.w != w || fmt.h != h || !fbo || wantHi != hi;
		if (resized) {
			ensureTargets(fmt.w, fmt.h);
			dirty = true;
		}
		fps = fmt.fps;
		if (!compiled || graph.signature != sig || module->logicDetail != builtDetail) {
			compile();
			shelf.trim(24);
			sig = graph.signature;
			compiled = true;
			dirty = true;
		}
		if (resized) {
			// only now: a module deleted in the same moment still had its picture memory listed until compile()
			for (auto& kv : buffers) {
				if (kv.second.live)
					ensureBuffer(kv.second);
			}
		}
		double sr = APP->engine->getSampleRate();
		int64_t ef = engineNow(live);
		// One frame behind the engine, so a full frame of CV history exists.
		int64_t vfAbs = (int64_t) std::floor((double) ef / sr * fps) - 1;
		int64_t vf = frameCount.number(vfAbs, fps, sr);
		// a block that comes a little early must not run the picture backwards
		if (live && lastFrame != INT64_MIN && vf < lastFrame && lastFrame - vf < (int64_t) fps)
			vf = lastFrame;
		if (vf == lastFrame && !dirty)
			return false;
		if (lastFrame == INT64_MIN || vf < lastFrame)
			advance = 1;
		else
			advance = (int) std::min(vf - lastFrame, (int64_t) 600);
		lastFrame = vf;

		FrameInfo info;
		info.frame = vf;
		info.fps = fps;
		info.w = w;
		info.h = h;
		info.totalLines = std::round(h / V_ACTIVE);
		info.lineRate = fps * info.totalLines;
		if (graph.sync && graph.sync->matchPatterns()) {
			info.scaleH = info.lineRate / 47280.0;
			info.scaleV = fps / 60.0;
			info.pixelScale = std::min(w, h) / 720.f;
			info.match = true;
			info.tempo = 60.0 / fps;
		}
		info.host = this;
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_STENCIL_TEST);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_ALPHA_TEST);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		// the voltages first: some modules look at them in frame()
		uploadCv(sr, vfAbs, info.match);
		for (TheiaModule* m : modules)
			m->frame(info);

		int next = cur ^ 1;
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[next], 0);
		glViewport(0, 0, w, h);
		if (!mainPass.prog) {
			glUseProgram(0);
			glClearColor(0.f, 0.f, 0.f, 1.f);
			glClear(GL_COLOR_BUFFER_BIT);
		}
		else {
			drawPrePasses(tex[cur]);
			glBindFramebuffer(GL_FRAMEBUFFER, fbo);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[next], 0);
			glViewport(0, 0, w, h);
			bindPass(mainPass, tex[cur]);
			drawQuad(1.f, 1.f);
			runProbe(tex[cur]);
			// Picture memories: each reads its previous state and this frame's inputs.
			for (auto& kv : buffers) {
				BufferTarget& t = kv.second;
				if (!t.live || !t.pass.prog || !t.tex[0])
					continue;
				if (t.hist > 0) {
					// Frame history: draw this frame's input at tile size, then copy it into the next tile of the sheet.
					if (t.module->historyFreeze || !t.atlas)
						continue;
					glBindFramebuffer(GL_FRAMEBUFFER, fbo);
					glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex[0], 0);
					glViewport(0, 0, t.tw, t.th);
					bindPass(t.pass, tex[cur]);
					drawQuad(1.f, 1.f);
					t.idx = (t.idx + 1) % t.hist;
					glActiveTexture(GL_TEXTURE0);
					glBindTexture(GL_TEXTURE_2D, t.atlas);
					glCopyTexSubImage2D(GL_TEXTURE_2D, 0, (t.idx % HIST_COLS) * t.tw, (t.idx / HIST_COLS) * t.th, 0, 0, t.tw, t.th);
					t.module->historyLatest = (float) t.idx;
					continue;
				}
				int bn = t.cur ^ 1;
				glBindFramebuffer(GL_FRAMEBUFFER, fbo);
				glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex[bn], 0);
				glViewport(0, 0, t.w, t.h);
				bindPass(t.pass, tex[cur]);
				drawQuad(1.f, 1.f);
				if (t.module->bufferMipmaps()) {
					glActiveTexture(GL_TEXTURE0);
					glBindTexture(GL_TEXTURE_2D, t.tex[bn]);
					glGenerateMipmap(GL_TEXTURE_2D);
				}
				t.cur = bn;
			}
			// Swap them all only after every pass has run, so they all saw the same previous state.
			for (auto& kv : buffers) {
				if (kv.second.live && kv.second.tex[0] && kv.second.hist <= 0)
					kv.second.module->bufferTex = kv.second.tex[kv.second.cur];
			}
		}
		cur = next;
		module->frameTex = tex[cur];
		glFlush();
		return true;
	}

	// ---- recording. A frame leaves the graphics card two frames after it was drawn: by then it is ready, so
	// nothing has to wait for it. The card also puts it into the form the encoder wants.
	struct Grab {
		GLuint pbo = 0;
		size_t bytes = 0;
		int repeat = 0;
		bool pending = false;
	};
	Grab grabs[2];
	int grabAt = 0;
	GLuint grabProg[2] = {0, 0}, grabTex = 0;
	int grabW = 0, grabH = 0;

	/** Gets ready to hand out frames as planar YUV 4:2:0 (`yuv`) or BGRA. False if this graphics driver cannot. */
	bool grabPrepare(bool yuv) {
		GLStateGuard guard;
		grabDrop();
		if (w <= 0 || !fbo || (yuv && (w % 8 || h % 4)))
			return false;
		if (!grabProg[yuv]) {
			std::string log;
			// BGRA: the picture as it is, top row first
			const char* plain =
				"#version 120\nuniform sampler2D uTex;\nvarying vec2 vUv;\n"
				"void main() {\n  gl_FragColor = clamp(texture2D(uTex, vec2(vUv.x, 1.0 - vUv.y)), 0.0, 1.0);\n}\n";
			// YUV: the three planes one after the other as the bytes of an image a quarter as wide and one and a
			// half times as high. Each of its pixels holds four bytes in a row. BT.709, video levels.
			const char* planes =
				"#version 120\nuniform sampler2D uTex;\nuniform vec2 uSize;\n"
				"const vec3 kY = vec3(0.2126, 0.7152, 0.0722);\n"
				"float lum(float x, float y) {\n"
				"  vec3 c = clamp(texture2D(uTex, vec2((x + 0.5) / uSize.x, 1.0 - (y + 0.5) / uSize.y)).rgb, 0.0, 1.0);\n"
				"  return (16.0 + 219.0 * dot(c, kY)) / 255.0;\n}\n"
				// one read between four pixels gives their average
				"float chroma(float x, float y, bool red) {\n"
				"  vec3 c = clamp(texture2D(uTex, vec2((2.0 * x + 1.0) / uSize.x, 1.0 - (2.0 * y + 1.0) / uSize.y)).rgb, 0.0, 1.0);\n"
				"  float l = dot(c, kY);\n"
				"  return (128.0 + 224.0 * (red ? (c.r - l) / 1.5748 : (c.b - l) / 1.8556)) / 255.0;\n}\n"
				"void main() {\n  float col = floor(gl_FragCoord.x), row = floor(gl_FragCoord.y);\n  vec4 o;\n"
				"  if (row < uSize.y) {\n    float x = 4.0 * col;\n"
				"    o = vec4(lum(x, row), lum(x + 1.0, row), lum(x + 2.0, row), lum(x + 3.0, row));\n  }\n"
				"  else {\n    float r = row - uSize.y, quarter = 0.25 * uSize.y, across = 0.125 * uSize.x;\n"
				"    bool red = r >= quarter;\n    if (red) r -= quarter;\n"
				// a row here holds two rows of the half-size plane
				"    float y = 2.0 * r + step(across, col), x = 4.0 * mod(col, across);\n"
				"    o = vec4(chroma(x, y, red), chroma(x + 1.0, y, red), chroma(x + 2.0, y, red), chroma(x + 3.0, y, red));\n  }\n"
				// read back as blue, green, red, alpha
				"  gl_FragColor = o.zyxw;\n}\n";
			grabProg[yuv] = linkProgram(VERTEX_SHADER, yuv ? planes : plain, log);
			if (!grabProg[yuv]) {
				WARN("Theia: recording shader failed to build:\n%s", log.c_str());
				return false;
			}
		}
		grabW = yuv ? w / 4 : w;
		grabH = yuv ? h + h / 2 : h;
		glActiveTexture(GL_TEXTURE0);
		makeTexture(grabTex, grabW, grabH, GL_CLAMP_TO_EDGE, false);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, grabTex, 0);
		bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[cur], 0);
		if (!ok) {
			grabDrop();
			return false;
		}
		grabYuv = yuv;
		return true;
	}
	bool grabYuv = false;

	void grabDrop() {
		if (grabTex)
			glDeleteTextures(1, &grabTex);
		grabTex = 0;
		for (Grab& g : grabs) {
			if (g.pbo)
				glDeleteBuffers(1, &g.pbo);
			g = Grab();
		}
		grabAt = 0;
	}

	/** Sends the current picture on its way. It comes out of the second grabTake() from now. */
	void grabStart(int repeat) {
		if (!grabTex)
			return;
		GLStateGuard guard;
		glDisable(GL_BLEND);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_STENCIL_TEST);
		glDisable(GL_SCISSOR_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_ALPHA_TEST);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, grabTex, 0);
		glViewport(0, 0, grabW, grabH);
		GLuint prog = grabProg[grabYuv];
		glUseProgram(prog);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, tex[cur]);
		glUniform1i(glGetUniformLocation(prog, "uTex"), 0);
		glUniform2f(glGetUniformLocation(prog, "uSize"), (float) w, (float) h);
		drawQuad(1.f, 1.f);
		Grab& g = grabs[grabAt];
		size_t bytes = (size_t) grabW * grabH * 4;
		if (!g.pbo)
			glGenBuffers(1, &g.pbo);
		glBindBuffer(GL_PIXEL_PACK_BUFFER, g.pbo);
		// new storage each time, so that the card never waits for an old read to finish
		glBufferData(GL_PIXEL_PACK_BUFFER, bytes, NULL, GL_STREAM_READ);
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glPixelStorei(GL_PACK_ROW_LENGTH, 0);
		glReadPixels(0, 0, grabW, grabH, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, NULL);
		glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[cur], 0);
		g.bytes = bytes;
		g.repeat = repeat;
		g.pending = true;
		grabAt ^= 1;
	}

	/** The oldest picture still on its way, if there is one in the slot that grabStart() fills next. `out` must hold its bytes. */
	bool grabTake(std::vector<uint8_t>& out, int& repeat) {
		Grab& g = grabs[grabAt];
		if (!g.pending || out.size() != g.bytes)
			return false;
		glBindBuffer(GL_PIXEL_PACK_BUFFER, g.pbo);
		glGetBufferSubData(GL_PIXEL_PACK_BUFFER, 0, g.bytes, out.data());
		glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
		g.pending = false;
		repeat = g.repeat;
		return true;
	}

	/** RGB24, bottom row first. */
	void readPixels(std::vector<uint8_t>& out) {
		GLStateGuard guard;
		out.resize((size_t) w * h * 3);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[cur], 0);
		glPixelStorei(GL_PACK_ALIGNMENT, 1);
		glPixelStorei(GL_PACK_ROW_LENGTH, 0);
		glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, out.data());
	}

	void destroy() {
		mainPass.destroy();
		probePass.destroy();
		for (auto& kv : buffers) {
			kv.second.pass.destroy();
			if (kv.second.atlas)
				glDeleteTextures(1, &kv.second.atlas);
			if (kv.second.tex[0])
				glDeleteTextures(2, kv.second.tex);
		}
		buffers.clear();
		dropPrePasses();
		dropLines(true);
		grabDrop();
		for (GLuint& g : grabProg) {
			if (g)
				glDeleteProgram(g);
			g = 0;
		}
		if (lineProg)
			glDeleteProgram(lineProg);
		lineProg = 0;
		shelf.trim(0);
		for (ProbeFetch& f : fetches) {
			if (f.pbo)
				glDeleteBuffers(1, &f.pbo);
			f = ProbeFetch();
		}
		if (tex[0])
			glDeleteTextures(2, tex);
		if (cvTex)
			glDeleteTextures(1, &cvTex);
		if (probeTex)
			glDeleteTextures(1, &probeTex);
		if (probeFbo)
			glDeleteFramebuffers(1, &probeFbo);
		if (fbo)
			glDeleteFramebuffers(1, &fbo);
		tex[0] = tex[1] = cvTex = fbo = probeTex = probeFbo = 0;
	}
};

// ---------------------------------------------------------------- output window

struct OutWindow {
	GLFWwindow* win = NULL;
	bool fullscreen = false;
	bool closeRequested = false, escRequested = false, toggleRequested = false, onTopRequested = false;
	int wx = 120, wy = 120, ww = 960, wh = 540;
	int vsync = -1;
	int onTop = -1;

	static void keyCallback(GLFWwindow* w, int key, int scancode, int action, int mods) {
		OutWindow* o = (OutWindow*) glfwGetWindowUserPointer(w);
		if (!o || action != GLFW_PRESS)
			return;
		if (key == GLFW_KEY_ESCAPE)
			o->escRequested = true;
		if (key == GLFW_KEY_F)
			o->toggleRequested = true;
		if (key == GLFW_KEY_T)
			o->onTopRequested = true;
	}

	static void closeCallback(GLFWwindow* w) {
		OutWindow* o = (OutWindow*) glfwGetWindowUserPointer(w);
		glfwSetWindowShouldClose(w, GLFW_FALSE);
		if (o)
			o->closeRequested = true;
	}

	void open(int tw, int th) {
		if (win)
			return;
		GLFWwindow* mainWin = APP->window->win;
		wh = (int)(ww * (double) th / tw);
		glfwDefaultWindowHints();
		glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
		glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
		glfwWindowHint(GLFW_DOUBLEBUFFER, GLFW_TRUE);
		// keep a fullscreen output up on its monitor while you work in Rack
		glfwWindowHint(GLFW_AUTO_ICONIFY, GLFW_FALSE);
		win = glfwCreateWindow(ww, wh, "Theia Output", NULL, mainWin);
		glfwMakeContextCurrent(mainWin);
		if (!win)
			return;
		glfwSetWindowUserPointer(win, this);
		glfwSetKeyCallback(win, keyCallback);
		glfwSetWindowCloseCallback(win, closeCallback);
		fullscreen = false;
		vsync = -1;
		onTop = -1;
		closeRequested = escRequested = toggleRequested = onTopRequested = false;
	}

	void close() {
		if (!win)
			return;
		glfwDestroyWindow(win);
		win = NULL;
		fullscreen = false;
		glfwMakeContextCurrent(APP->window->win);
	}

	/** Remembered by GLFW while fullscreen and applied when the window comes back. */
	void setOnTop(bool top) {
		if (!win || onTop == (int) top)
			return;
		glfwSetWindowAttrib(win, GLFW_FLOATING, top ? GLFW_TRUE : GLFW_FALSE);
		onTop = top;
	}

	void setFullscreen(bool fs, int monitorIndex) {
		if (!win || fs == fullscreen)
			return;
		if (fs) {
			int n = 0;
			GLFWmonitor** mons = glfwGetMonitors(&n);
			if (n <= 0)
				return;
			GLFWmonitor* m = mons[clamp(monitorIndex, 0, n - 1)];
			const GLFWvidmode* mode = glfwGetVideoMode(m);
			if (!mode)
				return;
			glfwGetWindowPos(win, &wx, &wy);
			glfwGetWindowSize(win, &ww, &wh);
			glfwSetWindowMonitor(win, m, 0, 0, mode->width, mode->height, mode->refreshRate);
			glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_HIDDEN);
		}
		else {
			glfwSetWindowMonitor(win, NULL, wx, wy, ww, wh, 0);
			glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
		}
		fullscreen = fs;
		glfwMakeContextCurrent(APP->window->win);
	}

	void present(GLuint tex, int tw, int th, bool wantVsync) {
		if (!win)
			return;
		glfwMakeContextCurrent(win);
		if (vsync != (int) wantVsync) {
			glfwSwapInterval(wantVsync ? 1 : 0);
			vsync = wantVsync;
		}
		int fw = 1, fh = 1;
		glfwGetFramebufferSize(win, &fw, &fh);
		glViewport(0, 0, fw, fh);
		glClearColor(0.f, 0.f, 0.f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
		glMatrixMode(GL_PROJECTION);
		glLoadIdentity();
		glMatrixMode(GL_MODELVIEW);
		glLoadIdentity();
		glDisable(GL_BLEND);
		glEnable(GL_TEXTURE_2D);
		glBindTexture(GL_TEXTURE_2D, tex);
		glColor4f(1.f, 1.f, 1.f, 1.f);
		float sa = (float) fw / std::max(fh, 1), ta = (float) tw / std::max(th, 1);
		float sx = 1.f, sy = 1.f;
		if (sa > ta)
			sx = ta / sa;
		else
			sy = sa / ta;
		drawQuad(sx, sy);
		glBindTexture(GL_TEXTURE_2D, 0);
		glfwSwapBuffers(win);
		glfwMakeContextCurrent(APP->window->win);
	}
};

// ---------------------------------------------------------------- display widget

struct TheiaDisplay : widget::Widget {
	TheiaOutput* module = NULL;
	Renderer r;
	OutWindow ow;
	Recorder rec;
	bool recActive = false;
	bool recFirst = false;
	int recW = 0, recH = 0;
	double recFps = 0.0;
	double recStart = 0.0;
	std::vector<uint8_t> pixels;
	int img[2] = {-1, -1};
	GLuint imgTex[2] = {0, 0};
	void* syphon = NULL;
	std::string note;
	// frame-exact recording: this module drives the engine, one video frame per screen frame
	bool exactActive = false;
	double lastPresent = 0.0;
	int64_t exactPrevPrimary = -1;
	int64_t exactK = 0;

	void exactBegin() {
		engine::Engine* eng = APP->engine;
		engine::Module* prev = eng->getMasterModule();
		exactPrevPrimary = prev ? prev->id : -1;
		eng->setMasterModule(module);
		exactK = (int64_t) std::floor((double) eng->getFrame() / eng->getSampleRate() * r.fps);
		exactActive = true;
	}

	void exactEnd() {
		if (!exactActive)
			return;
		exactActive = false;
		engine::Engine* eng = APP->engine;
		if (eng->getMasterModule() == module)
			eng->setMasterModule(exactPrevPrimary >= 0 ? eng->getModule(exactPrevPrimary) : NULL);
	}

	/** Advance the engine by exactly one video frame. */
	void exactStep() {
		engine::Engine* eng = APP->engine;
		if (eng->getMasterModule() != module) {
			// something else took the engine back (an audio module was added, say): fall back to real time
			exactActive = false;
			return;
		}
		// The encoder is behind: hold still until it catches up, so no frame is ever lost.
		if (recActive && !rec.hasRoom())
			return;
		exactK++;
		int64_t need = (int64_t) std::ceil((double) exactK * eng->getSampleRate() / r.fps);
		int64_t n = need - eng->getFrame();
		if (n > 0)
			eng->stepBlock((int) std::min(n, (int64_t) 16384));
	}

	~TheiaDisplay() {
		exactEnd();
		rec.stop();
		ow.close();
#if defined THEIA_SHARE
		if (syphon)
			theiaShareDestroy(syphon);
#endif
		if (APP->window && APP->window->vg) {
			for (int i = 0; i < 2; i++) {
				if (img[i] >= 0)
					nvgDeleteImage(APP->window->vg, img[i]);
			}
		}
		r.destroy();
	}

	std::string status() {
		if (!module)
			return "1280x720  60.00 fps";
		if (r.shaderError)
			return "SHADER ERROR - see Rack log.txt";
		int st = rec.state.load();
		if (recActive || st == Recorder::RECORDING) {
			int secs = (int)(rec.framesWritten.load() / std::max(r.fps, 1.0));
			std::string s = string::f(exactActive ? "REC exact %02d:%02d" : "REC %02d:%02d", secs / 60, secs % 60);
			int d = rec.dropped.load();
			if (d > 0)
				s += string::f("  (%d held)", d);
			return s;
		}
		if (st == Recorder::FINALIZING)
			return "finishing recording...";
		std::string m = rec.getMessage();
		if (!m.empty())
			return m;
		if (!note.empty())
			return note;
		return string::f("%dx%d  %.2f fps", r.w, r.h, r.fps);
	}

	void step() override {
		Widget::step();
		if (!module)
			return;
		r.module = module;
		if (exactActive)
			exactStep();
		bool newFrame = r.step(!exactActive);

		// --- output window
		bool wantWin = module->params[TheiaOutput::WINDOW_PARAM].getValue() > 0.5f;
		bool wantFull = module->params[TheiaOutput::FULL_PARAM].getValue() > 0.5f;
		if (ow.closeRequested) {
			ow.closeRequested = false;
			wantWin = false;
			module->params[TheiaOutput::WINDOW_PARAM].setValue(0.f);
		}
		if (ow.escRequested || ow.toggleRequested) {
			wantFull = ow.escRequested ? false : !wantFull;
			ow.escRequested = ow.toggleRequested = false;
			module->params[TheiaOutput::FULL_PARAM].setValue(wantFull ? 1.f : 0.f);
		}
		if (wantFull && !wantWin) {
			// fullscreen implies the window
			wantWin = true;
			module->params[TheiaOutput::WINDOW_PARAM].setValue(1.f);
		}
		if (wantWin && !ow.win) {
			ow.open(r.w, r.h);
			if (!ow.win) {
				module->params[TheiaOutput::WINDOW_PARAM].setValue(0.f);
				note = "could not open output window";
			}
		}
		else if (!wantWin && ow.win) {
			ow.close();
			module->params[TheiaOutput::FULL_PARAM].setValue(0.f);
		}
		if (ow.win) {
			ow.setFullscreen(wantFull, module->monitor);
			if (ow.onTopRequested) {
				ow.onTopRequested = false;
				module->onTop = !module->onTop;
			}
			ow.setOnTop(module->onTop);
			// the window keeps its picture, so only a new one needs drawing, apart from one refresh now and then
			// for when the window was resized or uncovered
			double now = system::getTime();
			if (newFrame || now - lastPresent > 0.1) {
				lastPresent = now;
				ow.present(r.tex[r.cur], r.w, r.h, module->vsync);
			}
		}

		// --- Syphon
		bool wantSyphon = module->params[TheiaOutput::SYPHON_PARAM].getValue() > 0.5f;
#if defined THEIA_SHARE
		if (wantSyphon && !syphon)
			syphon = theiaShareCreate("Theia");
		if (!wantSyphon && syphon) {
			theiaShareDestroy(syphon);
			syphon = NULL;
		}
		if (syphon && newFrame) {
			GLStateGuard guard;
			theiaSharePublish(syphon, r.tex[r.cur], r.w, r.h);
		}
#else
		if (wantSyphon) {
			module->params[TheiaOutput::SYPHON_PARAM].setValue(0.f);
			note = "Sharing is not in this build";
		}
#endif

		// --- recording
		bool wantRec = module->params[TheiaOutput::REC_PARAM].getValue() > 0.5f;
		if (wantRec && !recActive) {
			std::string ff = Recorder::findFfmpeg(module->ffmpegPath);
			std::string dir = module->recordDir.empty() ? Recorder::defaultDir() : module->recordDir;
			// the graphics card hands over the frames as the encoder wants them, if it can
			bool yuv = Recorder::wantsYuv(module->codec, r.w, r.h) && r.grabPrepare(true);
			recGrab = yuv || r.grabPrepare(false);
			if (rec.start(ff, dir, module->codec, r.w, r.h, r.fps, APP->engine->getSampleRate(), &module->audioRing, &module->audioOn, yuv)) {
				recActive = true;
				recFirst = true;
				recW = r.w;
				recH = r.h;
				recFps = r.fps;
				note = "";
				if (module->exactRec)
					exactBegin();
			}
			else {
				module->params[TheiaOutput::REC_PARAM].setValue(0.f);
			}
		}
		else if (recActive && (!wantRec || rec.failed.load() || r.w != recW || r.h != recH || r.fps != recFps)) {
			exactEnd();
			// the last frames are still on their way
			recTake();
			r.grabAt ^= 1;
			recTake();
			r.grabDrop();
			rec.stop();
			recActive = false;
			module->params[TheiaOutput::REC_PARAM].setValue(0.f);
		}
		if (recActive && newFrame && (r.advance > 0 || recFirst)) {
			int repeat = recFirst ? 1 : std::min(r.advance, 60);
			if (recGrab) {
				recTake();
				r.grabStart(repeat);
			}
			else {
				// a driver that cannot do the above: wait for the picture and turn it over here
				r.readPixels(pixels);
				std::vector<uint8_t> f = rec.takeBuffer();
				for (int y = 0; y < r.h && f.size() == (size_t) r.w * r.h * 4; y++) {
					const uint8_t* s = &pixels[(size_t) (r.h - 1 - y) * r.w * 3];
					uint8_t* d = &f[(size_t) y * r.w * 4];
					for (int x = 0; x < r.w; x++, s += 3, d += 4) {
						d[0] = s[2];
						d[1] = s[1];
						d[2] = s[0];
						d[3] = 255;
					}
				}
				rec.pushFrame(std::move(f), repeat);
			}
			recFirst = false;
		}
	}

	/** Passes a frame that has arrived from the graphics card on to the recorder. */
	void recTake() {
		std::vector<uint8_t> f = rec.takeBuffer();
		int repeat = 1;
		if (r.grabTake(f, repeat))
			rec.pushFrame(std::move(f), repeat);
		else
			rec.giveBack(std::move(f));
	}
	bool recGrab = false;

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		nvgBeginPath(vg);
		nvgRect(vg, 0, 0, box.size.x, box.size.y);
		nvgFillColor(vg, nvgRGB(0, 0, 0));
		nvgFill(vg);
		if (!module || vg != APP->window->vg || !r.tex[r.cur]) {
			std::shared_ptr<window::Font> font = uiFont();
			if (font) {
				nvgFontFaceId(vg, font->handle);
				nvgFontSize(vg, 22.f);
				nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
				nvgFillColor(vg, ACC_SYS);
				nvgText(vg, box.size.x / 2, box.size.y / 2, "THEIA", NULL);
			}
			return;
		}
		for (int i = 0; i < 2; i++) {
			if (imgTex[i] != r.tex[i]) {
				if (img[i] >= 0)
					nvgDeleteImage(vg, img[i]);
				img[i] = nvglCreateImageFromHandleGL2(vg, r.tex[i], r.w, r.h, NVG_IMAGE_NODELETE | NVG_IMAGE_FLIPY);
				imgTex[i] = r.tex[i];
			}
		}
		// letterbox into the screen
		float sa = box.size.x / box.size.y, ta = (float) r.w / r.h;
		float dw = box.size.x, dh = box.size.y;
		if (sa > ta)
			dw = dh * ta;
		else
			dh = dw / ta;
		float dx = (box.size.x - dw) / 2, dy = (box.size.y - dh) / 2;
		NVGpaint paint = nvgImagePattern(vg, dx, dy, dw, dh, 0.f, img[r.cur], 1.f);
		nvgBeginPath(vg);
		nvgRect(vg, dx, dy, dw, dh);
		nvgFillPaint(vg, paint);
		nvgFill(vg);
	}
};

// ---------------------------------------------------------------- module widget

struct OutputWidget : TheiaWidget {
	TheiaDisplay* display = NULL;

	template <class TLight>
	void latch(float x, float y, int param, int light, const std::string& text) {
		addParam(createLightParamCentered<VCVLightLatch<MediumSimpleLight<TLight>>>(mm2px(Vec(x, y)), module, param, light));
		label(x, y - LABEL_DY, text, 7.f);
	}

	OutputWidget(TheiaOutput* module) {
		begin(module, 20, "OUTPUT", ACC_SYS);
		display = createWidget<TheiaDisplay>(mm2px(Vec(3.f, 12.f)));
		display->box.size = mm2px(Vec(W - 6.f, (W - 6.f) * 9.f / 16.f));
		display->module = module;
		addChild(display);

		TheiaDisplay* disp = display;
		TextDisplay* st = createWidget<TextDisplay>(mm2px(Vec(3.f, 67.5f)));
		st->box.size = mm2px(Vec(W - 6.f, 5.5f));
		st->color = ACC_SYS;
		st->size = 8.5f;
		st->text = [disp]() { return disp->status(); };
		addChild(st);

		latch<WhiteLight>(col(0, 4), 85.f, TheiaOutput::WINDOW_PARAM, TheiaOutput::WINDOW_LIGHT, "WINDOW");
		latch<WhiteLight>(col(1, 4), 85.f, TheiaOutput::FULL_PARAM, TheiaOutput::FULL_LIGHT, "FULLSCREEN");
		latch<RedLight>(col(2, 4), 85.f, TheiaOutput::REC_PARAM, TheiaOutput::REC_LIGHT, "RECORD");
		latch<GreenLight>(col(3, 4), 85.f, TheiaOutput::SYPHON_PARAM, TheiaOutput::SYPHON_LIGHT, "SHARE");
		// The two jacks that press RECORD sit either side of it, in the gaps, so that the buttons stay where they were.
		in((col(1, 4) + col(2, 4)) / 2, 85.f, TheiaOutput::START_INPUT, "START");
		in((col(2, 4) + col(3, 4)) / 2, 85.f, TheiaOutput::STOP_INPUT, "STOP");
		divider(94.f);
		const float by = 108.5f;
		in(col(0, 9), by, TheiaOutput::R_INPUT, "R");
		in(col(1, 9), by, TheiaOutput::G_INPUT, "G");
		in(col(2, 9), by, TheiaOutput::B_INPUT, "B");
		in(col(3, 9), by, TheiaOutput::L_INPUT, "AUD L");
		in(col(4, 9), by, TheiaOutput::RIGHT_INPUT, "AUD R");
		out(col(5, 9), by, TheiaOutput::R_OUTPUT, "R");
		out(col(6, 9), by, TheiaOutput::G_OUTPUT, "G");
		out(col(7, 9), by, TheiaOutput::B_OUTPUT, "B");
		out(col(8, 9), by, TheiaOutput::Y_OUTPUT, "B+W");
		label((col(5, 9) + col(8, 9)) / 2, by - 11.2f, "THRU OUT", 6.5f, COL_DIM);
		label(col(1, 9), by - 11.2f, "VIDEO IN", 6.5f, COL_DIM);
	}

	void appendContextMenu(ui::Menu* menu) override {
		TheiaOutput* m = dynamic_cast<TheiaOutput*>(module);
		if (!m)
			return;
		TheiaWidget::appendContextMenu(menu);
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("Picture"));
		menu->addChild(createIndexSubmenuItem("Precision", {"8-bit", "16-bit (smoother feedback and trails)"},
			[m]() { return (size_t) clamp(m->precision, 0, 1); },
			[m](size_t i) { m->precision = (int) i; }));
		menu->addChild(createIndexSubmenuItem("Logic detail", {"96 steps", "192 steps (more GPU)", "384 steps (much more GPU)"},
			[m]() { return (size_t) clamp(m->logicDetail, 0, 2); },
			[m](size_t i) { m->logicDetail = (int) i; }));
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("Output window"));
		{
			std::vector<std::string> names;
			int n = 0;
			GLFWmonitor** mons = glfwGetMonitors(&n);
			for (int i = 0; i < n; i++) {
				const GLFWvidmode* mode = glfwGetVideoMode(mons[i]);
				const char* nm = glfwGetMonitorName(mons[i]);
				names.push_back(string::f("%d: %s (%dx%d)", i + 1, nm ? nm : "display", mode ? mode->width : 0, mode ? mode->height : 0));
			}
			menu->addChild(createIndexSubmenuItem("Fullscreen display", names,
				[m]() { return (size_t) std::max(m->monitor, 0); },
				[m](size_t i) { m->monitor = (int) i; }));
		}
		menu->addChild(createBoolPtrMenuItem("Keep output window on top", "T in the window", &m->onTop));
		menu->addChild(createBoolPtrMenuItem("VSync output window", "", &m->vsync));
		if (settings::threadCount > 1)
			menu->addChild(createMenuLabel(string::f("Rack uses %d audio threads: if sound drops out, set Engine > Threads to 1", settings::threadCount)));

		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createMenuLabel("Recording"));
		menu->addChild(createBoolPtrMenuItem("Frame-exact (no dropped frames; may run slow, no sound while recording)", "", &m->exactRec));
		menu->addChild(createIndexSubmenuItem("START jack", {"Trigger: starts (and stops, with nothing in STOP)", "Gate: records while it is high"},
			[m]() { return (size_t) m->startIsGate; },
			[m](size_t i) { m->startIsGate = i == 1; }));
		menu->addChild(createIndexSubmenuItem("Codec", {"H.264 (.mp4)", "ProRes 422 HQ (.mov)", "H.264, graphics card encoder (.mp4)"},
			[m]() { return (size_t) m->codec; },
			[m](size_t i) { m->codec = (int) i; }));
		menu->addChild(createMenuItem("Open recordings folder", "", [m]() {
			std::string dir = m->recordDir.empty() ? Recorder::defaultDir() : m->recordDir;
			system::createDirectories(dir);
			system::openDirectory(dir);
		}));
		menu->addChild(createMenuItem("Choose recordings folder...", "", [m]() {
			char* p = osdialog_file(OSDIALOG_OPEN_DIR, NULL, NULL, NULL);
			if (p) {
				m->recordDir = p;
				std::free(p);
			}
		}));
		std::string ff = Recorder::findFfmpeg(m->ffmpegPath);
		menu->addChild(createMenuItem("Locate ffmpeg...", ff.empty() ? "not found" : ff, [m]() {
			char* p = osdialog_file(OSDIALOG_OPEN, NULL, NULL, NULL);
			if (p) {
				m->ffmpegPath = p;
				std::free(p);
			}
		}));
	}
};

Model* modelOutput = createModel<TheiaOutput, OutputWidget>("Output");

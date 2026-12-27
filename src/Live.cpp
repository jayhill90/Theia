#include "Theia.hpp"
#include "Widgets.hpp"
#include "Recorder.hpp"
#include "Video.hpp"

using namespace theia;

#define THEIA_ENUMS_END LIGHTS_LEN = 0

#if defined THEIA_SPOUT || defined THEIA_SYPHON
#define THEIA_RECEIVE 1
extern "C" {
/** Names of the pictures other programs are sharing, one per line. Returns how many. */
int theiaReceiveList(char* out, int cap);
/** `name` as theiaReceiveList gave it, or "" for the first one there is. */
void* theiaReceiveOpen(const char* name);
/** The newest frame as an ordinary texture owned by the receiver, or 0 if there is none. */
unsigned theiaReceiveFrame(void* handle, int* w, int* h, int* topFirst);
void theiaReceiveClose(void* handle);
}
#endif

/** A picture that arrives from outside as a texture: a camera or another program. */
struct LiveSource : TheiaModule {
	// UI thread
	unsigned tex = 0;
	int texW = 0, texH = 0;
	/** The texture's first row is the top of the picture. */
	bool topFirst = true;
	/** Menu: turn the picture upside down, for a source that sends it that way. */
	bool upsideDown = false;
	std::string status;

	std::string liveEmit(Builder& b, int fitParam, int mirrorParam, int o) {
		std::string c = b.shared(this, "c", "vec3", [&]() {
			std::string s = b.sampler([this]() { return tex; });
			// shape of the source against the shape of the picture
			std::string k = b.uni([this]() { return (tex && texW > 0 && texH > 0) ? (float) texW / texH : 0.f; });
			std::string have = b.uni([this]() { return tex ? 1.f : 0.f; });
			std::string up = b.uni([this]() { return topFirst != upsideDown ? 0.f : 1.f; });
			std::string u = b.tmp("p - 0.5", "vec2");
			std::string r = string::f("lv%d", b.counter++);
			b.raw("  float " + r + " = " + k + " > 0.0 ? " + k + " * uRes.y / uRes.x : 1.0;\n"
				// FILL crops the longer side, FIT shows all of it between black bars
				"  if ((" + r + " > 1.0) == (" + b.par(this, fitParam) + " < 0.5)) " + u + ".x /= " + r + ";\n  else " + u + ".y *= " + r + ";\n"
				"  " + u + ".x *= 1.0 - 2.0 * " + b.par(this, mirrorParam) + ";\n");
			return "texture2D(" + s + ", vec2(" + u + ".x + 0.5, mix(" + u + ".y + 0.5, 0.5 - " + u + ".y, " + up + "))).rgb * step(abs(" + u + ".x), 0.5) * step(abs(" + u + ".y), 0.5) * " + have;
		});
		switch (o) {
			case 0: return c + ".r";
			case 1: return c + ".g";
			case 2: return c + ".b";
			default: return "dot(" + c + ", vec3(0.299, 0.587, 0.114))";
		}
	}

	template <class T>
	void liveConfig() {
		config(T::PARAMS_LEN, T::INPUTS_LEN, T::OUTPUTS_LEN, 0);
		configSwitch(T::FIT_PARAM, 0.f, 1.f, 0.f, "Shape", {"Fill the picture (the edges may be cut off)", "Show all of it (black bars)"});
		configSwitch(T::MIRROR_PARAM, 0.f, 1.f, 0.f, "Mirror", {"Off", "Left and right swapped"});
		configOutput(T::R_OUTPUT, "Red");
		configOutput(T::G_OUTPUT, "Green");
		configOutput(T::B_OUTPUT, "Blue");
		configOutput(T::LUMA_OUTPUT, "Brightness");
		rgbOut(T::R_OUTPUT, T::G_OUTPUT, T::B_OUTPUT);
		initTaps();
	}
};

template <class T>
static void livePanel(TheiaWidget* w, T* module, const char* title) {
	w->begin(module, 8, title, ACC_GEN);
	TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(2.5f, 12.f)));
	d->box.size = mm2px(Vec(w->W - 5.f, 6.f));
	d->color = ACC_GEN;
	d->size = 7.5f;
	d->text = [module]() { return module ? module->status : std::string("No picture"); };
	w->addChild(d);
	w->sw2(w->col(0, 2), 34.f, T::FIT_PARAM, "FIT");
	w->label(w->col(0, 2), 40.5f, "FILL", 6.f, COL_DIM);
	w->sw2(w->col(1, 2), 34.f, T::MIRROR_PARAM, "MIRROR");
	w->divider(56.f);
	w->out(w->col(0, 2), 76.f, T::R_OUTPUT, "R");
	w->out(w->col(1, 2), 76.f, T::G_OUTPUT, "G");
	w->out(w->col(0, 2), 100.f, T::B_OUTPUT, "B");
	w->out(w->col(1, 2), 100.f, T::LUMA_OUTPUT, "B+W");
}

template <class T>
static void liveMenu(ui::Menu* menu, T* m) {
	menu->addChild(createCheckMenuItem("Upside down", "", [m]() { return m->upsideDown; }, [m]() { m->upsideDown = !m->upsideDown; }));
}

// ---------------------------------------------------------------- Camera (webcams and capture cards, through ffmpeg)

/** The names in ffmpeg's list of cameras. `windows`: DirectShow's list, otherwise AVFoundation's (Mac). */
std::vector<std::string> theiaParseCameras(const std::string& text, bool windows) {
	std::vector<std::string> names;
	std::istringstream in(text);
	std::string line;
	bool video = !windows ? false : true;
	while (std::getline(in, line)) {
		if (windows) {
			// old ffmpeg: a heading, then one line per device; new ffmpeg: every line says (video) or (audio)
			if (line.find("DirectShow audio devices") != std::string::npos)
				video = false;
			if (line.find("DirectShow video devices") != std::string::npos)
				video = true;
			if (line.find("Alternative name") != std::string::npos || line.find("(audio)") != std::string::npos)
				continue;
			size_t a = line.find('"');
			size_t z = a == std::string::npos ? a : line.find('"', a + 1);
			if (z != std::string::npos && (video || line.find("(video)") != std::string::npos) && z > a + 1)
				names.push_back(line.substr(a + 1, z - a - 1));
		}
		else {
			if (line.find("AVFoundation video devices") != std::string::npos)
				video = true;
			else if (line.find("AVFoundation audio devices") != std::string::npos)
				video = false;
			else if (video) {
				// "[AVFoundation indev @ 0x...] [0] FaceTime HD Camera"
				size_t a = line.find("] [");
				size_t z = a == std::string::npos ? a : line.find("] ", a + 3);
				if (z != std::string::npos && z + 2 < line.size()) {
					std::string n = line.substr(z + 2);
					while (!n.empty() && (n.back() == '\r' || n.back() == ' '))
						n.pop_back();
					if (!n.empty())
						names.push_back(n);
				}
			}
		}
	}
	return names;
}

static std::string runAndRead(std::string cmd) {
	cmd += " 2>&1";
#if defined ARCH_WIN
	cmd = "\"" + cmd + "\"";
	FILE* f = _popen(cmd.c_str(), "r");
#else
	FILE* f = popen(cmd.c_str(), "r");
#endif
	std::string out;
	if (!f)
		return out;
	char buf[512];
	while (std::fgets(buf, sizeof(buf), f) && out.size() < 65536)
		out += buf;
#if defined ARCH_WIN
	_pclose(f);
#else
	pclose(f);
#endif
	return out;
}

static std::vector<std::string> listCameras(const std::string& ffmpeg) {
#if defined ARCH_MAC
	return theiaParseCameras(runAndRead("\"" + ffmpeg + "\" -hide_banner -f avfoundation -list_devices true -i \"\""), false);
#elif defined ARCH_WIN
	return theiaParseCameras(runAndRead("\"" + ffmpeg + "\" -hide_banner -list_devices true -f dshow -i dummy"), true);
#else
	std::vector<std::string> names;
	for (int i = 0; i < 16; i++) {
		std::string p = string::f("/dev/video%d", i);
		if (system::exists(p))
			names.push_back(p);
	}
	return names;
#endif
}

/** The ffmpeg command that sends a camera's pictures as PPM frames. Quotes in a name would end the command, so they are dropped. */
std::string theiaCameraCommand(const std::string& ffmpeg, std::string device) {
	device.erase(std::remove_if(device.begin(), device.end(), [](char c) { return c == '"' || c == '\\' || c == '`' || c == '$' || c == '\n' || c == '\r'; }), device.end());
	std::string in;
#if defined ARCH_MAC
	in = "-f avfoundation -framerate 30 -i \"" + device + ":none\"";
#elif defined ARCH_WIN
	in = "-f dshow -rtbufsize 256M -i video=\"" + device + "\"";
#else
	in = "-f v4l2 -i \"" + device + "\"";
#endif
	return "\"" + ffmpeg + "\" -nostdin -loglevel quiet -fflags nobuffer -flags low_delay " + in
		+ " -an -vf \"scale=min(1280\\,iw):min(720\\,ih):force_original_aspect_ratio=decrease\" -f image2pipe -vcodec ppm -";
}

struct Camera : LiveSource {
	enum ParamId { FIT_PARAM, MIRROR_PARAM, PARAMS_LEN };
	enum InputId { INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, LUMA_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	/** The camera as ffmpeg knows it; "" = none chosen. */
	std::string device;
	bool deviceDirty = true;

	Camera() {
		liveConfig<Camera>();
		status = "Pick a camera in the menu";
	}

	void setDevice(const std::string& d) {
		device = d;
		deviceDirty = true;
	}

	std::string emit(Builder& b, int o) override {
		return liveEmit(b, FIT_PARAM, MIRROR_PARAM, o);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "device", json_string(device.c_str()));
		json_object_set_new(rootJ, "upsideDown", json_boolean(upsideDown));
		return rootJ;
	}
	void dataFromJson(json_t* rootJ) override {
		if (json_t* j = json_object_get(rootJ, "device"))
			setDevice(json_string_value(j) ? json_string_value(j) : "");
		if (json_t* j = json_object_get(rootJ, "upsideDown"))
			upsideDown = json_boolean_value(j);
	}
};

/** Puts a decoded frame into a texture, making the texture first if need be. Leaves the texture binding as it was. */
static void uploadFrame(GLuint& tex, int& w, int& h, const VideoReader::Frame& f) {
	GLint prevTex = 0, prevAlign = 4, prevRowLen = 0;
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
	glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevAlign);
	glGetIntegerv(GL_UNPACK_ROW_LENGTH, &prevRowLen);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	if (!tex || f.w != w || f.h != h) {
		if (tex)
			glDeleteTextures(1, &tex);
		glGenTextures(1, &tex);
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, f.w, f.h, 0, GL_RGB, GL_UNSIGNED_BYTE, f.rgb.data());
		w = f.w;
		h = f.h;
	}
	else {
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, f.w, f.h, GL_RGB, GL_UNSIGNED_BYTE, f.rgb.data());
	}
	glBindTexture(GL_TEXTURE_2D, prevTex);
	glPixelStorei(GL_UNPACK_ALIGNMENT, prevAlign);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, prevRowLen);
}

struct CameraWidget : TheiaWidget {
	VideoReader reader;
	GLuint tex = 0;
	int texW = 0, texH = 0;
	bool got = false;

	CameraWidget(Camera* module) {
		livePanel(this, module, "CAMERA");
	}

	~CameraWidget() {
		reader.stop();
		if (tex)
			glDeleteTextures(1, &tex);
	}

	void step() override {
		Camera* m = dynamic_cast<Camera*>(module);
		if (m) {
			if (m->deviceDirty) {
				m->deviceDirty = false;
				reader.stop();
				got = false;
				m->tex = 0;
				if (m->device.empty()) {
					m->status = "Pick a camera in the menu";
				}
				else {
					std::string ff = Recorder::findFfmpeg("");
					if (ff.empty()) {
						m->status = "ffmpeg not found";
					}
					else {
						reader.launch(theiaCameraCommand(ff, m->device), true);
						m->status = "Starting...";
					}
				}
			}
			// show the newest picture that has arrived
			VideoReader::Frame f, latest;
			bool fresh = false;
			while (reader.pop(f)) {
				latest = std::move(f);
				fresh = true;
			}
			if (fresh) {
				uploadFrame(tex, texW, texH, latest);
				m->tex = tex;
				m->texW = texW;
				m->texH = texH;
				m->topFirst = true;
				if (!got)
					m->status = system::getFilename(m->device);
				got = true;
			}
			else if (!m->device.empty() && reader.running.load() && (reader.failed.load() || reader.ended.load())) {
				// ffmpeg gave up: no such camera, in use elsewhere, or not allowed
#if defined ARCH_MAC
				m->status = got ? "Camera stopped" : "No picture (is Rack allowed to use the camera?)";
#else
				m->status = got ? "Camera stopped" : "No picture from this camera";
#endif
				m->tex = 0;
			}
		}
		TheiaWidget::step();
	}

	void appendContextMenu(ui::Menu* menu) override {
		TheiaWidget::appendContextMenu(menu);
		Camera* m = dynamic_cast<Camera*>(module);
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createSubmenuItem("Camera", m->device.empty() ? "none" : system::getFilename(m->device), [m](ui::Menu* sub) {
			std::string ff = Recorder::findFfmpeg("");
			if (ff.empty()) {
				sub->addChild(createMenuLabel("ffmpeg not found"));
				return;
			}
			sub->addChild(createCheckMenuItem("None", "", [m]() { return m->device.empty(); }, [m]() { m->setDevice(""); }));
			std::vector<std::string> names = listCameras(ff);
			for (const std::string& n : names)
				sub->addChild(createCheckMenuItem(n, "", [m, n]() { return m->device == n; }, [m, n]() { m->setDevice(n); }));
			if (names.empty())
				sub->addChild(createMenuLabel("No cameras found"));
		}));
		menu->addChild(createMenuItem("Start the camera again", "", [m]() { m->deviceDirty = true; }));
		liveMenu(menu, m);
	}
};

Model* modelCamera = createModel<Camera, CameraWidget>("Camera");

// ---------------------------------------------------------------- Receive (pictures shared by other programs: Syphon, Spout)

struct Receive : LiveSource {
	enum ParamId { FIT_PARAM, MIRROR_PARAM, PARAMS_LEN };
	enum InputId { INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, LUMA_OUTPUT, OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };

	/** The sender's name; "" = whichever is found first. */
	std::string sender;
	bool senderDirty = true;

	Receive() {
		liveConfig<Receive>();
		status = "Waiting for a sender";
	}

	void setSender(const std::string& s) {
		sender = s;
		senderDirty = true;
	}

	std::string emit(Builder& b, int o) override {
		return liveEmit(b, FIT_PARAM, MIRROR_PARAM, o);
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "sender", json_string(sender.c_str()));
		json_object_set_new(rootJ, "upsideDown", json_boolean(upsideDown));
		return rootJ;
	}
	void dataFromJson(json_t* rootJ) override {
		if (json_t* j = json_object_get(rootJ, "sender"))
			setSender(json_string_value(j) ? json_string_value(j) : "");
		if (json_t* j = json_object_get(rootJ, "upsideDown"))
			upsideDown = json_boolean_value(j);
	}
};

struct ReceiveWidget : TheiaWidget {
	void* handle = NULL;

	ReceiveWidget(Receive* module) {
		livePanel(this, module, "RECEIVE");
	}

#if defined THEIA_RECEIVE
	~ReceiveWidget() {
		if (handle)
			theiaReceiveClose(handle);
	}

	static std::vector<std::string> senders() {
		std::vector<char> buf(8192, 0);
		theiaReceiveList(buf.data(), (int) buf.size() - 1);
		std::vector<std::string> names;
		std::istringstream in(buf.data());
		std::string line;
		while (std::getline(in, line)) {
			if (!line.empty())
				names.push_back(line);
		}
		return names;
	}

	void step() override {
		Receive* m = dynamic_cast<Receive*>(module);
		if (m) {
			if (m->senderDirty) {
				m->senderDirty = false;
				if (handle)
					theiaReceiveClose(handle);
				handle = theiaReceiveOpen(m->sender.c_str());
				m->tex = 0;
			}
			int w = 0, h = 0, top = 0;
			unsigned t = handle ? theiaReceiveFrame(handle, &w, &h, &top) : 0;
			m->tex = t;
			m->texW = w;
			m->texH = h;
			m->topFirst = top != 0;
			m->status = t ? (m->sender.empty() ? string::f("%dx%d", w, h) : m->sender) : std::string("Waiting for a sender");
		}
		TheiaWidget::step();
	}
#else
	void step() override {
		if (Receive* m = dynamic_cast<Receive*>(module))
			m->status = "Mac and Windows only";
		TheiaWidget::step();
	}
#endif

	void appendContextMenu(ui::Menu* menu) override {
		TheiaWidget::appendContextMenu(menu);
		Receive* m = dynamic_cast<Receive*>(module);
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
#if defined THEIA_RECEIVE
		menu->addChild(createSubmenuItem("Sender", m->sender.empty() ? "first one found" : m->sender, [m](ui::Menu* sub) {
			sub->addChild(createCheckMenuItem("First one found", "", [m]() { return m->sender.empty(); }, [m]() { m->setSender(""); }));
			std::vector<std::string> names = senders();
			for (const std::string& n : names)
				sub->addChild(createCheckMenuItem(n, "", [m, n]() { return m->sender == n; }, [m, n]() { m->setSender(n); }));
			if (names.empty())
				sub->addChild(createMenuLabel("Nothing is being shared right now"));
		}));
#else
		menu->addChild(createMenuLabel("Syphon (Mac) and Spout (Windows) only"));
#endif
		liveMenu(menu, m);
	}
};

Model* modelReceive = createModel<Receive, ReceiveWidget>("Receive");

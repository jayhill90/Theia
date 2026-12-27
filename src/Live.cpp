#include "Theia.hpp"
#include "Widgets.hpp"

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

/** A picture that arrives from outside as a texture, from another program. */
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

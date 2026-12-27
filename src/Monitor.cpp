#include "Theia.hpp"
#include "Widgets.hpp"

using namespace theia;

#define THEIA_ENUMS_END LIGHTS_LEN = 0

// ---------------------------------------------------------------- Monitor (waveform and vectorscope on the panel)

struct Monitor : TheiaModule {
	enum ParamId { MODE_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, INPUTS_LEN };
	enum OutputId { OUTPUTS_LEN };
	enum { THEIA_ENUMS_END };
	/** Size of the small copy of the picture that is measured. */
	static const int MW = 160, MH = 90;

	Monitor() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		configSwitch(MODE_PARAM, 0.f, 3.f, 0.f, "Display", {"Brightness across the picture", "Red, green and blue on top of each other", "Red, green and blue side by side", "Colours as a wheel (vectorscope)"});
		configInput(R_INPUT, "Red (alone: black and white)");
		configInput(G_INPUT, "Green");
		configInput(B_INPUT, "Blue");
		rgbIn(R_INPUT, G_INPUT, B_INPUT);
		initTaps();
	}

	/*
	Nothing is patched to a monitor's outputs, so it asks to be run anyway. Its picture memory is a small copy
	of the input, which the panel reads back from the graphics card a frame later and counts.
	*/
	bool isSink() override {
		return true;
	}
	bool hasBuffer() override {
		return true;
	}
	bool bufferRepeat() override {
		return false;
	}
	void bufferSize(int& bw, int& bh) override {
		bw = MW;
		bh = MH;
	}
	std::string emitBuffer(Builder& b) override {
		std::string c = "vec3(";
		for (int i = 0; i < 3; i++) {
			int src = rgbSource(b, this, R_INPUT, i);
			c += std::string(i ? ", " : "") + (src < 0 ? std::string("0.0") : b.in(this, src));
		}
		return c + ")";
	}
	std::string emit(Builder& b, int o) override {
		return "0.0";
	}
};

struct MonitorDisplay : widget::Widget {
	Monitor* module = NULL;
	static const int DW = 128, DH = 64;
	GLuint fbo = 0, pbo[2] = {0, 0};
	bool pending[2] = {false, false};
	int at = 0;
	std::vector<uint8_t> px, img;
	std::vector<float> acc;
	int image = -1;
	bool fresh = false;

	~MonitorDisplay() {
		if (fbo)
			glDeleteFramebuffers(1, &fbo);
		if (pbo[0])
			glDeleteBuffers(2, pbo);
		if (image >= 0 && APP->window && APP->window->vg)
			nvgDeleteImage(APP->window->vg, image);
	}

	void step() override {
		Widget::step();
		if (!module || !module->bufferTex || module->isBypassed())
			return;
		const int W = Monitor::MW, H = Monitor::MH;
		GLint prevFbo = 0, prevPack = 0, prevAlign = 4, prevRow = 0;
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
		glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &prevPack);
		glGetIntegerv(GL_PACK_ALIGNMENT, &prevAlign);
		glGetIntegerv(GL_PACK_ROW_LENGTH, &prevRow);
		if (!fbo) {
			glGenFramebuffers(1, &fbo);
			glGenBuffers(2, pbo);
			for (int i = 0; i < 2; i++) {
				glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo[i]);
				glBufferData(GL_PIXEL_PACK_BUFFER, W * H * 4, NULL, GL_STREAM_READ);
			}
		}
		glBindFramebuffer(GL_FRAMEBUFFER, fbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, module->bufferTex, 0);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
			glPixelStorei(GL_PACK_ALIGNMENT, 1);
			glPixelStorei(GL_PACK_ROW_LENGTH, 0);
			// ask for this frame, take the one asked for last time: nothing waits for the graphics card
			glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo[at]);
			glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
			pending[at] = true;
			at ^= 1;
			if (pending[at]) {
				px.resize((size_t) W * H * 4);
				glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo[at]);
				glGetBufferSubData(GL_PIXEL_PACK_BUFFER, 0, px.size(), px.data());
				count();
			}
		}
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
		glBindBuffer(GL_PIXEL_PACK_BUFFER, prevPack);
		glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
		glPixelStorei(GL_PACK_ALIGNMENT, prevAlign);
		glPixelStorei(GL_PACK_ROW_LENGTH, prevRow);
	}

	/** Turns the small picture into the display: how many of its points fall on each spot. */
	void count() {
		const int W = Monitor::MW, H = Monitor::MH;
		int mode = clamp((int) std::round(module->params[Monitor::MODE_PARAM].getValue()), 0, 3);
		acc.assign((size_t) DW * DH * 3, 0.f);
		auto add = [&](int x, int y, int c, float v) {
			if (x >= 0 && x < DW && y >= 0 && y < DH)
				acc[((size_t) y * DW + x) * 3 + c] += v;
		};
		for (int y = 0; y < H; y++) {
			for (int x = 0; x < W; x++) {
				const uint8_t* p = &px[((size_t) y * W + x) * 4];
				float l = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2];
				if (mode == 0) {
					int row = (DH - 1) - (int) (l * (DH - 1) / 255.f + 0.5f);
					for (int c = 0; c < 3; c++)
						add(x * DW / W, row, c, c == 1 ? 1.f : 0.75f);
				}
				else if (mode == 3) {
					// blue minus brightness across, red minus brightness up, as on a vectorscope
					int u = DW / 2 + (int) std::round((p[2] - l) * 0.564f / 128.f * (DH / 2 - 2));
					int v = DH / 2 - (int) std::round((p[0] - l) * 0.713f / 128.f * (DH / 2 - 2));
					for (int c = 0; c < 3; c++)
						add(u, v, c, 0.25f + 0.75f * p[c] / 255.f);
				}
				else {
					for (int c = 0; c < 3; c++) {
						int row = (DH - 1) - (int) (p[c] * (DH - 1) / 255.f + 0.5f);
						int col = mode == 1 ? x * DW / W : c * (DW / 3) + x * (DW / 3 - 2) / W + 1;
						add(col, row, c, 1.f);
					}
				}
			}
		}
		// a few points already show; many do not burn out
		float k = mode == 2 ? 0.035f : mode == 3 ? 0.06f : 0.11f;
		img.resize((size_t) DW * DH * 4);
		for (size_t i = 0; i < (size_t) DW * DH; i++) {
			for (int c = 0; c < 3; c++)
				img[i * 4 + c] = (uint8_t) (255.f * (1.f - std::exp(-k * acc[i * 3 + c])));
			img[i * 4 + 3] = 255;
		}
		fresh = true;
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		NVGcontext* vg = args.vg;
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0, 0, box.size.x, box.size.y, 2.f);
		nvgFillColor(vg, nvgRGB(0x08, 0x09, 0x0c));
		nvgFill(vg);
		if (!module)
			return;
		if (vg == APP->window->vg && !img.empty()) {
			if (image < 0)
				image = nvgCreateImageRGBA(vg, DW, DH, 0, img.data());
			else if (fresh)
				nvgUpdateImage(vg, image, img.data());
			fresh = false;
			if (image >= 0) {
				NVGpaint paint = nvgImagePattern(vg, 0, 0, box.size.x, box.size.y, 0.f, image, 1.f);
				nvgBeginPath(vg);
				nvgRect(vg, 0, 0, box.size.x, box.size.y);
				nvgFillPaint(vg, paint);
				nvgFill(vg);
			}
		}
		// the scale: black, half and white, or the middle of the colour wheel
		int mode = clamp((int) std::round(module->params[Monitor::MODE_PARAM].getValue()), 0, 3);
		nvgStrokeColor(vg, nvgRGBA(0xff, 0xff, 0xff, 0x30));
		nvgStrokeWidth(vg, 0.6f);
		nvgBeginPath(vg);
		if (mode == 3) {
			nvgCircle(vg, box.size.x / 2, box.size.y / 2, box.size.y * 0.47f);
			nvgMoveTo(vg, box.size.x / 2 - 4.f, box.size.y / 2);
			nvgLineTo(vg, box.size.x / 2 + 4.f, box.size.y / 2);
			nvgMoveTo(vg, box.size.x / 2, box.size.y / 2 - 4.f);
			nvgLineTo(vg, box.size.x / 2, box.size.y / 2 + 4.f);
		}
		else {
			for (float f : {0.008f, 0.5f, 0.992f}) {
				nvgMoveTo(vg, 0, box.size.y * f);
				nvgLineTo(vg, box.size.x, box.size.y * f);
			}
		}
		nvgStroke(vg);
	}
};

struct MonitorWidget : TheiaWidget {
	MonitorWidget(Monitor* module) {
		begin(module, 12, "MONITOR", ACC_SYS);
		MonitorDisplay* d = createWidget<MonitorDisplay>(mm2px(Vec(2.5f, 13.f)));
		d->box.size = mm2px(Vec(W - 5.f, (W - 5.f) * 0.5f));
		d->module = module;
		addChild(d);
		smallKnob(col(0, 1), 58.f, Monitor::MODE_PARAM, "SHOW");
		label(col(0, 1), 64.5f, "LIGHT   RGB   SIDE BY SIDE   WHEEL", 5.5f, COL_DIM);
		divider(71.f);
		in(col(0, 3), 92.f, Monitor::R_INPUT, "R IN");
		in(col(1, 3), 92.f, Monitor::G_INPUT, "G IN");
		in(col(2, 3), 92.f, Monitor::B_INPUT, "B IN");
	}
};

Model* modelMonitor = createModel<Monitor, MonitorWidget>("Monitor");

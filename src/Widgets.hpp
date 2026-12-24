#pragma once
#include "Theia.hpp"

namespace theia {

static const NVGcolor COL_PANEL = nvgRGB(0x1b, 0x1c, 0x22);
static const NVGcolor COL_TEXT = nvgRGB(0xd8, 0xd9, 0xe0);
static const NVGcolor COL_DIM = nvgRGB(0x8a, 0x8c, 0x99);
static const NVGcolor COL_PLATE = nvgRGB(0x3a, 0x3d, 0x4a);
// accents, one per category of modules
static const NVGcolor ACC_SYS = nvgRGB(0xff, 0xc8, 0x3d);   // system, sound
static const NVGcolor ACC_GEN = nvgRGB(0x4d, 0xd0, 0xe1);   // generators
static const NVGcolor ACC_PROC = nvgRGB(0xb3, 0x88, 0xff);  // mixing and keying
static const NVGcolor ACC_SHAPE = nvgRGB(0xff, 0x9d, 0x52); // shaping
static const NVGcolor ACC_LOGIC = nvgRGB(0x6f, 0xa8, 0xff); // digital logic
static const NVGcolor ACC_COL = nvgRGB(0xff, 0x6e, 0x8a);   // colour
static const NVGcolor ACC_SPACE = nvgRGB(0x7c, 0xe3, 0x8b); // spatial and memory

inline std::shared_ptr<window::Font> uiFont() {
	return APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
}

struct PanelDraw : widget::Widget {
	struct Label {
		Vec pos;
		std::string text;
		float size;
		NVGcolor color;
	};
	std::string title;
	NVGcolor accent;
	std::vector<Label> labels;
	std::vector<Rect> plates;
	std::vector<Rect> lines;

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		nvgBeginPath(vg);
		nvgRect(vg, 0, 0, box.size.x, box.size.y);
		nvgFillColor(vg, COL_PANEL);
		nvgFill(vg);
		// accent bar
		nvgBeginPath(vg);
		nvgRect(vg, 0, 0, box.size.x, mm2px(1.2f));
		nvgFillColor(vg, accent);
		nvgFill(vg);
		// edge
		nvgBeginPath(vg);
		nvgRect(vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f);
		nvgStrokeColor(vg, nvgRGBA(255, 255, 255, 24));
		nvgStrokeWidth(vg, 1.f);
		nvgStroke(vg);
		for (const Rect& r : lines) {
			nvgBeginPath(vg);
			nvgRect(vg, r.pos.x, r.pos.y, r.size.x, r.size.y);
			nvgFillColor(vg, nvgRGBA(255, 255, 255, 28));
			nvgFill(vg);
		}
		for (const Rect& r : plates) {
			nvgBeginPath(vg);
			nvgRoundedRect(vg, r.pos.x, r.pos.y, r.size.x, r.size.y, mm2px(1.2f));
			nvgFillColor(vg, COL_PLATE);
			nvgFill(vg);
		}
		std::shared_ptr<window::Font> font = uiFont();
		if (!font)
			return;
		nvgFontFaceId(vg, font->handle);
		nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFontSize(vg, 13.5f);
		nvgTextLetterSpacing(vg, 1.0f);
		nvgFillColor(vg, accent);
		nvgText(vg, box.size.x / 2, mm2px(7.2f), title.c_str(), NULL);
		nvgFontSize(vg, 8.5f);
		nvgFillColor(vg, COL_DIM);
		nvgText(vg, box.size.x / 2, box.size.y - mm2px(4.0f), "THEIA", NULL);
		nvgTextLetterSpacing(vg, 0.f);
		for (const Label& l : labels) {
			nvgFontSize(vg, l.size);
			nvgFillColor(vg, l.color);
			nvgText(vg, l.pos.x, l.pos.y, l.text.c_str(), NULL);
		}
	}
};

/** Small live text readout. */
struct TextDisplay : widget::Widget {
	std::function<std::string()> text;
	NVGcolor color = COL_TEXT;
	float size = 9.f;

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;
		nvgBeginPath(args.vg);
		nvgRoundedRect(args.vg, 0, 0, box.size.x, box.size.y, 2.f);
		nvgFillColor(args.vg, nvgRGB(0x0c, 0x0d, 0x10));
		nvgFill(args.vg);
		std::shared_ptr<window::Font> font = uiFont();
		if (!font || !text)
			return;
		nvgScissor(args.vg, 0, 0, box.size.x, box.size.y);
		nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, size);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgFillColor(args.vg, color);
		std::string s = text();
		nvgText(args.vg, box.size.x / 2, box.size.y / 2, s.c_str(), NULL);
		nvgResetScissor(args.vg);
	}
};

/** Base widget: code-drawn panel plus mm-based layout helpers that add their own labels. */
struct TheiaWidget : app::ModuleWidget {
	PanelDraw* pd = NULL;
	float W = 0.f; // panel width in mm
	/** Every label sits this far above the centre of its control, so labels in a row share a line. Large knobs use BIG_DY. */
	static constexpr float LABEL_DY = 6.6f;
	static constexpr float BIG_DY = 7.8f;

	void begin(engine::Module* m, int hp, const std::string& title, NVGcolor accent) {
		setModule(m);
		box.size = Vec(hp * RACK_GRID_WIDTH, RACK_GRID_HEIGHT);
		W = hp * 5.08f;
		widget::FramebufferWidget* fb = new widget::FramebufferWidget;
		fb->box.size = box.size;
		pd = new PanelDraw;
		pd->box.size = box.size;
		pd->title = title;
		pd->accent = accent;
		fb->addChild(pd);
		setPanel(fb);
		if (hp >= 6) {
			addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
			addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		}
	}

	void appendContextMenu(ui::Menu* menu) override {
		TheiaModule* tm = dynamic_cast<TheiaModule*>(module);
		if (!tm || tm->rgbIns.empty())
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createBoolPtrMenuItem("One-cable colour (G and B follow the R cable)", "", &tm->oneCable));
	}

	/** Centre x of column i of n. */
	float col(int i, int n) {
		return W * (i + 0.5f) / n;
	}

	/** Like col(), but keeps a margin at the panel edges: for rows of four jacks on a narrow panel. */
	float colM(int i, int n, float margin = 1.3f) {
		return margin + (W - 2.f * margin) * (i + 0.5f) / n;
	}

	void label(float x, float y, const std::string& text, float size = 7.5f, NVGcolor color = COL_TEXT) {
		PanelDraw::Label l;
		l.pos = mm2px(Vec(x, y));
		l.text = text;
		l.size = size * 1.22f;
		l.color = color;
		pd->labels.push_back(l);
	}

	void divider(float y) {
		pd->lines.push_back(Rect(mm2px(Vec(2.f, y)), mm2px(Vec(W - 4.f, 0.25f))));
	}

	void knob(float x, float y, int id, const std::string& text) {
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(x, y)), module, id));
		label(x, y - BIG_DY, text);
	}
	void smallKnob(float x, float y, int id, const std::string& text) {
		addParam(createParamCentered<RoundSmallBlackKnob>(mm2px(Vec(x, y)), module, id));
		label(x, y - LABEL_DY, text);
	}
	void trim(float x, float y, int id, const std::string& text) {
		addParam(createParamCentered<Trimpot>(mm2px(Vec(x, y)), module, id));
		if (!text.empty())
			label(x, y - 5.2f, text);
	}
	void sw2(float x, float y, int id, const std::string& text) {
		addParam(createParamCentered<CKSS>(mm2px(Vec(x, y)), module, id));
		label(x, y - LABEL_DY, text);
	}
	void sw3(float x, float y, int id, const std::string& text) {
		addParam(createParamCentered<CKSSThree>(mm2px(Vec(x, y)), module, id));
		label(x, y - LABEL_DY, text);
	}
	/** `labelDy` lets a jack's label line up with a large knob's label in the same row. */
	void in(float x, float y, int id, const std::string& text, float labelDy = LABEL_DY) {
		addInput(createInputCentered<PJ301MPort>(mm2px(Vec(x, y)), module, id));
		if (!text.empty())
			label(x, y - labelDy, text, 7.f, COL_DIM);
	}
	void out(float x, float y, int id, const std::string& text) {
		pd->plates.push_back(Rect(mm2px(Vec(x - 4.4f, y - 8.7f)), mm2px(Vec(8.8f, 13.6f))));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(x, y)), module, id));
		if (!text.empty())
			label(x, y - LABEL_DY, text, 7.f, COL_TEXT);
	}
};

} // namespace theia

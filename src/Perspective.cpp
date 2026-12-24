#include "Theia.hpp"
#include "Widgets.hpp"

using namespace theia;

// ---------------------------------------------------------------- Perspective (puts a picture on surfaces in 3D space)

/*
One ray per pixel is sent into a simple scene and the point it hits gives a picture coordinate `uv` and a distance.
The picture is read from this module's own buffer (one frame old), which the renderer keeps with mipmaps so that
distant parts stay smooth. Units: the picture is 1 high and `aspect` wide. x right, y up, z away from the viewer.
*/
struct Perspective : TheiaModule {
	enum ParamId { SCENE_PARAM, TILT_PARAM, TURN_PARAM, ROLL_PARAM, ZOOM_PARAM, SIZE_PARAM, MOVE_PARAM, FOG_PARAM, RELIEF_PARAM, TILE_PARAM, PARAMS_LEN };
	enum InputId { R_INPUT, G_INPUT, B_INPUT, HEIGHT_INPUT, TILT_INPUT, TURN_INPUT, ROLL_INPUT, ZOOM_INPUT, SIZE_INPUT, MOVE_INPUT, FOG_INPUT, RELIEF_INPUT, INPUTS_LEN };
	enum OutputId { R_OUTPUT, G_OUTPUT, B_OUTPUT, X_OUTPUT, Y_OUTPUT, DEPTH_OUTPUT, MASK_OUTPUT, OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };
	enum Scene { CARD, FLOOR, FLOOR_CEILING, CORRIDOR, TUNNEL, CUBE, BALL, SCENES_LEN };

	// UI thread. Distance travelled in pictures, kept within 4 because every tiling repeats after 1, 2 or 4.
	double pos = 0.0;
	/** Steps taken to find the raised surface: fast, normal, fine. */
	int detail = 1;
	int reliefSteps() {
		static const int steps[3] = {16, 32, 64};
		return steps[clamp(detail, 0, 2)];
	}
	int64_t last = -1;

	static const char* sceneName(int s) {
		static const char* names[SCENES_LEN] = {"Card", "Floor", "Floor and ceiling", "Corridor", "Tunnel", "Cube", "Ball"};
		return names[clamp(s, 0, SCENES_LEN - 1)];
	}
	int scene() {
		return clamp((int) std::round(params[SCENE_PARAM].getValue()), 0, SCENES_LEN - 1);
	}
	bool isObject() {
		int s = scene();
		return s == CARD || s == CUBE || s == BALL;
	}
	bool hasRelief() {
		return scene() <= FLOOR_CEILING && (params[RELIEF_PARAM].getValue() > 0.f || inputs[RELIEF_INPUT].isConnected());
	}

	Perspective() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		std::vector<std::string> names;
		for (int i = 0; i < SCENES_LEN; i++)
			names.push_back(sceneName(i));
		configSwitch(SCENE_PARAM, 0.f, SCENES_LEN - 1, FLOOR, "Scene", names);
		configParam(TILT_PARAM, -1.f, 1.f, 0.f, "Tilt", "°", 0.f, 90.f);
		configParam(TURN_PARAM, -1.f, 1.f, 0.f, "Turn", "°", 0.f, 180.f);
		configParam(ROLL_PARAM, -1.f, 1.f, 0.f, "Roll", "°", 0.f, 180.f);
		configParam(ZOOM_PARAM, -2.f, 2.f, 0.f, "Zoom", "x", 2.f);
		configParam(SIZE_PARAM, -2.f, 2.f, 0.f, "Picture size on the surface", "x", 2.f);
		configParam(MOVE_PARAM, -2.f, 2.f, 0.25f, "Movement", " pictures per second");
		configParam(FOG_PARAM, 0.f, 1.f, 0.5f, "Darken with distance", "%", 0.f, 100.f);
		configParam(RELIEF_PARAM, 0.f, 1.f, 0.f, "Relief (Card and Floor scenes)", "%", 0.f, 100.f);
		configSwitch(TILE_PARAM, 0.f, 2.f, 2.f, "Edges of the picture", {"Black", "Mirror", "Repeat"});
		configInput(R_INPUT, "Red (alone: monochrome)");
		configInput(G_INPUT, "Green");
		configInput(B_INPUT, "Blue");
		configInput(HEIGHT_INPUT, "Height for RELIEF (unpatched: the picture's brightness)");
		configInput(TILT_INPUT, "Tilt (5 V = 90°)");
		configInput(TURN_INPUT, "Turn (5 V = 180°)");
		configInput(ROLL_INPUT, "Roll (5 V = 180°)");
		configInput(ZOOM_INPUT, "Zoom (5 V = one doubling)");
		configInput(SIZE_INPUT, "Picture size (5 V = one doubling)");
		configInput(MOVE_INPUT, "Movement (CV, 5 V = one picture per second)");
		configInput(FOG_INPUT, "Darken with distance");
		configInput(RELIEF_INPUT, "Relief");
		configOutput(R_OUTPUT, "Red");
		configOutput(G_OUTPUT, "Green");
		configOutput(B_OUTPUT, "Blue");
		configOutput(X_OUTPUT, "Horizontal ramp across each picture on the surface");
		configOutput(Y_OUTPUT, "Vertical ramp down each picture on the surface");
		configOutput(DEPTH_OUTPUT, "Depth (near = white, far = black)");
		configOutput(MASK_OUTPUT, "Mask (white where there is a surface)");
		for (int i = 0; i < 3; i++)
			configBypass(R_INPUT + i, R_OUTPUT + i);
		rgbIn(R_INPUT, G_INPUT, B_INPUT);
		rgbOut(R_OUTPUT, G_OUTPUT, B_OUTPUT);
		initTaps();
	}

	int variant() override {
		return 1 + scene() * 4 + (hasRelief() ? 1 + clamp(detail, 0, 2) : 0);
	}

	void frame(const FrameInfo& fi) override {
		if (last >= 0 && fi.frame > last) {
			pos += (params[MOVE_PARAM].getValue() + 0.2 * cvVoltage(MOVE_INPUT)) * double(fi.frame - last) / fi.fps;
			pos -= 4.0 * std::floor(pos / 4.0);
		}
		last = fi.frame;
	}

	json_t* dataToJson() override {
		json_t* rootJ = json_object();
		json_object_set_new(rootJ, "reliefDetail", json_integer(detail));
		return rootJ;
	}
	void dataFromJson(json_t* rootJ) override {
		if (json_t* j = json_object_get(rootJ, "reliefDetail"))
			detail = clamp((int) json_integer_value(j), 0, 2);
	}

	bool hasBuffer() override {
		return inputs[R_INPUT].isConnected() || inputs[G_INPUT].isConnected() || inputs[B_INPUT].isConnected() || inputs[HEIGHT_INPUT].isConnected();
	}
	bool bufferMipmaps() override {
		return true;
	}
	bool hasPicture(Builder& b) {
		return b.isConnected(this, R_INPUT) || b.isConnected(this, G_INPUT) || b.isConnected(this, B_INPUT);
	}
	std::string emitBuffer(Builder& b) override {
		return b.shared(this, "pic", "vec3", [&]() {
			std::string r = b.in(this, R_INPUT), g = r, bl = r;
			if (b.isConnected(this, G_INPUT) || b.isConnected(this, B_INPUT)) {
				g = b.in(this, G_INPUT);
				bl = b.in(this, B_INPUT);
			}
			return "vec3(" + r + ", " + g + ", " + bl + ")";
		});
	}
	std::string emitBufferAlpha(Builder& b) override {
		if (b.isConnected(this, HEIGHT_INPUT))
			return b.in(this, HEIGHT_INPUT);
		return "dot(clamp(" + emitBuffer(b) + ", 0.0, 1.0), vec3(0.299, 0.587, 0.114))";
	}

	std::string cvPar(Builder& b, int param, int input) {
		return "(" + b.par(this, param) + " + " + b.in(this, input) + ")";
	}

	/** Traces the scene. Declares and returns a vec4: uv (before tiling), depth 0..1, mask 0..1. */
	std::string trace(Builder& b) {
		return b.shared(this, "hit", "vec4", [&]() {
			int s = scene();
			bool obj = isObject();
			std::string n = string::f("%d", b.counter++);
			auto v = [&](const char* name) { return std::string(name) + n; };
			std::string A = v("A"), o = v("o"), d = v("d"), a = v("a"), z = v("z"), sz = v("sz"), mv = v("mv"), t = v("t"), uv = v("uv"), m = v("m"), dep = v("dp");
			// With black edges a moving picture comes round again after four picture lengths.
			b.funcDecl += "vec2 fold" + n + "(vec2 u) { return " + b.par(this, TILE_PARAM) + " > 0.5 ? u : vec2(u.x, fract((u.y + 1.5) * 0.25) * 4.0 - 1.5); }\n";
			std::string c;
			c += "  float " + A + " = uRes.x / uRes.y;\n";
			c += "  float " + z + " = exp2(clamp(" + cvPar(b, ZOOM_PARAM, ZOOM_INPUT) + ", -4.0, 4.0));\n";
			if (s == CUBE || s == BALL)
				c += "  " + z + " = min(" + z + ", " + (s == CUBE ? "2.1" : "2.6") + ");\n"; // stay outside
			c += "  float " + sz + " = exp2(clamp(-" + cvPar(b, SIZE_PARAM, SIZE_INPUT) + ", -4.0, 4.0));\n";
			c += "  float " + mv + " = " + b.uni([this]() { return (float) pos; }) + ";\n";
			c += "  vec3 " + a + " = vec3(" + std::string(obj ? "-" : "") + "1.5707963, 3.1415927, 3.1415927) * vec3(" + cvPar(b, TILT_PARAM, TILT_INPUT) + ", " + cvPar(b, TURN_PARAM, TURN_INPUT) + ", " + cvPar(b, ROLL_PARAM, ROLL_INPUT) + ");\n";
			if (s == CUBE)
				c += "  " + a + ".y += " + mv + " * 1.5707963;\n";
			// viewer: objects are looked at from outside, everything else from inside
			c += "  vec3 " + o + " = vec3(0.0, 0.0, " + (obj ? "-1.2 / " + z : std::string("0.0")) + ");\n";
			c += "  vec3 " + d + " = vec3((p.x - 0.5) * " + A + ", 0.5 - p.y, 1.2" + (obj ? std::string() : " * " + z) + ");\n";
			std::string dz = v("dz"); // distance straight ahead per unit of t
			c += "  float " + dz + " = " + d + ".z" + (s == BALL ? " / length(" + d + ")" : std::string()) + ";\n";
			auto rot = [&](const std::string& x, const std::string& axes, const std::string& ang) {
				std::string v2 = x + "." + axes;
				return "  " + v2 + " = vec2(cos(" + ang + ") * " + x + "." + axes[0] + " - sin(" + ang + ") * " + x + "." + axes[1] + ", sin(" + ang + ") * " + x + "." + axes[0] + " + cos(" + ang + ") * " + x + "." + axes[1] + ");\n";
			};
			for (const std::string& x : {o, d}) {
				c += rot(x, "xy", a + ".z");
				c += rot(x, "zy", "(-" + a + ".x)");
				c += rot(x, "zx", a + ".y");
			}
			// avoid divisions by zero
			c += "  " + d + " += vec3(1e-5) * (step(0.0, " + d + ") * 2.0 - 1.0);\n";
			c += "  float " + t + " = 0.0;\n  float " + m + " = 1.0;\n  float " + dep + " = 0.0;\n  vec2 " + uv + " = vec2(0.0);\n";

			if (s <= FLOOR_CEILING) {
				// A plane, in coordinates (across, height above it, along it).
				std::string O = v("O"), D = v("D");
				if (s == CARD) {
					// seen from either side
					std::string sd = v("sd");
					c += "  float " + sd + " = " + o + ".z < 0.0 ? 1.0 : -1.0;\n";
					c += "  vec3 " + O + " = vec3(" + o + ".x, -" + o + ".z * " + sd + ", " + o + ".y);\n";
					c += "  vec3 " + D + " = vec3(" + d + ".x, -" + d + ".z * " + sd + ", " + d + ".y);\n";
				}
				else {
					std::string sd = s == FLOOR ? std::string("1.0") : v("sd");
					if (s == FLOOR_CEILING)
						c += "  float " + sd + " = " + d + ".y < 0.0 ? 1.0 : -1.0;\n";
					c += "  vec3 " + O + " = vec3(0.0, 0.5, 0.0);\n";
					c += "  vec3 " + D + " = vec3(" + d + ".x, " + d + ".y * " + sd + ", " + d + ".z);\n";
				}
				c += "  " + m + " = step(" + D + ".y, -1e-4);\n";
				// nothing is further away than 60 pictures: coordinates that grow without limit upset texture filtering
				c += "  " + D + ".y = min(" + D + ".y, -" + O + ".y * length(" + D + ") / 60.0 - 1e-4);\n";
				c += "  " + t + " = -" + O + ".y / " + D + ".y;\n";
				auto map = [&](const std::string& q) {
					// on the ceiling the picture runs the other way, so that it is not reversed
					std::string flip = s == FLOOR_CEILING ? " * vec2(1.0, " + v("sd") + ") + vec2(0.0, 0.5 - 0.5 * " + v("sd") + ")" : std::string();
					return "fold" + n + "(vec2(" + q + ".x / " + A + ", " + q + ".z) * " + sz + " + vec2(0.5, " + (s == CARD ? "0.5" : "-1.25 * " + sz) + " + " + mv + "))" + flip;
				};
				if (s == CARD)
					c += "  " + m + " *= step(0.004, " + O + ".y);\n"; // exactly edge-on there is nothing to see
				else
					c += "  " + m + " *= 1.0 - smoothstep(35.0, 58.0, " + t + " * length(" + D + "));\n"; // soft horizon
				if (hasRelief()) {
					// March down through the layer the relief can occupy, then close in on the surface.
					std::string tex = b.bufferSampler(this);
					bool have = hasBuffer();
					b.cost += 0.5 * reliefSteps();
					std::string H = v("H"), t0 = v("ta"), dt = v("dt"), q = v("q"), hh = v("hh"), i = v("i");
					c += "  float " + H + " = 0.4 * clamp(" + cvPar(b, RELIEF_PARAM, RELIEF_INPUT) + ", 0.0, 1.0)" + (s == CARD ? "" : " * (1.0 - smoothstep(4.0, 16.0, " + t + " * length(" + D + ")))") + ";\n";
					c += "  " + H + " = min(" + H + ", 0.9 * " + O + ".y);\n"; // the viewer stays above it
					c += "  float " + t0 + " = max((" + H + " - " + O + ".y) / " + D + ".y, 0.0);\n";
					c += "  float " + dt + " = (" + t + " - " + t0 + string::f(") / %d.0;\n", reliefSteps());
					c += "  float " + hh + " = 0.0;\n  vec3 " + q + ";\n";
					std::string sample = "    " + q + " = " + O + " + " + D + " * " + t0 + ";\n    " + hh + " = " + (have ? lookup(b, tex, map(q), v("w"), -1.0f) + ".a" : std::string("0.0")) + ";\n";
					c += "  for (int " + i + " = 0; " + i + string::f(" < %d; ", reliefSteps()) + i + "++) {\n" + sample + "    if (" + q + ".y <= " + H + " * " + hh + ") break;\n    " + t0 + " += " + dt + ";\n  }\n";
					c += "  for (int " + i + " = 0; " + i + " < 5; " + i + "++) {\n    " + dt + " *= 0.5;\n" + sample + "    " + t0 + " += " + q + ".y <= " + H + " * " + hh + " ? -" + dt + " : " + dt + ";\n  }\n";
					c += "  " + t + " = " + t0 + ";\n";
				}
				std::string q = v("P");
				c += "  vec3 " + q + " = " + O + " + " + D + " * " + t + ";\n";
				c += "  " + uv + " = " + map(q) + ";\n";
			}
			else if (s == CORRIDOR) {
				std::string tx = v("tx"), ty = v("ty"), q = v("P");
				c += "  float " + tx + " = 0.5 * " + A + " / max(abs(" + d + ".x), 0.01 * abs(" + d + ".z));\n  float " + ty + " = 0.5 / max(abs(" + d + ".y), 0.01 * abs(" + d + ".z));\n";
				c += "  " + t + " = min(" + tx + ", " + ty + ");\n  vec3 " + q + " = " + d + " * " + t + ";\n";
				// floor and ceiling run away from the viewer; the walls carry the picture upright
				c += "  " + uv + " = " + ty + " < " + tx + " ? fold" + n + "(vec2(" + q + ".x / " + A + ", " + q + ".z - 1.25) * " + sz + " + vec2(0.5, " + mv + "))"
					" : fold" + n + "(vec2(" + q + ".y, " + q + ".z / " + A + " - 0.75) * " + sz + " + vec2(0.5, " + mv + ")).yx;\n";
				// on the right-hand wall the picture runs the other way, so that it is not reversed
				c += "  if (" + ty + " < " + tx + " && " + d + ".y > 0.0) " + uv + ".y = 1.0 - " + uv + ".y;\n"; // same for the ceiling
				c += "  if (" + tx + " <= " + ty + " && " + d + ".x > 0.0) " + uv + ".x = 1.0 - " + uv + ".x;\n";
			}
			else if (s == TUNNEL) {
				std::string g = v("g"), k = v("k");
				c += "  " + t + " = 0.6 / max(length(" + d + ".xy), 0.01 * abs(" + d + ".z));\n";
				c += around(b, g, k, "atan(" + d + ".x, -" + d + ".y)", "3.0", sz);
				c += "  " + uv + " = fold" + n + "(vec2(" + g + " * " + k + " + 0.5, (" + d + ".z * " + t + " - 1.45) * " + sz + " + " + mv + "));\n";
			}
			else if (s == BALL) {
				std::string B = v("B"), C = v("C"), h = v("h"), q = v("P"), g = v("g"), k = v("k");
				c += "  " + d + " = normalize(" + d + ");\n";
				c += "  float " + B + " = dot(" + o + ", " + d + ");\n  float " + C + " = dot(" + o + ", " + o + ") - 0.1764;\n  float " + h + " = " + B + " * " + B + " - " + C + ";\n";
				c += "  " + m + " = clamp(" + h + " / max(fwidth(" + h + "), 1e-6), 0.0, 1.0);\n";
				c += "  " + t + " = -" + B + " - sqrt(max(" + h + ", 0.0));\n  vec3 " + q + " = (" + o + " + " + d + " * " + t + ") / 0.42;\n";
				c += around(b, g, k, "(atan(" + q + ".x, -" + q + ".z) + " + mv + " * 1.5707963)", "2.0", sz);
				c += "  " + uv + " = vec2(" + g + " * " + k + " + 0.5, asin(clamp(" + q + ".y, -1.0, 1.0)) / 3.1415927 * " + k + " * 0.5 + 0.5);\n";
			}
			else { // CUBE
				std::string a3 = v("na"), b3 = v("nb"), t2 = v("tb"), q = v("P");
				c += "  vec3 " + a3 + " = -" + o + " / " + d + ";\n  vec3 " + b3 + " = vec3(0.3) / abs(" + d + ");\n";
				c += "  " + b3 + " = " + a3 + " - " + b3 + ";\n  " + a3 + " = 2.0 * " + a3 + " - " + b3 + ";\n"; // entry and exit distances
				c += "  " + t + " = max(max(" + b3 + ".x, " + b3 + ".y), " + b3 + ".z);\n  float " + t2 + " = min(min(" + a3 + ".x, " + a3 + ".y), " + a3 + ".z) - " + t + ";\n";
				c += "  " + m + " = clamp(" + t2 + " / max(fwidth(" + t2 + "), 1e-6), 0.0, 1.0) * step(0.0, " + t + ");\n";
				c += "  vec3 " + q + " = (" + o + " + " + d + " * " + t + ") / 0.6;\n";
				// the picture stands upright on the four sides
				c += "  " + uv + " = " + t + " == " + b3 + ".y ? vec2(" + q + ".x, " + q + ".z * -sign(" + d + ".y)) : (" + t + " == " + b3 + ".z ? vec2(" + q + ".x * sign(" + d + ".z), " + q + ".y) : vec2(" + q + ".z * -sign(" + d + ".x), " + q + ".y));\n";
				c += "  " + uv + " = " + uv + " * " + sz + " * 0.99 + 0.5;\n";
			}
			// Depth: across the object from front to back, or falling with distance.
			if (obj)
				c += "  " + dep + " = clamp(0.5 - (" + t + " * " + dz + " - 1.2 / " + z + ") / 1.2, 0.0, 1.0);\n";
			else
				c += "  " + dep + " = clamp(1.2 / max(" + t + " * " + dz + ", 1e-3), 0.0, 1.0);\n";
			c += "  if (" + m + " <= 0.0) " + uv + " = vec2(0.5);\n";
			b.raw(c);
			return "vec4(" + uv + ", " + dep + " * step(0.001, " + m + "), " + m + ")";
		});
	}

	/** Whole number of pictures `k` around a full turn, and the angle `g` in turns without a visible join. */
	std::string around(Builder& b, const std::string& g, const std::string& k, const std::string& angle, const std::string& count, const std::string& sz) {
		std::string mirror = b.par(this, TILE_PARAM);
		std::string c;
		// an even number, so that mirrored pictures meet
		c += "  float " + k + " = abs(" + mirror + " - 1.0) < 0.5 ? max(floor(" + count + " * " + sz + " * 0.5 + 0.5), 1.0) * 2.0 : max(floor(" + count + " * " + sz + " + 0.5), 1.0);\n";
		c += "  float " + g + " = fract(" + angle + " / 6.2831853 + 0.5) - 0.5;\n";
		c += "  float " + g + "b = fract(" + g + ");\n";
		c += "  if (fwidth(" + g + "b) < 0.5 * fwidth(" + g + ")) " + g + " = " + g + "b;\n";
		return c;
	}

	/** GLSL: the point of the tile in 0..1 for surface coordinate `uv`; y up. */
	std::string tile(Builder& b, const std::string& uv) {
		std::string mode = b.par(this, TILE_PARAM);
		return "(" + mode + " > 1.5 ? " + uv + " : (" + mode + " > 0.5 ? 1.0 - abs(mod(" + uv + ", 2.0) - 1.0) : " + uv + "))";
	}
	std::string lookup(Builder& b, const std::string& tex, const std::string& uv, const std::string& name, float bias) {
		std::string f = "tex" + name;
		b.funcDecl += "vec4 " + f + "(vec2 uv) {\n  vec2 q = " + tile(b, "uv") + ";\n  vec2 e = abs(q - 0.5);\n"
			"  return texture2D(" + tex + ", q" + string::f(", %.1f", bias) + ") * (" + b.par(this, TILE_PARAM) + " > 0.5 ? 1.0 : step(max(e.x, e.y), 0.5));\n}\n";
		return f + "(" + uv + ")";
	}

	std::string emit(Builder& b, int o) override {
		std::string h = trace(b);
		// position within the tile, and coverage: with black edges only one picture is there
		std::string q = b.shared(this, "q", "vec2", [&]() { return tile(b, h + ".xy"); });
		std::string cover = b.shared(this, "cov", "float", [&]() {
			std::string e = b.tmp("(0.5 - abs(" + q + " - 0.5)) / max(fwidth(" + h + ".xy), vec2(1e-6)) + 0.5", "vec2");
			return h + ".w * (" + b.par(this, TILE_PARAM) + " > 0.5 ? 1.0 : clamp(" + e + ".x, 0.0, 1.0) * clamp(" + e + ".y, 0.0, 1.0))";
		});
		if (o == X_OUTPUT || o == Y_OUTPUT) {
			// the ramps settle to mid grey where they repeat too finely to be drawn
			std::string w = b.shared(this, "fine", "vec2", [&]() { return "smoothstep(vec2(0.25), vec2(0.7), fwidth(" + h + ".xy))"; });
			return o == X_OUTPUT ? "mix(fract(" + q + ".x), 0.5, " + w + ".x) * " + cover : "mix(1.0 - fract(" + q + ".y), 0.5, " + w + ".y) * " + cover;
		}
		if (o == DEPTH_OUTPUT)
			return h + ".z * " + cover;
		if (o == MASK_OUTPUT)
			return cover;
		std::string c = b.shared(this, "c", "vec3", [&]() {
			// objects only darken behind their middle, so a flat card keeps its brightness
			std::string shade = cover + " * pow(clamp(" + h + ".z" + (isObject() ? " * 2.0" : "") + ", 0.0001, 1.0), 1.6 * clamp(" + cvPar(b, FOG_PARAM, FOG_INPUT) + ", 0.0, 1.0))";
			if (hasPicture(b)) {
				std::string s = b.bufferSampler(this);
				return "texture2D(" + s + ", " + q + ").rgb * " + shade;
			}
			// nothing patched: a grid, four cells to a picture, fading to its average where the lines get too fine
			std::string w = b.tmp("max(fwidth(" + h + ".xy) * 4.0, vec2(1e-6))", "vec2");
			std::string l = b.tmp("clamp(1.5 - (0.5 - abs(fract(" + h + ".xy * 4.0) - 0.5)) / max(" + w + ", vec2(0.02)), 0.0, 1.0) * clamp(1.6 - 2.0 * " + w + ", 0.0, 1.0)", "vec2");
			return "vec3(max(" + l + ".x, " + l + ".y)) * " + shade;
		});
		static const char* ch[3] = {".r", ".g", ".b"};
		return c + ch[clamp(o, 0, 2)];
	}
};

struct PerspectiveWidget : TheiaWidget {
	PerspectiveWidget(Perspective* module) {
		begin(module, 14, "PERSPECTIVE", ACC_SPACE);
		TextDisplay* d = createWidget<TextDisplay>(mm2px(Vec(2.5f, 12.f)));
		d->box.size = mm2px(Vec(W - 5.f, 6.f));
		d->color = ACC_SPACE;
		d->text = [module]() {
			return std::string(Perspective::sceneName(module ? module->scene() : (int) Perspective::FLOOR));
		};
		addChild(d);
		static const char* top[5] = {"SCENE", "TILT", "TURN", "ROLL", "ZOOM"};
		static const char* low[4] = {"SIZE", "MOVE", "FOG", "RELIEF"};
		for (int i = 0; i < 5; i++)
			smallKnob(colM(i, 5), 30.f, Perspective::SCENE_PARAM + i, top[i]);
		sw3(colM(0, 5), 56.f, Perspective::TILE_PARAM, "EDGES");
		for (int i = 0; i < 4; i++) {
			in(colM(i + 1, 5), 41.f, Perspective::TILT_INPUT + i, "");
			smallKnob(colM(i + 1, 5), 56.f, Perspective::SIZE_PARAM + i, low[i]);
			in(colM(i + 1, 5), 67.f, Perspective::SIZE_INPUT + i, "");
		}
		divider(75.f);
		static const char* ins[4] = {"R IN", "G IN", "B IN", "HEIGHT"};
		for (int i = 0; i < 4; i++)
			in(col(i, 4), 87.f, Perspective::R_INPUT + i, ins[i]);
		static const char* outs[7] = {"R", "G", "B", "X", "Y", "DEPTH", "MASK"};
		for (int i = 0; i < 7; i++)
			out(colM(i, 7, 1.f), 107.f, Perspective::R_OUTPUT + i, outs[i]);
	}

	void appendContextMenu(ui::Menu* menu) override {
		TheiaWidget::appendContextMenu(menu);
		Perspective* m = dynamic_cast<Perspective*>(module);
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createIndexSubmenuItem("Relief detail", {"Fast (least GPU time)", "Normal", "Fine (most GPU time)"},
			[m]() { return (size_t) m->detail; },
			[m](size_t i) { m->detail = (int) i; }));
	}
};

Model* modelPerspective = createModel<Perspective, PerspectiveWidget>("Perspective");

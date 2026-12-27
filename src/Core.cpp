#include <algorithm>
#include "Theia.hpp"

namespace theia {

const std::vector<VideoFormat>& formats() {
	static const std::vector<VideoFormat> f = {
		{"720p 60", 1280, 720, 60.0},
		{"1080p 60", 1920, 1080, 60.0},
		{"1080p 30", 1920, 1080, 30.0},
		{"NTSC 640x480 59.94", 640, 480, 60000.0 / 1001.0},
		{"PAL 768x576 50", 768, 576, 50.0},
		{"4:3 1440x1080 60", 1440, 1080, 60.0},
		{"Square 1080 60", 1080, 1080, 60.0},
		{"Vertical 1080x1920 60", 1080, 1920, 60.0},
		// saved patches store the position in this list: only ever add to the end
		{"1440p 60", 2560, 1440, 60.0},
		{"4K 30", 3840, 2160, 30.0},
		{"4K 60", 3840, 2160, 60.0},
	};
	return f;
}

const char* VERTEX_SHADER =
	"#version 120\n"
	"varying vec2 vUv;\n"
	"void main() {\n"
	"  vUv = gl_MultiTexCoord0.xy;\n"
	"  gl_Position = gl_Vertex;\n"
	"}\n";

static const char* PRELUDE =
	"#version 120\n"
	"uniform vec2 uRes;\n"
	"uniform float uHAct;\n"
	"uniform sampler2D uCv;\n"
	"uniform sampler2D uPrev;\n"
	"varying vec2 vUv;\n"
	"float cv(float row, vec2 p) {\n"
	"  return texture2D(uCv, vec2(clamp(p.y, 0.0, 1.0), (row + 0.5) / 64.0)).r;\n"
	"}\n"
	"float fold(float x) {\n"
	"  return 1.0 - abs(mod(x, 2.0) - 1.0);\n"
	"}\n"
	"vec3 rgb2ypp(vec3 c) {\n"
	"  float y = dot(c, vec3(0.299, 0.587, 0.114));\n"
	"  return vec3(y, (c.b - y) * 0.564, (c.r - y) * 0.713);\n"
	"}\n"
	"vec3 ypp2rgb(vec3 c) {\n"
	"  return vec3(c.x + 1.402 * c.z, c.x - 0.344 * c.y - 0.714 * c.z, c.x + 1.772 * c.y);\n"
	"}\n"
	"vec3 procamp(vec3 c, float br, float co, float sa, float hu) {\n"
	"  vec3 k = rgb2ypp(c);\n"
	"  float cs = cos(hu), sn = sin(hu);\n"
	"  vec2 ch = vec2(k.y * cs - k.z * sn, k.y * sn + k.z * cs) * sa;\n"
	"  float y = (k.x - 0.5) * co + 0.5 + br;\n"
	"  return ypp2rgb(vec3(y, ch));\n"
	"}\n"
	"float bitAt(float v, float k) {\n"
	"  float w = 1.0;\n"
	"  for (int i = 0; i < 8; i++) { if (float(i) < k - 0.5) w *= 2.0; }\n"
	"  return mod(floor(v / w), 2.0);\n"
	"}\n"
	"float bitop(float a, float b, float op) {\n"
	"  float r = 0.0;\n"
	"  float w = 1.0;\n"
	"  for (int i = 0; i < 8; i++) {\n"
	"    float x = mod(floor(a / w), 2.0);\n"
	"    float y = mod(floor(b / w), 2.0);\n"
	"    float z = op < 0.5 ? abs(x - y) : (op < 1.5 ? x * y : max(x, y));\n"
	"    r += w * z;\n"
	"    w *= 2.0;\n"
	"  }\n"
	"  return r;\n"
	"}\n"
	"vec3 hsv2rgb(vec3 c) {\n"
	"  vec3 k = clamp(abs(fract(vec3(c.x) + vec3(0.0, 0.6666667, 0.3333333)) * 6.0 - 3.0) - 1.0, 0.0, 1.0);\n"
	"  return clamp(c.z, 0.0, 4.0) * mix(vec3(1.0), k, clamp(c.y, 0.0, 1.0));\n"
	"}\n"
	// distance from the origin to Scanner's path: a line of length sz at angle ang through c, or a 48-sided
	// circle of that width around c
	"float pathDist(vec2 c, float sz, float ang, float sh) {\n"
	"  vec2 d = vec2(cos(ang), sin(ang)), a = c - 0.5 * sz * d, ab = sz * d;\n"
	"  float dl = length(a + ab * clamp(dot(-a, ab) / max(dot(ab, ab), 0.0000001), 0.0, 1.0));\n"
	// the nearest side of the circle is the one in whose slice the point lies
	"  float sl = 6.2831853 / 48.0, r = 0.5 * sz;\n"
	"  vec2 v = -c;\n"
	"  float a1 = ang + floor((atan(v.y, v.x + step(abs(v.x) + abs(v.y), 0.0)) - ang) / sl) * sl;\n"
	"  vec2 p1 = r * vec2(cos(a1), sin(a1)), e = r * vec2(cos(a1 + sl), sin(a1 + sl)) - p1;\n"
	"  float dc = length(v - p1 - e * clamp(dot(v - p1, e) / max(dot(e, e), 0.0000001), 0.0, 1.0));\n"
	"  return mix(dl, dc, sh);\n"
	"}\n"
	// the result of a walk of n samples along the line or column, see Builder::scanned
	"vec4 scanOf(sampler2D s, vec2 q, float axis, float n) {\n"
	"  float u = (clamp(floor(mix(q.x, q.y, axis) * n + 0.5), 0.0, n) + 0.5) / (n + 1.0);\n"
	"  return texture2D(s, axis > 0.5 ? vec2(q.x, u) : vec2(u, 1.0 - q.y));\n"
	"}\n"
	// a part of the patch drawn in advance: the picture with uPad extra pixels on every side
	"uniform vec2 uPad;\n"
	"vec3 partOf(sampler2D s, vec2 q) {\n"
	"  return texture2D(s, (vec2(q.x, 1.0 - q.y) * uRes + uPad) / (uRes + 2.0 * uPad)).rgb;\n"
	"}\n"
	"vec3 prevFrameOf(sampler2D s, vec2 q) {\n"
	"  float inside = step(0.0, q.x) * step(q.x, 1.0) * step(0.0, q.y) * step(q.y, 1.0);\n"
	"  return texture2D(s, vec2(q.x, 1.0 - q.y)).rgb * inside;\n"
	"}\n";

void Graph::scan() {
	bySink.clear();
	theiaModules.clear();
	sync = NULL;
	uint64_t h = 1469598103934665603ULL;
	auto mix = [&h](uint64_t v) {
		h ^= v;
		h *= 1099511628211ULL;
	};
	engine::Engine* eng = APP->engine;
	std::vector<int64_t> mids = eng->getModuleIds();
	std::sort(mids.begin(), mids.end());
	// Only Theia modules and the cables at their jacks count for the signature: patching anything else
	// must not make the Outputs build their shaders again.
	for (int64_t id : mids) {
		engine::Module* m = eng->getModule(id);
		if (!m)
			continue;
		if (TheiaModule* t = dynamic_cast<TheiaModule*>(m)) {
			theiaModules.push_back(t);
			mix((uint64_t) id);
			// bypassing a module changes the picture, so it must trigger a rebuild
			mix(t->isBypassed() ? 0x5bd1e995ULL : 0x1b873593ULL);
			mix((uint64_t) t->variant());
		}
		if (!sync) {
			if (SyncSource* s = dynamic_cast<SyncSource*>(m))
				sync = s;
		}
	}
	mix(0xabcdefULL);
	std::vector<int64_t> cids = eng->getCableIds();
	std::sort(cids.begin(), cids.end());
	for (int64_t id : cids) {
		engine::Cable* c = eng->getCable(id);
		if (!c || !c->inputModule || !c->outputModule)
			continue;
		if (!dynamic_cast<TheiaModule*>(c->inputModule) && !dynamic_cast<TheiaModule*>(c->outputModule))
			continue;
		Source s;
		s.module = c->outputModule;
		s.outputId = c->outputId;
		bySink[std::make_pair(c->inputModule->id, c->inputId)] = s;
		mix((uint64_t) id);
		mix((uint64_t) c->inputModule->id);
		mix((uint64_t) c->inputId);
		mix((uint64_t) c->outputModule->id);
		mix((uint64_t) c->outputId);
	}
	// One-cable colour: a colour input group with only R patched, from the R of a colour output
	// group, gets G and B from the same module, as if two more cables were there.
	for (TheiaModule* t : theiaModules) {
		if (!t->oneCable || t->rgbIns.empty())
			continue;
		mix(0x0ca61eULL ^ (uint64_t) t->id);
		for (size_t g = 0; g + 2 < t->rgbIns.size(); g += 3) {
			auto r = bySink.find(std::make_pair(t->id, t->rgbIns[g]));
			if (r == bySink.end())
				continue;
			if (bySink.count(std::make_pair(t->id, t->rgbIns[g + 1])) || bySink.count(std::make_pair(t->id, t->rgbIns[g + 2])))
				continue;
			TheiaModule* src = dynamic_cast<TheiaModule*>(r->second.module);
			if (!src)
				continue;
			int srcOut = r->second.outputId;
			for (size_t k = 0; k + 2 < src->rgbOuts.size(); k += 3) {
				if (src->rgbOuts[k] != srcOut)
					continue;
				for (int c = 1; c <= 2; c++) {
					Source a;
					a.module = src;
					a.outputId = src->rgbOuts[k + c];
					bySink[std::make_pair(t->id, t->rgbIns[g + c])] = a;
				}
				break;
			}
		}
	}
	signature = h;
}

bool Builder::isConnected(TheiaModule* m, int inputId) const {
	return graph->source(m, inputId).module != NULL;
}

bool Builder::isVideo(TheiaModule* m, int inputId) const {
	Source s = graph->source(m, inputId);
	return videoSource(s) != NULL;
}

std::string Builder::tmp(const std::string& expr, const std::string& type) {
	std::string n = string::f("t%d", counter++);
	scopes.back().code += "  " + type + " " + n + " = " + expr + ";\n";
	return n;
}

std::string Builder::uni(std::function<float()> get) {
	UniformBinding u;
	u.name = string::f("u%d", counter++);
	u.get = get;
	uniformDecl += "uniform float " + u.name + ";\n";
	uniforms.push_back(u);
	return u.name;
}

std::string Builder::par(TheiaModule* m, int paramId) {
	auto key = std::make_pair(m->id, paramId);
	auto it = paramUniforms.find(key);
	if (it != paramUniforms.end())
		return it->second;
	std::string n = uni([m, paramId]() { return m->params[paramId].getValue(); });
	paramUniforms[key] = n;
	return n;
}

std::string Builder::sampler(std::function<unsigned()> get) {
	SamplerBinding s;
	s.name = string::f("s%d", counter++);
	s.get = get;
	uniformDecl += "uniform sampler2D " + s.name + ";\n";
	samplers.push_back(s);
	return s.name;
}

std::string Builder::sampler(const std::string& key, std::function<unsigned()> get) {
	auto it = namedSamplers.find(key);
	if (it != namedSamplers.end())
		return it->second;
	return namedSamplers[key] = sampler(get);
}

std::string Builder::shared(TheiaModule* m, const std::string& tag, const std::string& type, std::function<std::string()> make) {
	std::string key = string::f("%lld:", (long long) m->id) + tag;
	auto it = scopes.back().memo.find(key);
	if (it != scopes.back().memo.end())
		return it->second;
	std::string e = make();
	std::string n = tmp(e, type);
	scopes.back().memo[key] = n;
	return n;
}

std::string Builder::out(TheiaModule* m, int outputId) {
	std::string key = string::f("%lld:o%d", (long long) m->id, outputId);
	auto it = scopes.back().memo.find(key);
	if (it != scopes.back().memo.end())
		return it->second;
	auto pk = std::make_pair(m->id, outputId);
	// A cable loop: break it with black. Use the Feedback module for frame feedback.
	if (inProgress.count(pk))
		return "0.0";
	inProgress.insert(pk);
	modules.insert(m);
	cost += 1.0;
	std::string e;
	if (m->isBypassed()) {
		// A bypassed module passes its bypass-routed input straight through and is black otherwise,
		// matching what Rack does with the voltages on its ports.
		e = "0.0";
		for (const engine::Module::BypassRoute& br : m->bypassRoutes) {
			if (br.outputId == outputId) {
				e = in(m, br.inputId);
				break;
			}
		}
	}
	else {
		e = m->emit(*this, outputId);
	}
	inProgress.erase(pk);
	std::string n = tmp("(" + e + ")");
	scopes.back().memo[key] = n;
	return n;
}

std::string Builder::in(TheiaModule* m, int inputId, const std::string& dflt) {
	Source s = graph->source(m, inputId);
	if (!s.module)
		return dflt;
	if (TheiaModule* t = videoSource(s))
		return out(t, s.outputId);
	// Ordinary Rack signal: one row of the CV texture.
	int row = -1;
	for (size_t i = 0; i < cvSlots.size(); i++) {
		if (cvSlots[i].module == m && cvSlots[i].inputId == inputId) {
			row = (int) i;
			break;
		}
	}
	if (row < 0) {
		if ((int) cvSlots.size() >= CV_ROWS || inputId >= 32)
			return dflt;
		CvSlot slot;
		slot.module = m;
		slot.inputId = inputId;
		slot.wholeFrame = dynamic_cast<SyncSource*>(graph->source(m, inputId).module) != NULL;
		cvSlots.push_back(slot);
		row = (int) cvSlots.size() - 1;
	}
	return string::f("cv(%d.0, p)", row);
}

std::string Builder::func(TheiaModule* m, int inputId, int taps) {
	// kept so that the declarations can be taken back if the work moves to a texture
	size_t nUniformDecl = uniformDecl.size(), nFuncDecl = funcDecl.size(), nUniforms = uniforms.size(), nSamplers = samplers.size();
	auto params0 = paramUniforms;
	auto outputs0 = outputSamplers;
	auto named0 = namedSamplers;
	double cost0 = cost;
	cost = 0.0;
	scopes.push_back(Scope());
	std::string e = in(m, inputId);
	Scope s = scopes.back();
	scopes.pop_back();
	std::string n = string::f("f%d", counter++);
	double once = cost;
	// the colours of one picture usually come here as three calls with the same work in them
	int calls = std::find(m->rgbIns.begin(), m->rgbIns.end(), inputId) != m->rgbIns.end() ? 3 * taps : taps;
	Source src = graph->source(m, inputId);
	TheiaModule* t = videoSource(src);
	if (host && t && calls > 1 && once > 3.5 && calls * once > PASS_COST && prevStack.empty()) {
		std::string x = host->request(*this, t, src.outputId);
		if (!x.empty()) {
			uniformDecl.resize(nUniformDecl);
			funcDecl.resize(nFuncDecl);
			uniforms.resize(nUniforms);
			samplers.resize(nSamplers);
			paramUniforms = params0;
			outputSamplers = outputs0;
			namedSamplers = named0;
			// ask again now, so that the texture is declared after the clean-up
			x = host->request(*this, t, src.outputId);
			funcDecl += "float " + n + "(vec2 p) { return " + x + "; }\n";
			cost = cost0 + 0.5 * taps;
			return n;
		}
	}
	cost = cost0 + once * taps;
	funcDecl += "float " + n + "(vec2 p) {\n" + s.code + "  return " + e + ";\n}\n";
	return n;
}

std::string Builder::fragment(const std::string& r, const std::string& g, const std::string& b) {
	std::string s = PRELUDE;
	s += uniformDecl;
	s += funcDecl;
	s += "void main() {\n  vec2 p = vec2(vUv.x, 1.0 - vUv.y);\n";
	s += scopes.front().code;
	s += "  gl_FragColor = vec4(clamp(vec3(" + r + ", " + g + ", " + b + "), 0.0, 1.0), 1.0);\n}\n";
	return s;
}

std::string Builder::passFragment(const std::vector<std::string>& exprs) {
	std::string s = PRELUDE;
	s += uniformDecl;
	s += funcDecl;
	s += "void main() {\n  vec2 p = (vUv * (uRes + 2.0 * uPad) - uPad) / uRes;\n  p.y = 1.0 - p.y;\n";
	s += scopes.front().code;
	s += "  gl_FragColor = vec4(";
	for (int i = 0; i < 3; i++)
		s += (i < (int) exprs.size() ? exprs[i] : std::string("0.0")) + ", ";
	s += "1.0);\n}\n";
	return s;
}

std::string Builder::scanned(TheiaModule* m, int slot, const std::function<std::string(Builder&)>& make, const std::function<float()>& axis) {
	if (host) {
		std::string x = host->requestScan(*this, m, slot, make, axis);
		if (!x.empty()) {
			cost += 1.0;
			return "scanOf(" + x + ", p, " + uni(axis) + string::f(", %d.0)", scanSteps);
		}
	}
	return make(*this);
}

std::string Builder::scanFragment(const std::string& expr, const std::string& axis) {
	std::string s = PRELUDE;
	s += uniformDecl;
	s += funcDecl;
	// texel k along the scan stands for every pixel that has k samples behind it
	s += string::f("void main() {\n  float n = %d.0;\n", scanSteps);
	s += "  vec2 p = " + axis + " > 0.5 ? vec2(vUv.x, floor(vUv.y * (n + 1.0)) / n) : vec2(floor(vUv.x * (n + 1.0)) / n, 1.0 - vUv.y);\n";
	s += scopes.front().code;
	s += "  gl_FragColor = " + expr + ";\n}\n";
	return s;
}

std::string Builder::bufferFragment(const std::string& rgb, const std::string& alpha) {
	std::string s = PRELUDE;
	s += uniformDecl;
	s += funcDecl;
	s += "void main() {\n  vec2 p = vec2(vUv.x, 1.0 - vUv.y);\n";
	s += scopes.front().code;
	s += "  gl_FragColor = vec4(clamp(" + rgb + ", 0.0, 1.0), clamp(" + alpha + ", 0.0, 1.0));\n}\n";
	return s;
}

std::string Builder::probeFragment(const std::vector<std::string>& exprs) {
	std::string s = PRELUDE;
	s += uniformDecl;
	s += funcDecl;
	s += "uniform float uProbeN;\n";
	s += "void main() {\n  float pt = 1.0 - vUv.y;\n  vec2 p = vec2(pt, pt);\n";
	s += scopes.front().code;
	s += "  float k = floor(vUv.x * uProbeN);\n  float v = 0.0;\n";
	for (size_t i = 0; i < exprs.size(); i++)
		s += string::f("  %sif (k < %d.5) v = ", i ? "else " : "", (int) i) + exprs[i] + ";\n";
	// 16-bit fixed point over -1..3 in two 8-bit channels
	s += "  float x = clamp((v + 1.0) * 0.25, 0.0, 1.0) * 255.0;\n";
	s += "  gl_FragColor = vec4(floor(x) / 255.0, fract(x), 0.0, 1.0);\n}\n";
	return s;
}

} // namespace theia

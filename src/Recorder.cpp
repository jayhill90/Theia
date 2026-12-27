#include "Recorder.hpp"
#include <cstdio>
#include <ctime>
#if !defined ARCH_WIN
#include <signal.h>
#endif

namespace theia {

static std::string quote(const std::string& s) {
	return "\"" + s + "\"";
}

static FILE* openPipe(const std::string& cmd) {
#if defined ARCH_WIN
	// cmd.exe strips the outer pair of quotes
	return _popen(("\"" + cmd + "\"").c_str(), "wb");
#else
	return popen(cmd.c_str(), "w");
#endif
}

static int closePipe(FILE* f) {
#if defined ARCH_WIN
	return _pclose(f);
#else
	return pclose(f);
#endif
}

static int runCommand(const std::string& cmd) {
#if defined ARCH_WIN
	return std::system(("\"" + cmd + "\"").c_str());
#else
	return std::system(cmd.c_str());
#endif
}

std::string Recorder::findFfmpeg(const std::string& custom) {
	if (!custom.empty() && system::exists(custom))
		return custom;
#if defined ARCH_WIN
	static const char* candidates[] = {"C:\\ffmpeg\\bin\\ffmpeg.exe", "C:\\Program Files\\ffmpeg\\bin\\ffmpeg.exe"};
	const char* exe = "ffmpeg.exe";
	const char sep = ';';
#else
	static const char* candidates[] = {"/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg", "/opt/local/bin/ffmpeg", "/usr/bin/ffmpeg", "/snap/bin/ffmpeg"};
	const char* exe = "ffmpeg";
	const char sep = ':';
#endif
	for (const char* c : candidates) {
		if (system::exists(c))
			return c;
	}
	const char* pathEnv = std::getenv("PATH");
	if (pathEnv) {
		for (const std::string& dir : string::split(pathEnv, std::string(1, sep))) {
			std::string p = system::join(dir, exe);
			if (system::exists(p))
				return p;
		}
	}
	return "";
}

std::string Recorder::defaultDir() {
#if defined ARCH_WIN
	const char* home = std::getenv("USERPROFILE");
	const char* sub = "Videos";
#elif defined ARCH_MAC
	const char* home = std::getenv("HOME");
	const char* sub = "Movies";
#else
	const char* home = std::getenv("HOME");
	const char* sub = "Videos";
#endif
	if (home && system::isDirectory(system::join(home, sub)))
		return system::join(home, sub, "Theia");
	return asset::user("Theia");
}

void Recorder::setMessage(const std::string& s) {
	std::lock_guard<std::mutex> lock(mx);
	message = s;
}

std::string Recorder::getMessage() {
	std::lock_guard<std::mutex> lock(mx);
	return message;
}

/** Options for an H.264 encoder on the graphics card that works with this ffmpeg at this size, or "".
Tried once per size with a few black frames, because ffmpeg lists encoders the computer may not have. */
static std::string gpuEncoder(const std::string& ffmpeg, int w, int h, double fps) {
	static std::map<std::string, std::string> cache;
	std::string key = ffmpeg + string::f("|%dx%d", w, h);
	auto it = cache.find(key);
	if (it == cache.end()) {
#if defined ARCH_MAC
		static const char* names[] = {"h264_videotoolbox"};
#elif defined ARCH_WIN
		static const char* names[] = {"h264_nvenc", "h264_amf", "h264_qsv"};
#else
		static const char* names[] = {"h264_nvenc", "h264_qsv"};
#endif
		std::string found;
		for (const char* n : names) {
			std::string pix = (std::string(n) == "h264_qsv") ? "nv12" : "yuv420p";
			std::string opts = std::string("-c:v ") + n + " -pix_fmt " + pix;
			std::string cmd = quote(ffmpeg) + string::f(" -nostdin -loglevel quiet -f lavfi -i color=black:s=%dx%d:r=30 -frames:v 5 ", w, h) + opts + " -b:v 20M -f null -";
			if (runCommand(cmd) == 0) {
				found = opts;
				break;
			}
		}
		it = cache.insert(std::make_pair(key, found)).first;
	}
	if (it->second.empty())
		return "";
	// generous bit rate: these encoders are less efficient than x264 and the patterns are full of hard edges
	int mbit = clamp((int) std::round(0.25 * w * h * fps / 1e6), 12, 160);
	return it->second + string::f(" -b:v %dM", mbit);
}

bool Recorder::hasRoom() {
	std::lock_guard<std::mutex> lock(mx);
	return q.size() + 1 < maxQueue;
}

bool Recorder::start(const std::string& ffmpegPath, const std::string& dir, int codec_, int w, int h, double fps, float sampleRate_, AudioRing* ring_, std::atomic<bool>* audioOn_, bool yuv) {
	if (state.load() != IDLE) {
		setMessage("still finishing the last recording");
		return false;
	}
	if (th.joinable())
		th.join();
	if (ffmpegPath.empty()) {
		setMessage("ffmpeg not found (menu: locate ffmpeg)");
		return false;
	}
	system::createDirectories(dir);
	if (!system::isDirectory(dir)) {
		setMessage("cannot create recordings folder");
		return false;
	}
	char stamp[64];
	std::time_t now = std::time(NULL);
	std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", std::localtime(&now));
	codec = codec_;
	ffmpeg = ffmpegPath;
	sampleRate = sampleRate_;
	ring = ring_;
	audioOn = audioOn_;
	const char* ext = (codec == PRORES) ? ".mov" : ".mp4";
	std::string base = system::join(dir, std::string("Theia-") + stamp);
	outPath = base + ext;
	tmpVideo = base + ".video" + ext;
	tmpAudio = base + ".audio.f32";

	// The picture is on a computer screen, so it is stored the way HD video is (BT.709) and labelled as such:
	// players then show the colours as Rack does.
	const std::string tags = " -colorspace bt709 -color_primaries bt709 -color_trc bt709 -color_range tv";
	std::string enc = (codec == PRORES)
		? "-c:v prores_ks -profile:v 3 -pix_fmt yuv422p10le"
		: "-c:v libx264 -preset veryfast -crf 15 -pix_fmt yuv420p";
	savedNote = "";
	if (codec == H264_GPU) {
		std::string gpu = gpuEncoder(ffmpeg, w, h, fps);
		if (gpu.empty())
			savedNote = " (no GPU encoder found, used the processor)";
		else
			enc = gpu;
	}
	frameBytes = yuv ? (size_t) w * h * 3 / 2 : (size_t) w * h * 4;
	// at most about 256 MB of waiting frames
	maxQueue = clamp((int) (((size_t) 256 << 20) / frameBytes), 6, 24);
	std::string in = string::f(" -y -loglevel error -f rawvideo -pix_fmt %s -s %dx%d -r %d/1000", yuv ? "yuv420p" : "bgra", w, h, (int) std::round(fps * 1000.0));
	if (yuv)
		in += tags;
	else
		enc = "-vf scale=out_color_matrix=bt709:out_range=tv,setparams=colorspace=bt709:color_primaries=bt709:color_trc=bt709:range=tv " + enc;
	std::string cmd = quote(ffmpeg) + in + " -i - " + enc + tags + " " + quote(tmpVideo);

#if !defined ARCH_WIN
	// A dying ffmpeg must not take Rack down with SIGPIPE.
	signal(SIGPIPE, SIG_IGN);
#endif
	pipe = openPipe(cmd);
	if (!pipe) {
		setMessage("could not start ffmpeg");
		return false;
	}
	audioFile = std::fopen(tmpAudio.c_str(), "wb");
	audioFrames = 0;
	framesWritten = 0;
	dropped = 0;
	stopping = false;
	failed = false;
	q.clear();
	spare.clear();
	ring->clear();
	state = RECORDING;
	audioOn->store(true);
	setMessage("");
	th = std::thread([this]() { run(); });
	return true;
}

std::vector<uint8_t> Recorder::takeBuffer() {
	std::vector<uint8_t> b;
	{
		std::lock_guard<std::mutex> lock(mx);
		if (!spare.empty()) {
			b = std::move(spare.back());
			spare.pop_back();
		}
	}
	b.resize(frameBytes);
	return b;
}

void Recorder::giveBack(std::vector<uint8_t>&& frame) {
	std::lock_guard<std::mutex> lock(mx);
	if (spare.size() < maxQueue + 2)
		spare.push_back(std::move(frame));
}

void Recorder::pushFrame(std::vector<uint8_t>&& frame, int repeat) {
	if (state.load() != RECORDING || frame.size() != frameBytes)
		return;
	{
		std::lock_guard<std::mutex> lock(mx);
		if (q.size() >= maxQueue) {
			// Encoder can't keep up: fold this frame into the previous one to hold A/V sync.
			q.back().repeat += repeat;
			dropped += repeat;
			spare.push_back(std::move(frame));
		}
		else {
			q.push_back(Item());
			q.back().repeat = repeat;
			q.back().data = std::move(frame);
		}
	}
	cv.notify_one();
}

void Recorder::drainAudio() {
	if (!audioFile || !ring)
		return;
	float buf[512];
	for (;;) {
		size_t n = std::min(ring->size(), (size_t) 256);
		if (n == 0)
			break;
		for (size_t i = 0; i < n; i++) {
			dsp::Frame<2> f = ring->shift();
			buf[i * 2] = f.samples[0];
			buf[i * 2 + 1] = f.samples[1];
		}
		std::fwrite(buf, sizeof(float) * 2, n, audioFile);
		audioFrames += n;
	}
}

void Recorder::run() {
	bool failed = false;
	for (;;) {
		Item item;
		bool have = false;
		bool done = false;
		{
			std::unique_lock<std::mutex> lock(mx);
			if (q.empty() && !stopping)
				cv.wait_for(lock, std::chrono::milliseconds(5));
			if (!q.empty()) {
				item = std::move(q.front());
				q.pop_front();
				have = true;
			}
			else if (stopping) {
				done = true;
			}
		}
		drainAudio();
		if (have && !failed) {
			for (int i = 0; i < item.repeat; i++) {
				if (std::fwrite(item.data.data(), 1, item.data.size(), pipe) != item.data.size()) {
					failed = true;
					this->failed = true;
					setMessage("ffmpeg stopped unexpectedly");
					break;
				}
				framesWritten++;
			}
		}
		if (have) {
			// its memory goes back for a later frame
			std::lock_guard<std::mutex> lock(mx);
			if (spare.size() < maxQueue + 2)
				spare.push_back(std::move(item.data));
		}
		if (done)
			break;
	}
	state = FINALIZING;
	if (audioOn)
		audioOn->store(false);
	drainAudio();
	closePipe(pipe);
	pipe = NULL;
	if (audioFile) {
		std::fclose(audioFile);
		audioFile = NULL;
	}
	if (!failed) {
		bool ok = false;
		if (audioFrames > 0) {
			std::string acodec = (codec == PRORES) ? "-c:a pcm_s24le" : "-c:a aac -b:a 320k";
			std::string cmd = quote(ffmpeg) + " -y -loglevel error -i " + quote(tmpVideo) + string::f(" -f f32le -ar %d -ac 2 -i ", (int) std::round(sampleRate)) + quote(tmpAudio) + " -c:v copy " + acodec + " -shortest " + quote(outPath);
			ok = (runCommand(cmd) == 0) && system::exists(outPath);
		}
		if (ok) {
			system::remove(tmpVideo);
		}
		else {
			// No audio, or mux failed: keep the picture.
			system::rename(tmpVideo, outPath);
		}
		system::remove(tmpAudio);
		setMessage("saved " + system::getFilename(outPath) + savedNote);
	}
	state = IDLE;
}

void Recorder::stop() {
	if (state.load() != RECORDING)
		return;
	{
		std::lock_guard<std::mutex> lock(mx);
		stopping = true;
	}
	cv.notify_one();
}

Recorder::~Recorder() {
	stop();
	if (th.joinable())
		th.join();
}

} // namespace theia

#pragma once
#include "Theia.hpp"
#include <cstdio>
#include <memory>
#include <thread>

namespace theia {

/** An audio file decoded into memory (16-bit stereo) by an ffmpeg child process.
Decoding runs in the background and what has arrived can be played at once, so long files start without a wait.
The audio thread only reads frames below `count()`, which never move once published. */
struct AudioClip {
	static const int CHUNK = 65536;       // frames per block of memory
	static const int MAX_MINUTES = 90;    // about 12 MB a minute

	int rate = 48000;
	std::atomic<bool> failed{false};
	std::atomic<bool> complete{false};

	static bool isAudioPath(const std::string& path) {
		std::string ext = string::lowercase(system::getExtension(path));
		static const char* exts[] = {".wav", ".aif", ".aiff", ".aifc", ".flac", ".mp3", ".m4a", ".aac", ".ogg", ".oga", ".opus", ".wma", ".caf"};
		for (const char* e : exts) {
			if (ext == e)
				return true;
		}
		return false;
	}

	AudioClip(const std::string& ffmpeg, const std::string& path, int rate_) : rate(rate_) {
		maxFrames = (int64_t) MAX_MINUTES * 60 * rate;
		chunks.resize((size_t) (maxFrames / CHUNK + 1));
		// pan and not -ac 2, which plays mono files 3 dB too quiet
		std::string cmd = "\"" + ffmpeg + "\" -nostdin -loglevel quiet -i \"" + path + "\" -vn -af \"pan=stereo|FL<FL+0.707*FC+0.707*BL+0.707*SL|FR<FR+0.707*FC+0.707*BR+0.707*SR\" " + string::f("-ar %d", rate) + " -f s16le -acodec pcm_s16le -";
#if defined ARCH_WIN
		cmd = "\"" + cmd + "\"";
#endif
		th = std::thread([this, cmd]() { run(cmd); });
	}

	~AudioClip() {
		stopping = true;
		if (th.joinable())
			th.join();
	}

	/** Frames that can be played so far. */
	int64_t count() const {
		return frames.load(std::memory_order_acquire);
	}

	/** One sample, -1..1. `i` must be below count(). */
	float at(int64_t i, int ch) const {
		return chunks[(size_t) (i / CHUNK)][(size_t) (i % CHUNK) * 2 + ch] * (1.f / 32768.f);
	}

private:
	std::vector<std::unique_ptr<int16_t[]>> chunks;
	std::atomic<int64_t> frames{0};
	std::atomic<bool> stopping{false};
	int64_t maxFrames = 0;
	std::thread th;

	void run(const std::string& cmd) {
#if defined ARCH_WIN
		FILE* pipe = _popen(cmd.c_str(), "rb");
#else
		FILE* pipe = popen(cmd.c_str(), "r");
#endif
		if (!pipe) {
			failed = true;
			return;
		}
		int64_t n = 0;
		while (!stopping && n < maxFrames) {
			std::unique_ptr<int16_t[]>& c = chunks[(size_t) (n / CHUNK)];
			if (!c)
				c.reset(new int16_t[CHUNK * 2]);
			int64_t off = n % CHUNK;
			// small reads, so the first sound is available almost at once
			size_t want = (size_t) std::min((int64_t) 4096, (int64_t) CHUNK - off);
			size_t got = std::fread(c.get() + off * 2, 4, want, pipe);
			n += (int64_t) got;
			frames.store(n, std::memory_order_release);
			if (got < want)
				break;
		}
#if defined ARCH_WIN
		_pclose(pipe);
#else
		pclose(pipe);
#endif
		if (n == 0)
			failed = true;
		complete.store(true, std::memory_order_release);
	}
};

} // namespace theia

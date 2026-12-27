#pragma once
#include "Theia.hpp"
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <mutex>
#include <thread>

namespace theia {

/** Decodes a video file by reading PPM frames from an ffmpeg child process.
ffmpeg converts to the patch frame rate and loops forever; the pipe paces it to how fast frames are taken. */
struct VideoReader {
	struct Frame {
		int w = 0, h = 0;
		std::vector<uint8_t> rgb; // top row first
	};

	std::atomic<bool> running{false};
	std::atomic<bool> failed{false};
	/** Set when a play-once file has delivered its last frame. */
	std::atomic<bool> ended{false};
	double fps = 0.0;

	~VideoReader() {
		stop();
	}

	static bool isVideoPath(const std::string& path) {
		std::string ext = string::lowercase(system::getExtension(path));
		static const char* exts[] = {".mp4", ".mov", ".m4v", ".mkv", ".avi", ".webm", ".mpg", ".mpeg", ".gif", ".mxf", ".wmv"};
		for (const char* e : exts) {
			if (ext == e)
				return true;
		}
		return false;
	}

	void start(const std::string& ffmpeg, const std::string& path, double fps_, bool loop = true, int boxW = 1280, int boxH = 720) {
		stop();
		fps = fps_;
		failed = false;
		ended = false;
		stopping = false;
		// Fit inside the box, keep aspect. In boxes above 720p a small video is left at its own size:
		// enlarging it here would only make more data to move, and the graphics card does it anyway.
		std::string scale = (boxW <= 1280 && boxH <= 720) ? std::string("scale=1280:720")
			: string::f("scale=min(%d\\,iw):min(%d\\,ih)", boxW, boxH);
		std::string cmd = "\"" + ffmpeg + "\" -nostdin -loglevel quiet " + std::string(loop ? "-stream_loop -1 " : "") + "-i \"" + path + "\" -an -vf \""
			+ string::f("fps=%d/1000,", (int) std::round(fps * 1000.0)) + scale + ":force_original_aspect_ratio=decrease\""
			+ " -f image2pipe -vcodec ppm -";
#if defined ARCH_WIN
		cmd = "\"" + cmd + "\"";
#endif
		live = false;
		running = true;
		th = std::thread([this, cmd]() { run(cmd); });
	}

	/** Reads PPM frames from any ffmpeg command. `nowOnly` is for cameras: frames nobody took in time are dropped,
	so the newest one is always at hand and ffmpeg is never held up. `cmd` is the whole command line. */
	void launch(std::string cmd, bool nowOnly) {
		stop();
		failed = false;
		ended = false;
		stopping = false;
		live = nowOnly;
#if defined ARCH_WIN
		cmd = "\"" + cmd + "\"";
#endif
		running = true;
		th = std::thread([this, cmd]() { run(cmd); });
	}

	void stop() {
		{
			std::lock_guard<std::mutex> lock(mx);
			stopping = true;
		}
		cv.notify_all();
		if (th.joinable())
			th.join();
		q.clear();
		running = false;
	}

	/** True once a play-once file has ended and every decoded frame has been taken. */
	bool drained() {
		std::lock_guard<std::mutex> lock(mx);
		return ended.load() && q.empty();
	}

	/** Take the next decoded frame if one is ready. */
	bool pop(Frame& f) {
		std::unique_lock<std::mutex> lock(mx);
		if (q.empty())
			return false;
		f = std::move(q.front());
		q.pop_front();
		lock.unlock();
		cv.notify_all();
		return true;
	}

private:
	std::thread th;
	std::mutex mx;
	std::condition_variable cv;
	std::deque<Frame> q;
	bool stopping = false;
	bool live = false;

	/** Next whitespace-delimited integer of a PPM header, skipping comments. */
	static bool readInt(FILE* f, int& out) {
		int c = std::fgetc(f);
		for (;;) {
			while (c == ' ' || c == '\n' || c == '\r' || c == '\t')
				c = std::fgetc(f);
			if (c == '#') {
				while (c != '\n' && c != EOF)
					c = std::fgetc(f);
				continue;
			}
			break;
		}
		if (c < '0' || c > '9')
			return false;
		long v = 0;
		while (c >= '0' && c <= '9') {
			v = v * 10 + (c - '0');
			if (v > 100000)
				return false;
			c = std::fgetc(f);
		}
		// c is the single whitespace byte that ends the token
		out = (int) v;
		return true;
	}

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
		int count = 0;
		for (;;) {
			{
				std::unique_lock<std::mutex> lock(mx);
				cv.wait(lock, [this]() { return stopping || live || q.size() < 3; });
				if (stopping)
					break;
			}
			int c1 = std::fgetc(pipe), c2 = std::fgetc(pipe);
			int w = 0, h = 0, maxv = 0;
			if (c1 != 'P' || c2 != '6' || !readInt(pipe, w) || !readInt(pipe, h) || !readInt(pipe, maxv) || w <= 0 || h <= 0 || w > 8192 || h > 8192 || maxv != 255)
				break;
			Frame f;
			f.w = w;
			f.h = h;
			f.rgb.resize((size_t) w * h * 3);
			if (std::fread(f.rgb.data(), 1, f.rgb.size(), pipe) != f.rgb.size())
				break;
			count++;
			std::lock_guard<std::mutex> lock(mx);
			if (live && q.size() >= 2)
				q.pop_front();
			q.push_back(std::move(f));
		}
		if (count == 0)
			failed = true;
		else {
			std::lock_guard<std::mutex> lock(mx);
			if (!stopping)
				ended = true;
		}
#if defined ARCH_WIN
		_pclose(pipe);
#else
		pclose(pipe);
#endif
	}
};

} // namespace theia

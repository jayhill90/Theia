#pragma once
#include "Theia.hpp"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace theia {

typedef dsp::RingBuffer<dsp::Frame<2>, 1 << 16> AudioRing;

/** Pipes raw frames to an ffmpeg child process, writes audio alongside, and muxes both when stopped. */
struct Recorder {
	enum State { IDLE, RECORDING, FINALIZING };
	enum Codec { H264, PRORES, H264_GPU, NUM_CODECS };

	std::atomic<int> state{IDLE};
	std::atomic<int64_t> framesWritten{0};
	std::atomic<int> dropped{0};
	std::atomic<bool> failed{false};

	/** Find ffmpeg. `custom` wins if it exists. Returns "" if not found. */
	static std::string findFfmpeg(const std::string& custom);
	static std::string defaultDir();

	/** UI thread. Returns false and sets the message on failure. */
	bool start(const std::string& ffmpeg, const std::string& dir, int codec, int w, int h, double fps, float sampleRate, AudioRing* ring, std::atomic<bool>* audioOn);
	/** UI thread. `rgb` is w*h*3 bytes, bottom row first. `repeat` > 1 duplicates the frame to hold sync. */
	void pushFrame(const uint8_t* rgb, size_t bytes, int repeat);
	/** UI thread. True while there is space in the queue. Frame-exact recording waits for this before it renders on. */
	bool hasRoom();
	/** UI thread. Returns immediately; encoding finishes in the background. */
	void stop();
	std::string getMessage();
	~Recorder();

private:
	struct Item {
		std::vector<uint8_t> data;
		int repeat = 1;
	};
	std::thread th;
	std::mutex mx;
	std::condition_variable cv;
	std::deque<Item> q;
	bool stopping = false;
	std::string message;
	FILE* pipe = NULL;
	FILE* audioFile = NULL;
	AudioRing* ring = NULL;
	std::atomic<bool>* audioOn = NULL;
	std::string ffmpeg, tmpVideo, tmpAudio, outPath;
	int codec = H264;
	size_t maxQueue = 24;
	/** Added to the "saved" message, e.g. when the graphics-card encoder was not available. */
	std::string savedNote;
	float sampleRate = 48000.f;
	int64_t audioFrames = 0;

	void run();
	void drainAudio();
	void setMessage(const std::string& s);
};

} // namespace theia

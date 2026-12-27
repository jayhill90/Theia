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
	bool start(const std::string& ffmpeg, const std::string& dir, int codec, int w, int h, double fps, float sampleRate, AudioRing* ring, std::atomic<bool>* audioOn, bool yuv);
	/** True if frames of this size for this codec can be handed over as planar YUV 4:2:0 (BT.709, video range):
	half the data of BGRA, and ffmpeg does not have to convert it. */
	static bool wantsYuv(int codec, int w, int h) {
		return codec != PRORES && w % 8 == 0 && h % 4 == 0;
	}
	/** Bytes of one frame as start() was told to expect it. */
	size_t frameBytes = 0;
	/** UI thread. A buffer of frameBytes to fill and hand to pushFrame(); taken from the frames already written, so nothing is allocated while recording. */
	std::vector<uint8_t> takeBuffer();
	/** UI thread. A buffer from takeBuffer() that was not needed. */
	void giveBack(std::vector<uint8_t>&& frame);
	/** UI thread. One frame, top row first: BGRA, or planar YUV 4:2:0 if start() was told so. `repeat` > 1 duplicates the frame to hold sync. */
	void pushFrame(std::vector<uint8_t>&& frame, int repeat);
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
	std::vector<std::vector<uint8_t>> spare;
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

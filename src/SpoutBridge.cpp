// Spout sender bridge (Windows). Built only on Windows; see the Makefile.
// Same three functions as the Syphon bridge on macOS, so Output.cpp does not care which one it gets.
#if defined _WIN32

#include "SpoutSender.h"
#include "Spout.h"
#include <string>
#include <cstring>

extern "C" {

void* theiaShareCreate(const char* name) {
	SpoutSender* sender = new SpoutSender;
	sender->SetSenderName(name);
	return (void*) sender;
}

void theiaSharePublish(void* handle, unsigned tex, int w, int h) {
	if (!handle)
		return;
	SpoutSender* sender = (SpoutSender*) handle;
	// GL_TEXTURE_2D = 0x0DE1. The sender is created on the first call and resized when the size changes.
	// Spout flips the picture by default, which is right for an OpenGL texture (bottom row first).
	sender->SendTexture(tex, 0x0DE1, (unsigned) w, (unsigned) h);
}

void theiaShareDestroy(void* handle) {
	if (!handle)
		return;
	SpoutSender* sender = (SpoutSender*) handle;
	sender->ReleaseSender();
	delete sender;
}


// ---- receiving: pictures that other programs share (for the Receive module)

struct TheiaReceiver {
	Spout rx;
	GLuint tex = 0;
	int w = 0, h = 0;
	bool have = false;
};

static void theiaReceiverTexture(TheiaReceiver* r, int w, int h) {
	GLint prev = 0;
	glGetIntegerv(0x8069, &prev); // GL_TEXTURE_BINDING_2D
	if (r->tex)
		glDeleteTextures(1, &r->tex);
	glGenTextures(1, &r->tex);
	glBindTexture(0x0DE1, r->tex);
	glTexParameteri(0x0DE1, 0x2801, 0x2601); // min filter: linear
	glTexParameteri(0x0DE1, 0x2800, 0x2601); // mag filter: linear
	glTexParameteri(0x0DE1, 0x2802, 0x812F); // wrap s: clamp to edge
	glTexParameteri(0x0DE1, 0x2803, 0x812F); // wrap t: clamp to edge
	// GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE
	glTexImage2D(0x0DE1, 0, 0x8058, w, h, 0, 0x1908, 0x1401, NULL);
	glBindTexture(0x0DE1, (GLuint) prev);
	r->w = w;
	r->h = h;
}

int theiaReceiveList(char* out, int cap) {
	if (cap > 0)
		out[0] = 0;
	Spout s;
	int n = s.GetSenderCount();
	std::string all;
	for (int i = 0; i < n; i++) {
		char name[256] = {0};
		if (s.GetSender(i, name, 256))
			all += std::string(name) + "\n";
	}
	if (cap > 0) {
		strncpy(out, all.c_str(), (size_t) cap - 1);
		out[cap - 1] = 0;
	}
	return n;
}

void* theiaReceiveOpen(const char* name) {
	TheiaReceiver* r = new TheiaReceiver;
	if (name && name[0])
		r->rx.SetReceiverName(name);
	return (void*) r;
}

unsigned theiaReceiveFrame(void* handle, int* w, int* h, int* topFirst) {
	TheiaReceiver* r = (TheiaReceiver*) handle;
	// received without turning it over, a Spout picture has its top row first
	*topFirst = 1;
	*w = *h = 0;
	if (!r)
		return 0;
	if (!r->tex)
		theiaReceiverTexture(r, 16, 16);
	if (r->rx.ReceiveTexture(r->tex, 0x0DE1, false, 0)) {
		if (r->rx.IsUpdated()) {
			// a new sender or a new size: the texture has to match before the next frame can be taken
			theiaReceiverTexture(r, (int) r->rx.GetSenderWidth(), (int) r->rx.GetSenderHeight());
			r->have = false;
		}
		else {
			r->have = true;
		}
	}
	else {
		r->have = false;
	}
	*w = r->w;
	*h = r->h;
	return r->have ? r->tex : 0;
}

void theiaReceiveClose(void* handle) {
	TheiaReceiver* r = (TheiaReceiver*) handle;
	if (!r)
		return;
	r->rx.ReleaseReceiver();
	if (r->tex)
		glDeleteTextures(1, &r->tex);
	delete r;
}

}

#endif

// Spout sender bridge (Windows). Built only on Windows; see the Makefile.
// Same three functions as the Syphon bridge on macOS, so Output.cpp does not care which one it gets.
#if defined _WIN32

#include "SpoutSender.h"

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

}

#endif

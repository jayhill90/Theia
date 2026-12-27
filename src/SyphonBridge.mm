// Syphon server bridge (macOS). Syphon itself is compiled in from third_party/syphon.
#import <Cocoa/Cocoa.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>
// The Makefile sets SYPHON_UNIQUE_CLASS_NAME_PREFIX; this header turns it into the class names.
#import "SyphonBuildMacros.h"
#import "SyphonServer.h"
#import "SyphonClient.h"
#import "SyphonImage.h"
#import "SyphonServerDirectory.h"

extern "C" {

void* theiaShareCreate(const char* name) {
	@autoreleasepool {
		CGLContextObj ctx = CGLGetCurrentContext();
		if (!ctx)
			return NULL;
		SyphonServer* server = [[SyphonServer alloc] initWithName:[NSString stringWithUTF8String:name] context:ctx options:nil];
		return (void*) server;
	}
}

void theiaSharePublish(void* handle, unsigned tex, int w, int h) {
	if (!handle)
		return;
	@autoreleasepool {
		SyphonServer* server = (SyphonServer*) handle;
		[server publishFrameTexture:tex
		              textureTarget:GL_TEXTURE_2D
		                imageRegion:NSMakeRect(0, 0, w, h)
		          textureDimensions:NSMakeSize(w, h)
		                    flipped:NO];
	}
}

void theiaShareDestroy(void* handle) {
	if (!handle)
		return;
	@autoreleasepool {
		SyphonServer* server = (SyphonServer*) handle;
		[server stop];
		[server release];
	}
}


// ---- receiving: pictures that other programs share (for the Receive module)

struct TheiaReceiver {
	SyphonClient* client;
	NSString* want;
	GLuint tex;
	GLuint fbo[2];
	int w, h;
	bool have;
};

/** How a sender is shown in the menu and remembered in the patch: "program: name", or just the program. */
static NSString* theiaSenderLabel(NSDictionary* d) {
	NSString* app = [d objectForKey:SyphonServerDescriptionAppNameKey];
	NSString* name = [d objectForKey:SyphonServerDescriptionNameKey];
	if (app && [app length] > 0 && name && [name length] > 0)
		return [NSString stringWithFormat:@"%@: %@", app, name];
	if (app && [app length] > 0)
		return app;
	return name ? name : @"";
}

int theiaReceiveList(char* out, int cap) {
	int n = 0;
	if (cap > 0)
		out[0] = 0;
	@autoreleasepool {
		NSMutableString* all = [NSMutableString string];
		for (NSDictionary* d in [[SyphonServerDirectory sharedDirectory] servers]) {
			[all appendFormat:@"%@\n", theiaSenderLabel(d)];
			n++;
		}
		const char* c = [all UTF8String];
		if (c && cap > 0) {
			strncpy(out, c, (size_t) cap - 1);
			out[cap - 1] = 0;
		}
	}
	return n;
}

void* theiaReceiveOpen(const char* name) {
	TheiaReceiver* r = new TheiaReceiver;
	r->client = nil;
	r->want = [[NSString alloc] initWithUTF8String:(name ? name : "")];
	r->tex = 0;
	r->fbo[0] = r->fbo[1] = 0;
	r->w = r->h = 0;
	r->have = false;
	return (void*) r;
}

unsigned theiaReceiveFrame(void* handle, int* w, int* h, int* topFirst) {
	TheiaReceiver* r = (TheiaReceiver*) handle;
	// Syphon pictures are stored bottom row first, like every OpenGL picture
	*topFirst = 0;
	*w = *h = 0;
	if (!r)
		return 0;
	@autoreleasepool {
		if (r->client && ![r->client isValid]) {
			// the sender has gone
			[r->client stop];
			[r->client release];
			r->client = nil;
			r->have = false;
		}
		if (!r->client) {
			CGLContextObj ctx = CGLGetCurrentContext();
			for (NSDictionary* d in [[SyphonServerDirectory sharedDirectory] servers]) {
				if (ctx && ([r->want length] == 0 || [theiaSenderLabel(d) isEqualToString:r->want])) {
					r->client = [[SyphonClient alloc] initWithServerDescription:d context:ctx options:nil newFrameHandler:nil];
					break;
				}
			}
		}
		SyphonImage* img = r->client ? [r->client newFrameImage] : nil;
		if (img) {
			NSSize size = [img textureSize];
			int iw = (int) size.width, ih = (int) size.height;
			if (iw > 0 && ih > 0) {
				// Syphon hands over a rectangle texture. The shaders want an ordinary one, so it is copied.
				GLint prevRead = 0, prevDraw = 0, prevTex = 0;
				glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prevRead);
				glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevDraw);
				glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
				GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
				glDisable(GL_SCISSOR_TEST);
				if (!r->tex || r->w != iw || r->h != ih) {
					if (r->tex)
						glDeleteTextures(1, &r->tex);
					glGenTextures(1, &r->tex);
					glBindTexture(GL_TEXTURE_2D, r->tex);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
					glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
					glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, iw, ih, 0, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
					glBindTexture(GL_TEXTURE_2D, prevTex);
					r->w = iw;
					r->h = ih;
				}
				if (!r->fbo[0])
					glGenFramebuffers(2, r->fbo);
				glBindFramebuffer(GL_READ_FRAMEBUFFER, r->fbo[0]);
				glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_RECTANGLE_ARB, [img textureName], 0);
				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, r->fbo[1]);
				glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, r->tex, 0);
				if (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
					glBlitFramebuffer(0, 0, iw, ih, 0, 0, iw, ih, GL_COLOR_BUFFER_BIT, GL_NEAREST);
					r->have = true;
				}
				glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_RECTANGLE_ARB, 0, 0);
				glBindFramebuffer(GL_READ_FRAMEBUFFER, prevRead);
				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, prevDraw);
				if (scissor)
					glEnable(GL_SCISSOR_TEST);
			}
			[img release];
		}
	}
	*w = r->w;
	*h = r->h;
	return r->have ? r->tex : 0;
}

void theiaReceiveClose(void* handle) {
	TheiaReceiver* r = (TheiaReceiver*) handle;
	if (!r)
		return;
	@autoreleasepool {
		if (r->client) {
			[r->client stop];
			[r->client release];
		}
		[r->want release];
	}
	if (r->tex)
		glDeleteTextures(1, &r->tex);
	if (r->fbo[0])
		glDeleteFramebuffers(2, r->fbo);
	delete r;
}

}

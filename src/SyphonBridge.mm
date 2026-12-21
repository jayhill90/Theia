// Syphon server bridge (macOS). Syphon itself is compiled in from third_party/syphon.
#import <Cocoa/Cocoa.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>
// The Makefile sets SYPHON_UNIQUE_CLASS_NAME_PREFIX; this header turns it into the class names.
#import "SyphonBuildMacros.h"
#import "SyphonServer.h"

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

}

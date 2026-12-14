// Syphon server bridge (macOS). Built only when dep/Syphon.framework is present.
#import <Cocoa/Cocoa.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>
#import <Syphon/Syphon.h>

extern "C" {

void* theiaSyphonCreate(const char* name) {
	@autoreleasepool {
		CGLContextObj ctx = CGLGetCurrentContext();
		if (!ctx)
			return NULL;
		SyphonServer* server = [[SyphonServer alloc] initWithName:[NSString stringWithUTF8String:name] context:ctx options:nil];
		return (void*) server;
	}
}

void theiaSyphonPublish(void* handle, unsigned tex, int w, int h) {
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

void theiaSyphonDestroy(void* handle) {
	if (!handle)
		return;
	@autoreleasepool {
		SyphonServer* server = (SyphonServer*) handle;
		[server stop];
		[server release];
	}
}

}

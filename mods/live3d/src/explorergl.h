#pragma once

#include "library/colour.h"
#include "library/vec.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <SDL.h>

namespace OpenApoc
{
// The framework may already have a GLX or EGL context current on this thread.
struct RestoreContext
{
	SDL_Window *window = SDL_GL_GetCurrentWindow();
	SDL_GLContext context = SDL_GL_GetCurrentContext();
	EGLenum api = eglQueryAPI();
	RestoreContext();
	~RestoreContext();
};

struct ExplorerGL
{
	EGLDisplay display = EGL_NO_DISPLAY;
	EGLContext context = EGL_NO_CONTEXT;
	EGLSurface surface = EGL_NO_SURFACE;
	EGLConfig config{};
	Vec2<int> viewport{};
	GLuint frame = 0, color = 0, depth = 0, resolve = 0, resolvedColor = 0;
	GLuint transfer = 0;
	void *lent = nullptr;
	GLsizeiptr lentSize = 0;
	~ExplorerGL();
	bool open();
	bool resize(Vec2<int> size, int samples = 0);
	bool read(Colour *pixels);
	const Colour *lend(GLuint from);
	static GLuint link(const char *vertex, const char *fragment);
};
} // namespace OpenApoc

#include "game/ui/tileview/citygl.h"
#include "cityshaders.h"
#include "game/ui/tileview/cityflight.h"
#ifdef CITY_FLIGHT
#include "cityfleet.h"
#endif
#include "game/ui/tileview/explorergl.h"
#include <algorithm>
#include <iostream>
#include <unordered_map>

namespace OpenApoc
{
using namespace City3D;
RestoreContext::RestoreContext()
{
	if (context)
		SDL_GL_MakeCurrent(window, nullptr);
}
RestoreContext::~RestoreContext()
{
	if (auto current = eglGetCurrentDisplay())
		eglMakeCurrent(current, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
	eglBindAPI(api);
	if (context)
		SDL_GL_MakeCurrent(window, context);
}

namespace
{
bool attach(GLuint program, GLenum kind, const char *source)
{
	auto shader = glCreateShader(kind);
	glShaderSource(shader, 1, &source, nullptr);
	glCompileShader(shader);
	GLint compiled = 0;
	glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
	if (compiled)
		glAttachShader(program, shader);
	else
	{
		char message[2048]{};
		glGetShaderInfoLog(shader, sizeof(message), nullptr, message);
		std::cerr << "City shader: " << message << '\n';
	}
	glDeleteShader(shader);
	return compiled;
}

template <typename T> void buffer(GLenum target, const std::vector<T> &data)
{
	GLuint name;
	glGenBuffers(1, &name);
	glBindBuffer(target, name);
	glBufferData(target, data.size() * sizeof(T), data.data(), GL_STATIC_DRAW);
}

void attributes(GLenum type, int stride)
{
	for (int i = 0; i < 2; i++)
	{
		glEnableVertexAttribArray(i);
		glVertexAttribPointer(i, 4, type, GL_FALSE, stride,
		                      reinterpret_cast<void *>(i * stride / 2));
	}
}
} // namespace

GLuint ExplorerGL::link(const char *vertex, const char *fragment)
{
	auto program = glCreateProgram();
	if (!attach(program, GL_VERTEX_SHADER, vertex) ||
	    !attach(program, GL_FRAGMENT_SHADER, fragment))
		return 0;
	glLinkProgram(program);
	GLint linked = 0;
	glGetProgramiv(program, GL_LINK_STATUS, &linked);
	return linked ? program : 0;
}

ExplorerGL::~ExplorerGL()
{
	// All GL objects are private to this context. The display may be shared.
	if (surface)
		eglDestroySurface(display, surface);
	if (context)
		eglDestroyContext(display, context);
}

bool ExplorerGL::open()
{
	if (!eglBindAPI(EGL_OPENGL_ES_API))
		return false;
	if (!context)
	{
		display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
		const EGLint format[] = {EGL_SURFACE_TYPE,
		                         EGL_PBUFFER_BIT,
		                         EGL_RENDERABLE_TYPE,
		                         EGL_OPENGL_ES3_BIT,
		                         EGL_RED_SIZE,
		                         8,
		                         EGL_GREEN_SIZE,
		                         8,
		                         EGL_BLUE_SIZE,
		                         8,
		                         EGL_ALPHA_SIZE,
		                         8,
		                         EGL_DEPTH_SIZE,
		                         24,
		                         EGL_NONE};
		EGLint n = 0;
		if (!display || !eglInitialize(display, nullptr, nullptr) ||
		    !eglChooseConfig(display, format, &config, 1, &n) || !n)
			return false;
		const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
		context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
		if (!context)
			return false;
		const EGLint dims[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
		surface = eglCreatePbufferSurface(display, config, dims);
	}
	return surface && eglMakeCurrent(display, surface, surface, context);
}

bool ExplorerGL::resize(Vec2<int> size, int samples)
{
	if (size == viewport)
		return true;
	if (!frame)
	{
		glGenFramebuffers(1, &frame);
		glGenRenderbuffers(1, &color);
		glGenRenderbuffers(1, &depth);
		if (samples)
		{
			glGenFramebuffers(1, &resolve);
			glGenRenderbuffers(1, &resolvedColor);
		}
	}
	if (samples)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, resolve);
		glBindRenderbuffer(GL_RENDERBUFFER, resolvedColor);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, size.x, size.y);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
		                          resolvedColor);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			return false;
	}
	glBindFramebuffer(GL_FRAMEBUFFER, frame);
	glBindRenderbuffer(GL_RENDERBUFFER, color);
	glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, size.x, size.y);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
	glBindRenderbuffer(GL_RENDERBUFFER, depth);
	glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH24_STENCIL8, size.x, size.y);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		return false;
	viewport = size;
	return true;
}

bool ExplorerGL::read(Colour *pixels)
{
	auto size = viewport;
	if (resolve)
	{
		glDisable(GL_SCISSOR_TEST);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolve);
		glBlitFramebuffer(0, 0, size.x, size.y, 0, 0, size.x, size.y, GL_COLOR_BUFFER_BIT,
		                  GL_NEAREST);
		glBindFramebuffer(GL_READ_FRAMEBUFFER, resolve);
	}
	glReadPixels(0, 0, size.x, size.y, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	if (resolve)
		glBindFramebuffer(GL_FRAMEBUFFER, frame);
	for (int y = 0; y < size.y / 2; y++)
		std::swap_ranges(pixels + y * size.x, pixels + (y + 1) * size.x,
		                 pixels + (size.y - 1 - y) * size.x);
	return glGetError() == GL_NO_ERROR;
}

struct CityGL::State : ExplorerGL
{
	GLuint program = 0, detail = 0;
	GLuint fast = 0, fleet = 0, craft = 0, effects = 0, trails = 0;
	std::vector<Colour> colours;
	int swatchShift = -1;
	struct Batch
	{
		Point center;
		double radius;
		int first, count;
		double low = 0, high = 160;
	};
	std::vector<Batch> chunks, instances;
	GLint uniform(const char *name) const { return glGetUniformLocation(program, name); }

	void geometry(const CityMesh &mesh)
	{
		// Match the JS order as well as the geometry: coplanar faces use GL_LESS.
		std::array<std::vector<const CityMesh::Face *>, 400> groups;
		for (auto &f : mesh.faces)
			groups[f.cell.y / 5 * 20 + f.cell.x / 5].push_back(&f);
		using RectVertex = std::array<uint16_t, 8>;
		std::vector<RectVertex> vertices;
		std::vector<GLuint> indices;
		vertices.reserve(mesh.faces.size() * 4);
		indices.reserve(mesh.faces.size() * 6);
		for (int i = 0; i < 400; i++)
		{
			chunks.push_back({{i % 20 * 160 + 80, i / 20 * 160 + 80, 0},
			                  114,
			                  int(indices.size()),
			                  int(groups[i].size() * 6)});
			for (auto face : groups[i])
			{
				auto &f = *face;
				GLuint base = vertices.size(), a = base + 1, b = base + 2;
				if (f.direction == 1 || f.direction == 2)
					std::swap(a, b);
				indices.insert(indices.end(), {base, a, b, b, a, base + 3});
				vertices.insert(
				    vertices.end(), 4,
				    RectVertex{uint16_t(f.cell.x), uint16_t(f.cell.y), uint16_t(f.cell.z + f.layer),
				               uint16_t(f.direction + 8 * f.plane), uint16_t(f.u + 32 * f.v),
				               uint16_t(f.width + 64 * f.height), uint16_t(f.tile),
				               uint16_t(f.rear)});
			}
		}
		buffer(GL_ARRAY_BUFFER, vertices);
		buffer(GL_ELEMENT_ARRAY_BUFFER, indices);
		attributes(GL_UNSIGNED_SHORT, sizeof(RectVertex));
		glGenVertexArrays(1, &detail);
		glBindVertexArray(detail);
		using Vertex = std::array<float, 8>;
		const auto &items = mesh.scene.instances;
		// MPD3 uses the viewer's model texture. Each vertex carries only a placement
		// ID. Keep absolute vertex offsets so culling never changes the pose lookup.
		bool shared = !mesh.scene.swatches.empty() && uniform("sharedShapes") >= 0;
		std::vector<Vertex> data(shared ? items.size() : 0);
		std::unordered_map<const Model *, int> starts;
		std::vector<uint16_t> ids;
		size_t count = 0;
		for (auto &item : items)
			count += item.model->quads.size() * 6;
		if (shared)
			ids.reserve(count);
		else
			data.reserve(count);
		for (auto &item : items)
		{
			int first = shared ? ids.size() : data.size();
			int n = item.model->quads.size() * 6;
			double low = INFINITY, high = -INFINITY;
			for (auto &q : item.model->quads)
				for (auto p : q.points)
				{
					low = std::min(low, p.z);
					high = std::max(high, p.z);
				}
			instances.push_back(
			    {item.center, item.radius, first, n, item.center.z + low, item.center.z + high});
			if (shared)
			{
				auto id = instances.size() - 1;
				auto [it, inserted] = starts.emplace(item.model.get(), data.size());
				Vec3<float> p = item.center;
				data[id] = {p.x, p.y, p.z, float(item.rotation), float(it->second - first)};
				ids.insert(ids.end(), n, id);
				if (!inserted)
					continue;
			}
			for (auto &q : item.model->quads)
				for (int j : {0, 1, 2, 0, 2, 3})
				{
					Vec3<float> p = shared ? q.points[j] : item.world(q.points[j]);
					data.push_back({p.x, p.y, p.z, q.light, q.uv[j].x, q.uv[j].y,
					                float(q.index >= 0),
					                float(q.receiver ? q.receiver : item.model->receiveShadows)});
				}
		}
		if (shared)
		{
			buffer(GL_ARRAY_BUFFER, ids);
			glEnableVertexAttribArray(0);
			glVertexAttribPointer(0, 1, GL_UNSIGNED_SHORT, GL_FALSE, 0, nullptr);
			GLuint models;
			glGenTextures(1, &models);
			glActiveTexture(GL_TEXTURE4);
			glBindTexture(GL_TEXTURE_2D, models);
			int rows = (data.size() + 1023) / 1024;
			data.resize(rows * 1024);
			glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA32F, 2048, rows);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 2048, rows, GL_RGBA, GL_FLOAT, data.data());
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glUniform1i(uniform("models"), 4);
			glUniform1i(uniform("sharedShapes"), 1);
		}
		else
		{
			buffer(GL_ARRAY_BUFFER, data);
			attributes(GL_FLOAT, sizeof(Vertex));
		}
		glBindVertexArray(0);
	}

	void draw(const CityCamera *camera = nullptr, bool reference = false,
	          const FlightView *flight = nullptr, double visibility = 0)
	{
		double yaw = camera ? camera->yaw * pi / 180 : 0;
		double pitch = camera ? camera->pitch * pi / 180 : 0;
		double a = cos(yaw), b = sin(yaw), t = sin(pitch), c = sqrt(2. / 3) * cos(pitch);
		auto visible = [&](const Batch &batch)
		{
			if (!camera)
				return true;
			auto d = batch.center - camera->center;
			if (flight)
			{
				double r = batch.radius, range = visibility + r;
				if (d.x * d.x + d.y * d.y > range * range)
					return false;
				double mid = ((batch.low + batch.high) * .5 - camera->center.z) * sqrt(2. / 3);
				double half = (batch.high - batch.low) * .5 * sqrt(2. / 3);
				double depth = d.x * a + d.y * b, ct = cos(pitch);
				double far = (r - depth) * ct - mid * t + half * std::abs(t);
				return far > 0 &&
				       std::abs(d.x * b - d.y * a) <=
				           r + far * flight->window.x / (2 * camera->scale) &&
				       std::abs(mid * ct - depth * t) <=
				           r * std::abs(t) + half * ct +
				               far * flight->window.y / (2 * camera->scale);
			}
			return std::abs(d.x * b - d.y * a) <= viewport.x / (2 * camera->scale) + batch.radius &&
			       std::abs((d.x * a + d.y * b) * t - (80 - camera->center.z) * c) <=
			           viewport.y / (2 * camera->scale) + batch.radius * t + 80 * c;
		};
		for (bool custom : {false, true})
		{
			if (custom && reference)
				break;
			glBindVertexArray(custom ? detail : 0);
			glUniform1i(uniform("detail"), custom);
			if (!custom && camera)
				glEnable(GL_CULL_FACE);
			else
				glDisable(GL_CULL_FACE);
			int first = -1, end = 0;
			auto flush = [&]()
			{
				if (first < 0)
					return;
				if (custom)
					glDrawArrays(GL_TRIANGLES, first, end - first);
				else
					glDrawElements(GL_TRIANGLES, end - first, GL_UNSIGNED_INT,
					               reinterpret_cast<void *>(first * sizeof(GLuint)));
				first = -1;
			};
			for (auto &batch : custom ? instances : chunks)
			{
				if (!visible(batch))
					flush();
				else
				{
					if (first < 0)
						first = batch.first;
					end = batch.first + batch.count;
				}
			}
			flush();
		}
	}

#ifdef CITY_FLIGHT
	bool prepareFleet(bool shared)
	{
		fast = link(cityVertex, movingFragment);
		fleet = link(fleetVertex, fleetFragment);
		if (!fast || !fleet)
			return false;
		glUseProgram(fast);
		glUniform3f(glGetUniformLocation(fast, "toSun"), -1, .5, 1);
		glUniform1f(glGetUniformLocation(fast, "evening"), -1);
		glUniform1i(glGetUniformLocation(fast, "sunDepth"), 2);
		glUniform1i(glGetUniformLocation(fast, "models"), 4);
		glUniform1i(glGetUniformLocation(fast, "sharedShapes"), shared);
		glUseProgram(program);
		glGenVertexArrays(1, &craft);
		glBindVertexArray(craft);
		GLuint buffers[2];
		glGenBuffers(2, buffers);
		glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
		glBufferData(GL_ARRAY_BUFFER, sizeof(vertices) - 1, vertices, GL_STATIC_DRAW);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices) - 1, indices, GL_STATIC_DRAW);
		for (int i = 0; i < 2; i++)
		{
			glEnableVertexAttribArray(i);
			glVertexAttribPointer(i, 4 - i, GL_FLOAT, GL_FALSE, 28,
			                      reinterpret_cast<void *>(i * 16));
		}
		glGenVertexArrays(1, &effects);
		glBindVertexArray(effects);
		glGenBuffers(1, &trails);
		glBindBuffer(GL_ARRAY_BUFFER, trails);
		attributes(GL_FLOAT, 32);
		glBindVertexArray(0);
		return true;
	}

	void patrol(const FlightView &view, bool dusk, int tileModel = -1)
	{
		auto loc = [&](const char *name) { return glGetUniformLocation(fleet, name); };
		glDisable(GL_CULL_FACE);
		glUseProgram(fleet);
		glBindVertexArray(craft);
		const auto &cam = view.camera;
		double yaw = cam.yaw * pi / 180, pitch = cam.pitch * pi / 180;
		glUniform1i(loc("flight"), tileModel < 0);
		glUniform1i(loc("studio"), view.model >= 0);
		glUniform1i(loc("dusk"), dusk && view.model < 0);
		glUniform1f(loc("time"), view.ticks / 144.);
		glUniform3f(loc("center"), cam.center.x, cam.center.y, cam.center.z);
		glUniform4f(loc("angle"), cos(yaw), sin(yaw), sin(pitch),
		            cos(pitch) * (tileModel < 0 ? 1 : sqrt(2. / 3)));
		glUniform2f(loc("scale"), 2 * cam.scale / view.window.x, 2 * cam.scale / view.window.y);
		int selected = tileModel >= 0 ? tileModel : view.model;
		for (int i = 0; i < 4; i++)
		{
			if (selected >= 0 ? i != selected : i == view.rider)
				continue;
			auto [p, a, roll, t] = view.actors[i];
			a += pi / 2;
			if (view.model >= 0)
			{
				p = {0, 0, 0};
				a = roll = t = 0;
			}
			double u = cos(a), v = sin(a), c = cos(roll), s = sin(roll), b = cos(t), h = sin(t);
			float pose[] = {float(u * c - v * s * h),
			                float(v * c + u * s * h),
			                float(-s * b),
			                float(-v * b),
			                float(u * b),
			                float(h),
			                float(u * s + v * c * h),
			                float(v * s - u * c * h),
			                float(c * b)};
			glUniform3f(loc("origin"), p.x, p.y, p.z);
			glUniformMatrix3fv(loc("pose"), 1, GL_FALSE, pose);
			auto [first, count, offset, compact] = models[i];
			if (view.compact && view.model < 0)
				glDrawElements(GL_TRIANGLES, compact, GL_UNSIGNED_INT,
				               reinterpret_cast<void *>(offset * sizeof(GLuint)));
			else
				glDrawArrays(GL_TRIANGLES, first, count);
		}
		glUseProgram(program);
		if (view.model >= 0 || view.pulses.empty())
			return;
		std::vector<std::array<float, 8>> data;
		for (auto &pulse : view.pulses)
		{
			double t = 1 - (pulse.end - view.ticks) / 72.;
			if (pulse.source == view.rider && t < .2)
				continue;
			bool scout = pulse.source == 3;
			auto point = [&](double u, double z)
			{
				auto p = pulse.from + (pulse.to - pulse.from) * u;
				data.push_back({float(p.x), float(p.y), float(p.z + z), scout ? 1.f : .32f,
				                scout ? .22f : 1.f, scout ? .54f : 1.f, 0, 0});
			};
			point(t, -.45);
			point(t, .45);
			point(std::max(.1, t - .1), 0);
		}
		glBindVertexArray(effects);
		glBindBuffer(GL_ARRAY_BUFFER, trails);
		glBufferData(GL_ARRAY_BUFFER, data.size() * 32, data.data(), GL_STREAM_DRAW);
		glUniform1i(uniform("traffic"), 1);
		glDrawArrays(GL_TRIANGLES, 0, data.size());
		glUniform1i(uniform("traffic"), 0);
	}
#endif

	bool init(const CityMesh &mesh)
	{
		program = link(cityVertex, cityFragment);
		if (!program)
			return false;
		glUseProgram(program);
		glEnable(GL_DEPTH_TEST);
		glFrontFace(GL_CW);
		geometry(mesh);
		GLuint textures[4];
		glGenTextures(4, textures);
		for (int unit : {0, 1, 3, 2})
		{
			if (unit == 3 && mesh.scene.referenceShade.empty())
				continue;
			glActiveTexture(GL_TEXTURE0 + unit);
			glBindTexture(GL_TEXTURE_2D, textures[unit]);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
			                unit ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
			if (unit == 2)
				continue;
			for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
				glTexParameteri(GL_TEXTURE_2D, axis, GL_CLAMP_TO_EDGE);
			if (unit == 0)
				glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 3);
			else
				glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 3200, 3200, 0, GL_RED, GL_UNSIGNED_BYTE,
				             (unit == 1 ? mesh.scene.shade : mesh.scene.referenceShade).data());
		}
		glUniform1i(uniform("sunDepth"), 2);
		glUniform1i(uniform("shadows"), 1);
		// The viewer's fixed light is hour=null. Even inactive 3D samplers
		// must not alias the 2D atlas, or GLES rejects every draw.
		glUniform3f(uniform("toSun"), -1, .5, 1);
		glUniform1f(uniform("evening"), -1);
		glUniform1i(uniform("voxels"), 5);
		glUniform1i(uniform("bounce"), 6);
		constexpr int size = 3376;
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT16, size, size);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
		GLuint frame;
		glGenFramebuffers(1, &frame);
		glBindFramebuffer(GL_FRAMEBUFFER, frame);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, textures[2], 0);
		glBindTexture(GL_TEXTURE_2D, 0);
		const GLenum none = GL_NONE;
		glDrawBuffers(1, &none);
		glReadBuffer(GL_NONE);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			return false;
		glViewport(0, 0, size, size);
		glClear(GL_DEPTH_BUFFER_BIT);
		glEnable(GL_POLYGON_OFFSET_FILL);
		glPolygonOffset(1.25, 6);
		glUniform1i(uniform("casting"), 1);
		draw();
		glUniform1i(uniform("casting"), 0);
		glDisable(GL_POLYGON_OFFSET_FILL);
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDeleteFramebuffers(1, &frame);
		glBindTexture(GL_TEXTURE_2D, textures[2]);
		glActiveTexture(GL_TEXTURE0);
		return glGetError() == GL_NO_ERROR;
	}

	void paint(const CityMesh &mesh, const std::vector<Colour> &palette, bool dusk)
	{
		if (!mesh.scene.swatches.empty())
		{
			int shift = dusk ? 0 : 12;
			if (shift == swatchShift)
				return;
			swatchShift = shift;
			std::vector<Colour> data;
			data.reserve(mesh.scene.swatches.size());
			for (auto value : mesh.scene.swatches)
			{
				auto rgb = value >> shift;
				data.emplace_back(17 * ((rgb >> 8) & 15), 17 * ((rgb >> 4) & 15), 17 * (rgb & 15));
			}
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 4096, data.size() / 4096, 0, GL_RGBA,
			             GL_UNSIGNED_BYTE, data.data());
			glGenerateMipmap(GL_TEXTURE_2D);
			return;
		}
		if (colours == palette)
			return;
		colours = palette;
		auto indexed = palette;
		indexed.resize(256);
		indexed[0] = COLOUR_BLACK;
		std::vector<Colour> data(mesh.scene.atlas.size());
		for (size_t i = 0; i < data.size(); i++)
			data[i] = indexed[mesh.scene.atlas[i]];
		// Raw projection distinguishes original sprite pixels from filled gaps.
		for (size_t t = 0; t < mesh.tiles.size(); t++)
			for (int y = 0; y < 49; y++)
				for (int x = 0; x < 65; x++)
					data[(t / 32 * 64 + y + 8) * atlasWidth + t % 32 * 80 + x + 8].a =
					    mesh.tiles[t].sprite[y * 65 + x] ? 255 : 0;
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, atlasWidth, atlasHeight, 0, GL_RGBA,
		             GL_UNSIGNED_BYTE, data.data());
		glGenerateMipmap(GL_TEXTURE_2D);
	}
};

#ifdef CITY_FLIGHT
bool CityGL::renderCraft(int model, int facing, double bank, double pitch, Vec2<int> size,
                         Colour *pixels)
{
	RestoreContext restore;
	if (!state)
		state = mksp<State>();
	auto &s = *state;
	if (!s.open() || (!s.fleet && !s.prepareFleet(false)) || !s.resize(size))
		return false;
	glViewport(0, 0, size.x, size.y);
	glEnable(GL_DEPTH_TEST);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	FlightView view;
	view.window = size;
	view.camera.center = {0, 0, 0};
	view.camera.scale = sqrt(2.);
	view.actors.at(model) = {{0, 0, 0}, facing * pi / 4 + pi / 2, bank, pitch};
	s.patrol(view, false, model);
	return s.read(pixels);
}
#endif

bool CityGL::render(const CityMesh &mesh, const CityCamera &camera, Vec2<int> size,
                    const std::vector<Colour> &palette, Colour *pixels, Settings settings)
{
	auto [style, lighting, dusk, flight] = settings;
	if (mesh.scene.swatches.empty() && mesh.scene.atlas.size() != atlasWidth * atlasHeight)
		return false;
	RestoreContext restore;
	if (!state)
		state = mksp<State>();
	auto &s = *state;
	if (!s.open() || (!s.program && !s.init(mesh)) || !s.resize(size))
		return false;
	s.paint(mesh, palette, dusk);
	auto window = flight ? flight->window : size;
	bool moving = flight && flight->moving;
	double visibility =
	    moving ? std::max(650 * flight->quality, std::min(440., 2 * camera.center.z)) : 880;
#ifdef CITY_FLIGHT
	if (flight && !s.fleet && !s.prepareFleet(!mesh.scene.swatches.empty()))
		return false;
#endif
	if (moving)
	{
		std::swap(s.program, s.fast);
		glUseProgram(s.program);
		glUniform1f(s.uniform("visibility"), visibility);
	}
	bool upscale = style == CityMesh::Style::Upscaled;
	int mode = style == CityMesh::Style::Projection ? 1 : style == CityMesh::Style::Voxels ? 2 : 0;
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, upscale ? GL_LINEAR : GL_NEAREST);
	glViewport(0, flight ? flight->offset : 0, size.x, size.y);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	double yaw = camera.yaw * pi / 180, pitch = camera.pitch * pi / 180;
	glUniform1i(s.uniform("flight"), flight != nullptr);
	glUniform3f(s.uniform("center"), camera.center.x, camera.center.y, camera.center.z);
	glUniform4f(s.uniform("angle"), cos(yaw), sin(yaw), sin(pitch),
	            (flight ? 1 : sqrt(2. / 3)) * cos(pitch));
	glUniform2f(s.uniform("scale"), camera.scale * 2 / window.x, camera.scale * 2 / window.y);
	glUniform1i(s.uniform("lighting"), lighting && (!moving || flight->quality > .6));
	glUniform1i(s.uniform("dusk"), dusk);
	glUniform1i(s.uniform("upscale"), upscale);
	glUniform1i(s.uniform("unpainted"), style == CityMesh::Style::Mesh);
	glUniform1i(s.uniform("style"), mode);
	glUniform1i(s.uniform("shadows"), mode ? 3 : 1);
	if (!flight || flight->model < 0)
		s.draw(&camera, mode != 0, flight, visibility);
#ifdef CITY_FLIGHT
	if (flight)
		s.patrol(*flight, dusk);
#endif
	if (moving)
	{
		std::swap(s.program, s.fast);
		glUseProgram(s.program);
	}
	glBindVertexArray(0);
	return s.read(pixels);
}
} // namespace OpenApoc

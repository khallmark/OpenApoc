#include "citygl.h"
#include "cityshaders.h"
#include "explorergl.h"
#include "toronto.h"
#include <algorithm>
#include <cstring>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <iostream>
#include <map>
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

template <typename T> void buffer(GLenum target, GLuint &name, const std::vector<T> &data)
{
	if (!name)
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

namespace
{
// Leave out the surfaces of some cells. `toward` points to the sun. A
// surface belongs to the cell just behind it, or to the one in front when seen from inside.
constexpr char cellFragment[] = R"(#version 300 es
precision highp float;
precision highp usampler3D;
in vec3 world;
uniform usampler3D cells;
uniform vec3 toward;
uniform uint wanted;
uint cell(vec3 at){return texelFetch(cells,clamp(ivec3(floor(at/vec3(32,32,16))),ivec3(0),ivec3(99,99,9)),0).r;}
void main(){
 uint behind=cell(world-.5*toward);
 if(behind==wanted||(behind==0u&&cell(world+.5*toward)==wanted))discard;
})";
} // namespace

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
	const bool fresh = !context;
	if (fresh)
	{
#ifdef __APPLE__
		// ANGLE's default here is Apple's deprecated OpenGL. The values are
		// EGL_PLATFORM_ANGLE_ANGLE, its TYPE attribute and TYPE_METAL.
		const EGLAttrib metal[] = {0x3203, 0x3489, EGL_NONE};
		display =
		    eglGetPlatformDisplay(0x3202, reinterpret_cast<void *>(EGL_DEFAULT_DISPLAY), metal);
#else
		display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
#endif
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
	if (!surface || !eglMakeCurrent(display, surface, surface, context))
		return false;
	if (fresh)
	{
		// Metal takes flat values from a triangle's first corner and GLES from its last. To
		// bridge that, ANGLE rewrites the indices of every draw. All corners agree here, so
		// ask for the first.
		const auto extensions = reinterpret_cast<const char *>(glGetString(GL_EXTENSIONS));
		const auto provoke =
		    reinterpret_cast<void (*)(GLenum)>(eglGetProcAddress("glProvokingVertexANGLE"));
		if (extensions && std::strstr(extensions, "GL_ANGLE_provoking_vertex") && provoke)
			provoke(0x8E4D); // GL_FIRST_VERTEX_CONVENTION_ANGLE
	}
	return true;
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

// Lend the picture, bottom row first, until the next call. The GPU puts the pixels in
// order: reading straight into the caller's memory leaves that to the CPU on some drivers.
const Colour *ExplorerGL::lend(GLuint from)
{
	const auto size = viewport;
	const GLsizeiptr bytes = GLsizeiptr(size.x) * size.y * 4;
	if (!transfer)
		glGenBuffers(1, &transfer);
	glBindBuffer(GL_PIXEL_PACK_BUFFER, transfer);
	if (lent)
		glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
	if (lentSize != bytes)
		glBufferData(GL_PIXEL_PACK_BUFFER, bytes, nullptr, GL_STREAM_READ);
	lentSize = bytes;
	glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
	glReadPixels(0, 0, size.x, size.y, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
	lent = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, bytes, GL_MAP_READ_BIT);
	glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, frame);
	return glGetError() == GL_NO_ERROR ? static_cast<const Colour *>(lent) : nullptr;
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
	}
	auto picture = lend(resolve ? resolve : frame);
	for (int y = 0; picture && y < size.y; y++)
		std::copy_n(picture + size_t(size.y - 1 - y) * size.x, size.x, pixels + size_t(y) * size.x);
	return picture;
}

struct CityGL::State : ExplorerGL
{
	GLuint program = 0, detail = 0, modelTexture = 0;
	std::array<GLuint, 3> buffers{};
	const CityMesh *city = nullptr;
	bool alien = false;
	GLuint fast = 0, fleet = 0, craft = 0, effects = 0, trails = 0;
	std::vector<Colour> colours;
	int swatchShift = -1;
	// For dynamic light only.
	GLuint caster = 0, holed = 0, fallen = 0, sunFrame = 0, sunMap = 0, lit = 0;
	// What the cells hold, once for the tiles' own faces and once for hand-made surfaces: for
	// the camera, for the sun and for the parts that fall.
	using Cells = std::array<GLuint, 2>;
	Cells goneCells{}, sunCells{}, fallCells{};
	const Cells *cells = nullptr; // for the next draw(), on unit 8
	std::vector<uint8_t> sunGone;
	bool sunHoles = false;
	std::array<GLuint, 3> targets{};
	Vec2<int> litSize{};
	GLuint backdrop = 0, screen = 0, upright = 0, uprightColor = 0;
	Vec2<int> uprightSize{};
	const CityLightMap *lightMap = nullptr;
	struct Area
	{
		double left, top, right, bottom;
	} sunArea{};
	float sunDirection = NAN; // NAN is the fixed light
	bool sunLocal = false;
	Vec3<float> sunShadow{0, 0, 0};
	struct Batch
	{
		Point center;
		double radius;
		int first, count;
		double low = 0, high = 160;
		int rest = -1, left = 0; // see separate()
	};
	std::vector<Batch> chunks, instances;
	std::vector<GLuint> faces;  // the indices of the tiles' own faces
	std::vector<int> faceCells; // and the part that each belongs to
	GLint uniform(const char *name) const { return glGetUniformLocation(program, name); }

	using Vertex = std::array<float, 8>;
	// Tell the evening light where the people tubes carry lamps and where the galleries
	// have panes. See tubeMaterial() and galleryWindows() in renderer.js.
	static void markLights(Vertex *v, int count)
	{
		const auto at = [&](int i, float x, float y, float z)
		{ return v[i][0] == x && v[i][1] == y && v[i][2] == z; };
		int tube = 0;
		if (at(0, -8, -13.5, 0) && at(2, 8, -13.5, 43))
			tube = -3;
		else if (at(0, -5.5, -5.5, 0) && at(2, 5.5, 5.5, 0))
			tube = -2;
		else if (count == 280 * 6 && at(0, 0, 0, 13.25))
			tube = -1;
		if (tube)
		{
			for (int i = 0; i < count; i++)
				v[i][7] = tube;
			return;
		}
		// Six profile quads for each strip, then two ends.
		const int stride = 36, steps = count / stride - 2;
		if (count % stride || (steps != 24 && steps != 3))
			return;
		const bool plinth = v[18][2] == 13;
		const int wall = (plinth ? 3 : 4) * 6;
		const float top = plinth ? 13 : 12;
		for (int i = wall; i < steps * stride; i += stride)
			if (v[i][2] != top || v[i + 1][2] != top || v[i + 2][2] != top - 10 ||
			    v[i + 5][2] != top - 10 || v[i][6] || v[i][7])
				return;
		const float width = (steps == 24 ? 9.f : 6.f) / (steps - 2);
		for (int s = 1; s < steps - 1; s++)
			for (int j = 0; j < 6; j++)
			{
				const int i = s * stride + wall + j;
				// Keep the rounded lip on a pane boundary.
				if (!plinth)
					v[i - 6][6] = -1;
				v[i][6] = -1 - width * (s - 1 + (j == 1 || j == 2 || j == 4));
				v[i][7] = (v[i][2] - top + 10) / 5;
			}
	}

	void tiles(const CityMesh &mesh)
	{
		chunks.clear();
		// Match the JS order as well as the geometry: coplanar faces use GL_LESS.
		std::array<std::vector<const CityMesh::Face *>, 400> groups;
		for (auto &f : mesh.faces)
			groups[f.cell.y / 5 * 20 + f.cell.x / 5].push_back(&f);
		using RectVertex = std::array<uint16_t, 8>;
		std::vector<RectVertex> vertices;
		auto &indices = faces;
		indices.clear();
		faceCells.clear();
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
				faceCells.push_back(f.cell.x + f.cell.y * 100 + f.cell.z * 10000);
				vertices.insert(
				    vertices.end(), 4,
				    RectVertex{uint16_t(f.cell.x), uint16_t(f.cell.y), uint16_t(f.cell.z + f.layer),
				               uint16_t(f.direction + 8 * f.plane), uint16_t(f.u + 32 * f.v),
				               uint16_t(f.width + 64 * f.height), uint16_t(f.tile),
				               uint16_t(f.rear)});
			}
		}
		buffer(GL_ARRAY_BUFFER, buffers[0], vertices);
		buffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1], indices);
		attributes(GL_UNSIGNED_SHORT, sizeof(RectVertex));
	}

	void geometry(const CityMesh &mesh, bool compact)
	{
		tiles(mesh);
#ifdef CITY_DEPTH
		dry(mesh);
#endif
		instances.clear();
		if (!detail)
			glGenVertexArrays(1, &detail);
		glBindVertexArray(detail);
		const auto &items = mesh.scene.instances;
		// MPD3 uses the viewer's model texture. Each vertex carries only a placement
		// ID. Keep absolute vertex offsets so culling never changes the pose lookup.
		// The live city does the same: it saves most of the memory and also gives the
		// evening light each shape's own coordinates.
		bool shared = (!mesh.scene.swatches.empty() || (compact && items.size() <= 65536)) &&
		              uniform("sharedShapes") >= 0;
		std::vector<Vertex> data(shared ? items.size() : 0);
		struct Shape
		{
			int first;
			double low = INFINITY, high = -INFINITY;
		};
		std::unordered_map<const Model *, Shape> shapes;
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
			auto [it, inserted] = shapes.emplace(item.model.get(), Shape{int(data.size())});
			auto &known = it->second;
			if (inserted)
				for (auto &q : item.model->quads)
					for (auto p : q.points)
					{
						known.low = std::min(known.low, p.z);
						known.high = std::max(known.high, p.z);
					}
			instances.push_back({item.center, item.radius, first, n, item.center.z + known.low,
			                     item.center.z + known.high});
			if (shared)
			{
				auto id = instances.size() - 1;
				Vec3<float> p = item.center;
				data[id] = {p.x, p.y, p.z, float(item.rotation), float(known.first - first)};
				data[id][7] = float(item.levels);
				ids.insert(ids.end(), n, id);
				if (!inserted)
					continue;
			}
			const auto shape = data.size();
			for (auto &q : item.model->quads)
				for (int j : {0, 1, 2, 0, 2, 3})
				{
					Vec3<float> p = shared ? q.points[j] : item.world(q.points[j]);
					data.push_back({p.x, p.y, p.z, q.light, q.uv[j].x, q.uv[j].y,
					                float(q.index >= 0),
					                float(q.receiver ? q.receiver : item.model->receiveShadows)});
				}
			if (compact)
				markLights(&data[shape], n);
		}
		if (shared)
		{
			buffer(GL_ARRAY_BUFFER, buffers[2], ids);
			glEnableVertexAttribArray(0);
			glVertexAttribPointer(0, 1, GL_UNSIGNED_SHORT, GL_FALSE, 0, nullptr);
			glDeleteTextures(1, &modelTexture);
			glGenTextures(1, &modelTexture);
			glActiveTexture(GL_TEXTURE4);
			glBindTexture(GL_TEXTURE_2D, modelTexture);
			int rows = std::max<int>(1, (data.size() + 1023) / 1024);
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
			buffer(GL_ARRAY_BUFFER, buffers[2], data);
			attributes(GL_FLOAT, sizeof(Vertex));
		}
		glBindVertexArray(0);
	}

	static void look(GLuint program, const CityCamera &camera, Vec2<int> window)
	{
		const double yaw = camera.yaw * pi / 180, pitch = camera.pitch * pi / 180;
		const auto at = [program](const char *name) { return glGetUniformLocation(program, name); };
		glUniform3f(at("center"), camera.center.x, camera.center.y, camera.center.z);
		glUniform4f(at("angle"), cos(yaw), sin(yaw), sin(pitch), sqrt(2. / 3) * cos(pitch));
		glUniform2f(at("scale"), camera.scale * 2 / window.x, camera.scale * 2 / window.y);
	}

	// Draw the tiles' own faces next, or the hand-made surfaces.
	void source(bool custom, bool cull)
	{
		glBindVertexArray(custom ? detail : 0);
		glUniform1i(uniform("detail"), custom);
		if (cells)
		{
			glActiveTexture(GL_TEXTURE8);
			glBindTexture(GL_TEXTURE_3D, (*cells)[custom]);
			glActiveTexture(GL_TEXTURE0);
		}
		if (!custom && cull)
			glEnable(GL_CULL_FACE);
		else
			glDisable(GL_CULL_FACE);
	}

	// Some of the city's triangles in an order of their own, see separate().
	struct Run
	{
		int first = 0, count = 0;
	};
	std::array<GLuint, 2> apartIndices{};
	bool apart = false; // draw() leaves out what fades
	void drawApart(bool custom, Run run) const
	{
		if (!run.count)
			return;
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, apartIndices[custom]);
		glDrawElements(GL_TRIANGLES, run.count, GL_UNSIGNED_INT,
		               reinterpret_cast<void *>(run.first * sizeof(GLuint)));
		if (!custom)
			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
	}

	void draw(const CityCamera *camera = nullptr, bool reference = false,
	          const Area *shaded = nullptr, const Area *part = nullptr)
	{
		// The part of the picture that is drawn, in pixels from its middle.
		const Area shown =
		    part ? *part
		         : Area{viewport.x * -.5, viewport.y * -.5, viewport.x * .5, viewport.y * .5};
		double yaw = camera ? camera->yaw * pi / 180 : 0;
		double pitch = camera ? camera->pitch * pi / 180 : 0;
		double a = cos(yaw), b = sin(yaw), t = sin(pitch), c = sqrt(2. / 3) * cos(pitch);
		auto visible = [&](const Batch &batch)
		{
			if (shaded)
				return batch.center.x + batch.radius > shaded->left &&
				       batch.center.x - batch.radius < shaded->right &&
				       batch.center.y + batch.radius > shaded->top &&
				       batch.center.y - batch.radius < shaded->bottom;
			if (!camera)
				return true;
			auto d = batch.center - camera->center;
			const double x = d.x * b - d.y * a, reach = batch.radius * t + batch.high / 2 * c;
			const double y = (d.x * a + d.y * b) * t - (batch.high / 2 - camera->center.z) * c;
			return x + batch.radius >= shown.left / camera->scale &&
			       x - batch.radius <= shown.right / camera->scale &&
			       y + reach >= shown.top / camera->scale &&
			       y - reach <= shown.bottom / camera->scale;
		};
		for (bool custom : {false, true})
		{
			if (custom && reference)
				break;
			source(custom, camera);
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
					continue;
				if (apart && batch.rest >= 0)
				{
					flush();
					drawApart(custom, {batch.rest, batch.left});
					continue;
				}
				// Vertices beside the picture cost less than another call.
				if (batch.first - end > 10000)
					flush();
				if (first < 0)
					first = batch.first;
				end = batch.first + batch.count;
			}
			flush();
		}
	}

	static GLuint texture(int unit, GLenum target, GLenum filter)
	{
		GLuint name;
		glGenTextures(1, &name);
		glActiveTexture(GL_TEXTURE0 + unit);
		glBindTexture(target, name);
		glTexParameteri(target, GL_TEXTURE_MIN_FILTER, filter);
		glTexParameteri(target, GL_TEXTURE_MAG_FILTER, filter == GL_NEAREST ? filter : GL_LINEAR);
		for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
			glTexParameteri(target, axis, GL_CLAMP_TO_EDGE);
		return name;
	}

	// Upload what the viewer's Dynamic light reads, on the viewer's texture units.
	bool prepareLight(const CityLightMap &map)
	{
		if (lightMap)
			return true;
		const char *vertex = cityVertex, *holes = cellFragment;
#ifdef CITY_DEPTH
		if (alien)
			std::tie(vertex, holes) = std::pair{alienVertex, alienHoled};
#endif
		caster = link(vertex, "#version 300 es\nvoid main(){}");
		holed = link(vertex, holes);
		if (!caster || !holed)
			return false;
		for (auto p : {caster, holed})
		{
			glUseProgram(p);
			for (auto [name, value] : {std::pair{"casting", 1},
			                           {"models", 4},
			                           {"sharedShapes", int(compact)},
			                           {"cells", 8}})
				glUniform1i(glGetUniformLocation(p, name), value);
			glUniform1ui(glGetUniformLocation(p, "wanted"), 2);
		}
		texture(5, GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 3);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, atlasWidth,
		             int(map.relief.size() / (4 * atlasWidth)), 0, GL_RGBA, GL_UNSIGNED_BYTE,
		             map.relief.data());
		glGenerateMipmap(GL_TEXTURE_2D);
		texture(6, GL_TEXTURE_3D, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAX_LEVEL, 1);
		texture(7, GL_TEXTURE_2D, GL_NEAREST);
		texture(9, GL_TEXTURE_3D, GL_LINEAR);
		fill(map);
		glUseProgram(program);
		for (auto [name, unit] :
		     {std::pair{"materials", 5}, {"voxels", 6}, {"street", 7}, {"bounce", 9}})
			glUniform1i(uniform(name), unit);
		// The searchlight belongs to one of the viewer's landmarks. Keep it out of sight.
		glUniform2f(uniform("beacon"), -1e6f, -1e6f);
		glActiveTexture(GL_TEXTURE0);
		lightMap = &map;
		return glGetError() == GL_NO_ERROR;
	}

	// Upload what fills the space between the buildings.
	static void fill(const CityLightMap &map)
	{
		glActiveTexture(GL_TEXTURE6);
		std::vector<uint8_t> cells(map.occupancy.size() * 2);
		for (size_t i = 0; i < map.occupancy.size(); i++)
		{
			cells[2 * i] = map.occupancy[i];
			cells[2 * i + 1] = map.solids[i];
		}
		glTexImage3D(GL_TEXTURE_3D, 0, GL_RG8, 400, 400, 24, 0, GL_RG, GL_UNSIGNED_BYTE,
		             cells.data());
		glGenerateMipmap(GL_TEXTURE_3D);
		glActiveTexture(GL_TEXTURE7);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 400 * CityLightMap::lampSlots, 400, 0, GL_RGBA,
		             GL_UNSIGNED_BYTE, map.lamps.data());
		glActiveTexture(GL_TEXTURE9);
		glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, 200, 200, 12, 0, GL_RGBA, GL_UNSIGNED_BYTE,
		             map.radiance.data());
	}

	// Show another city with the same tiles and palettes. The last one must still exist. The
	// city's textures stay bound to their units, so this only fills them again.
	void replace(const CityMesh &next, const CityLightMap &map)
	{
		glUseProgram(program);
		glBindVertexArray(0);
#ifdef CITY_DEPTH
		if (alien)
		{
			// Its shapes and paint never change, only the tiles that close the cuts.
			tiles(next);
			fill(map);
			glActiveTexture(GL_TEXTURE0);
			city = &next;
			lightMap = &map;
			sunDirection = INFINITY;
			kept = false;
			last.clear();
			return;
		}
#endif
		geometry(next, compact);
		glActiveTexture(GL_TEXTURE1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 3200, 3200, 0, GL_RED, GL_UNSIGNED_BYTE,
		             next.scene.shade.data());
		fill(map);
		// The atlas holds only the tiles in use, but most are in use in both cities.
		constexpr int rows = 64;
		bool changed = false;
		for (int y = 0; y < atlasHeight; y += rows)
		{
			const auto first = next.scene.atlas.begin() + size_t(y) * atlasWidth;
			if (std::equal(first, first + rows * atlasWidth,
			               city->scene.atlas.begin() + size_t(y) * atlasWidth))
				continue;
			changed = true;
			glActiveTexture(GL_TEXTURE0);
			ink(next, y, rows);
			// The relief looks up to four texels around each.
			const int top = std::max(0, y - 4), bottom = std::min(atlasHeight, y + rows + 4);
			glActiveTexture(GL_TEXTURE5);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, top, atlasWidth, bottom - top, GL_RGBA,
			                GL_UNSIGNED_BYTE, &map.relief[size_t(top) * atlasWidth * 4]);
		}
		for (int unit : {5, 0})
		{
			glActiveTexture(GL_TEXTURE0 + unit);
			if (changed)
				glGenerateMipmap(GL_TEXTURE_2D);
		}
		city = &next;
		lightMap = &map;
		// Nothing drawn of the last city is of use: neither its shadows nor its picture.
		sunDirection = INFINITY;
		sunGone.clear();
#ifdef CITY_DEPTH
		gone.clear();
		last.clear();
#endif
	}

	// Follow the sun, see createSun() in renderer.js. Close views get a sharper map of
	// their own surroundings. Null returns to the fixed light.
	bool castSun(const CityCamera &camera, Vec2<int> size, CityLight *light)
	{
		constexpr int side = 3376;
		constexpr double ceiling = 168, span = 1024;
		const auto toSun = light ? light->toSun : Vec3<float>{-1, .5, 1};
		const float direction = light ? light->direction : NAN;
		Area area{INFINITY, INFINITY, -INFINITY, -INFINITY};
		for (int i = 0; light && i < 8; i++)
		{
			const auto p = camera.plane({(i & 1 ? .5 : -.5) * size.x, (i & 2 ? .5 : -.5) * size.y},
			                            i & 4 ? ceiling : 0);
			area = {std::min(area.left, p.x), std::min(area.top, p.y), std::max(area.right, p.x),
			        std::max(area.bottom, p.y)};
		}
		const bool local = light && area.right - area.left + 200 + ceiling * 2.1 < span - 4 &&
		                   area.bottom - area.top + 200 + ceiling * .53 < span - 4;
		const auto turned = [&](float from)
		{ return light ? !(std::abs(direction - from) < .002f) : !std::isnan(from); };
		if (turned(sunDirection) || local != sunLocal ||
		    (local && (area.left < sunArea.left || area.top < sunArea.top ||
		               area.right > sunArea.right || area.bottom > sunArea.bottom)))
		{
			sunDirection = direction;
			sunLocal = local;
			sunArea = {area.left - 100, area.top - 100, area.right + 100, area.bottom + 100};
			const auto snap = [&](double center, double slope)
			{
				return std::round((center - (ceiling / 2 - 48) * slope - span / 2) * side / span) *
				       span / side;
			};
			sunShadow = local ? Vec3<float>{snap((area.left + area.right) / 2, toSun.x),
			                                snap((area.top + area.bottom) / 2, toSun.y), side}
			                  : Vec3<float>{0, 0, 0};
			for (auto p : {program, caster, holed})
			{
				glUseProgram(p);
				glUniform3f(glGetUniformLocation(p, "toward"), toSun.x, toSun.y, toSun.z);
				glUniform3f(glGetUniformLocation(p, "toSun"), toSun.x, toSun.y, toSun.z);
				glUniform1f(glGetUniformLocation(p, "evening"), light ? direction * direction : -1);
				glUniform3f(glGetUniformLocation(p, "localShadow"), sunShadow.x, sunShadow.y,
				            sunShadow.z);
			}
			// Casters outside the view reach into it by their height along the light.
			const double dx = ceiling * toSun.x, dy = ceiling * toSun.y;
			const Area casters{sunArea.left + std::min(dx, 0.), sunArea.top + std::min(dy, 0.),
			                   sunArea.right + std::max(dx, 0.), sunArea.bottom + std::max(dy, 0.)};
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, 0);
			glBindFramebuffer(GL_FRAMEBUFFER, sunFrame);
			glViewport(0, 0, side, side);
			glEnable(GL_DEPTH_TEST);
			glDepthMask(GL_TRUE);
			glClear(GL_DEPTH_BUFFER_BIT);
			glEnable(GL_POLYGON_OFFSET_FILL);
			glPolygonOffset(1.25, 6);
			auto &pass = sunHoles ? holed : caster;
			glUseProgram(pass);
			std::swap(program, pass);
			cells = sunHoles ? &sunCells : nullptr;
			draw(nullptr, false, local ? &casters : nullptr);
			cells = nullptr;
			std::swap(program, pass);
			glDisable(GL_POLYGON_OFFSET_FILL);
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, sunMap);
			glActiveTexture(GL_TEXTURE0);
			glUseProgram(program);
		}
#ifdef CITY_DEPTH
		if (toronto && turned(landDirection))
		{
			landDirection = direction;
			glUseProgram(solid);
			glUniform3f(glGetUniformLocation(solid, "toSun"), toSun.x, toSun.y, toSun.z);
			shadeLand(Vec3<double>(toSun));
			glUseProgram(program);
		}
#endif
		if (light)
			light->shadow = sunShadow;
		return glGetError() == GL_NO_ERROR;
	}

	// Finish the picture behind the city, as CityMesh::background() does, and lend it top
	// row first.
	const Colour *present()
	{
		if (!backdrop)
		{
			backdrop = link(R"(#version 300 es
void main(){gl_Position=vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0.,1.);})",
			                R"(#version 300 es
precision highp float;
uniform vec2 size;
uniform bool alien;
out vec4 color;
void main(){
 vec2 p=gl_FragCoord.xy/size;
 float radius=length(vec2(p.x-.5,.45-p.y))/length(vec2(.5,.55));
 // From the middle to the rim, as .city and .alien in explore.template.
 mat3 tone=alien?mat3(58.,49.,72.,27.,23.,40.,18.,15.,28.):mat3(40.,63.,84.,16.,30.,48.,12.,23.,38.);
 color=vec4((radius<.71?mix(tone[1],tone[0],1.-radius/.71)
                       :mix(tone[1],tone[2],min((radius-.71)/.29,1.)))/255.,1.);
})");
			if (!backdrop)
				return nullptr;
			glGenVertexArrays(1, &screen);
			glGenFramebuffers(1, &upright);
			glGenRenderbuffers(1, &uprightColor);
		}
		glUseProgram(backdrop);
		glUniform2f(glGetUniformLocation(backdrop, "size"), viewport.x, viewport.y);
		glUniform1i(glGetUniformLocation(backdrop, "alien"), alien);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glEnable(GL_BLEND);
		// The fog of the Alien Dimension leaves premultiplied colours there.
		glBlendFunc(GL_ONE_MINUS_DST_ALPHA, alien ? GL_ONE : GL_DST_ALPHA);
		glBindVertexArray(screen);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glBindVertexArray(0);
		glDisable(GL_BLEND);
		glEnable(GL_DEPTH_TEST);
		glUseProgram(program);

		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, upright);
		if (uprightSize != viewport)
		{
			glBindRenderbuffer(GL_RENDERBUFFER, uprightColor);
			glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, viewport.x, viewport.y);
			glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
			                          uprightColor);
			uprightSize = viewport;
		}
		glBlitFramebuffer(0, 0, viewport.x, viewport.y, 0, viewport.y, viewport.x, 0,
		                  GL_COLOR_BUFFER_BIT, GL_NEAREST);
		return lend(upright);
	}

	bool beginLit(Vec2<int> size)
	{
		if (!lit)
			glGenFramebuffers(1, &lit);
		glBindFramebuffer(GL_FRAMEBUFFER, lit);
		if (litSize != size)
		{
			glDeleteTextures(3, targets.data());
			for (int i = 0; i < 3; i++)
			{
				const bool depths = i == 2;
				targets[i] = texture(10 + i, GL_TEXTURE_2D, i ? GL_NEAREST : GL_LINEAR);
				glTexImage2D(GL_TEXTURE_2D, 0, depths ? GL_DEPTH24_STENCIL8 : GL_RGBA8, size.x,
				             size.y, 0, depths ? GL_DEPTH_STENCIL : GL_RGBA,
				             depths ? GL_UNSIGNED_INT_24_8 : GL_UNSIGNED_BYTE, nullptr);
				glFramebufferTexture2D(
				    GL_FRAMEBUFFER, depths ? GL_DEPTH_STENCIL_ATTACHMENT : GL_COLOR_ATTACHMENT0 + i,
				    GL_TEXTURE_2D, targets[i], 0);
			}
			glActiveTexture(GL_TEXTURE0);
			if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
				return false;
			litSize = size;
		}
		const GLenum both[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
		glDrawBuffers(2, both);
		return true;
	}

#ifdef CITY_DEPTH
	GLuint nearest = 0, solid = 0, keep = 0, keepDepth = 0;
	std::array<GLuint, 2> keepColor{};
	Vec2<int> keepSize{};
	bool kept = false;
	std::vector<float> keptGlow;
	std::vector<Area> keptParts;
	std::vector<double> last;
	CityLight held{};

	void hold(CityLight &light)
	{
		const auto close = [](Vec3<float> a, Vec3<float> b)
		{ return glm::all(glm::lessThan(glm::abs(a - b), Vec3<float>(.002f))); };
		auto sources = std::move(light.sources);
		if (held.wet != light.wet || std::abs(held.night - light.night) >= .002f ||
		    !close(held.sun, light.sun) || !close(held.sky, light.sky) ||
		    !close(held.sunColor, light.sunColor))
			held = light;
		light = held;
		light.sources = std::move(sources);
	}

	// Add a part of the picture. Join what overlaps, or it would be drawn twice.
	static void join(std::vector<Area> &parts, Area area)
	{
		for (size_t i = 0; i < parts.size();)
		{
			const auto other = parts[i];
			if (area.left > other.right || other.left > area.right || area.top > other.bottom ||
			    other.top > area.bottom)
			{
				i++;
				continue;
			}
			area = {std::min(area.left, other.left), std::min(area.top, other.top),
			        std::max(area.right, other.right), std::max(area.bottom, other.bottom)};
			parts.erase(parts.begin() + i);
			i = 0;
		}
		parts.push_back(area);
	}

	// Leave out the shots and blasts whose light stays outside the picture. Returns the
	// parts that the others light, in pixels from the middle.
	static std::vector<Area> reach(CityLight &light, const CityCamera &camera, Vec2<int> size)
	{
		std::vector<Area> parts;
		auto &list = light.sources;
		const auto dark = [&](const CityLight::Source &source)
		{
			const auto a = camera.project(source.position),
			           b = camera.project(source.position + source.tail);
			const double r = source.radius * camera.scale + 1;
			const Area area{std::max(std::min(a.x, b.x) - r, size.x * -.5),
			                std::max(std::min(a.y, b.y) - r, size.y * -.5),
			                std::min(std::max(a.x, b.x) + r, size.x * .5),
			                std::min(std::max(a.y, b.y) + r, size.y * .5)};
			if (area.left >= area.right || area.top >= area.bottom)
				return true;
			join(parts, area);
			return false;
		};
		list.erase(std::remove_if(list.begin(), list.end(), dark), list.end());
		return parts;
	}

	// Whether the last frame saw the city from here in this light.
	bool seen(const CityCamera &camera, Vec2<int> size, Vec3<double> focus, const CityLight *light,
	          bool dusk)
	{
		std::vector<double> now{camera.yaw,      camera.pitch,    camera.scale,   camera.center.x,
		                        camera.center.y, camera.center.z, double(size.x), double(size.y),
		                        focus.x,         focus.y,         focus.z,        double(dusk)};
		if (light)
			for (auto v : {light->sun, light->sunColor, light->sky,
			               Vec3<float>(light->night, light->wet, 0)})
				now.insert(now.end(), {v.x, v.y, v.z});
		const bool same = now == last;
		last = std::move(now);
		return same;
	}

	// Upload a value for each cell, and for the hand-made surfaces in it that of their owner.
	// The Alien Dimension's shapes have values of their own, in the second half. Those of one
	// tile find them above the ten levels of the others.
	void upload(Cells &to, const std::vector<uint8_t> &values, const std::vector<int> &owner)
	{
		std::vector<uint8_t> owned(owner.size());
		for (size_t i = 0; i < owned.size(); i++)
			owned[i] = owner[i] < 0 ? 0 : values[owner[i]];
		owned.insert(owned.end(), values.begin() + owner.size(), values.end());
		for (int i = 0; i < 2; i++)
		{
			if (!to[i])
				to[i] = texture(8, GL_TEXTURE_3D, GL_NEAREST);
			glActiveTexture(GL_TEXTURE8);
			glBindTexture(GL_TEXTURE_3D, to[i]);
			glTexImage3D(GL_TEXTURE_3D, 0, GL_R8UI, 100, 100, i ? int(owned.size() / 10000) : 10, 0,
			             GL_RED_INTEGER, GL_UNSIGNED_BYTE, (i ? owned : values).data());
		}
		glActiveTexture(GL_TEXTURE0);
	}

	// Leave out the cells that are gone, and the models that fade. Returns whether that changed.
	std::vector<uint8_t> gone, faded;
	bool pierced = false;
	bool pierce(const std::vector<uint8_t> &now, const std::vector<int> &owner,
	            const std::vector<Falling> &falling, const uint8_t *hazy)
	{
		const bool any = std::find(now.begin(), now.end(), 2) != now.end();
		std::vector<uint8_t> haze;
		if (hazy)
			haze.assign(hazy, hazy + now.size());
		const bool changed = now != gone || haze != faded;
		if (changed)
		{
			gone = now;
			faded = std::move(haze);
			pierced = any;
			auto values = gone;
			for (size_t i = 0; i < faded.size(); i++)
				if (faded[i] && values[i] == 1)
					values[i] = 3;
			if (any || hazy)
				upload(goneCells, values, owner);
			separate(owner);
		}
		// The shadow goes when the last part is down.
		if (!falling.empty() || now == sunGone)
			return changed;
		if (any)
			upload(sunCells, now, owner);
		if (any || sunHoles)
			sunDirection = INFINITY;
		sunGone = now;
		sunHoles = any;
		return true;
	}

	// Sort out the triangles of the models that fade, so that each can be drawn by itself and
	// the city without them. A hand-made shape fades as a whole if most of it belongs to one.
	std::map<int, std::array<Run, 2>> hazeRuns;
	void separate(const std::vector<int> &owner)
	{
		hazeRuns.clear();
		for (auto *batches : {&chunks, &instances})
			for (auto &batch : *batches)
				batch.rest = -1;
		if (faded.empty())
			return;
		std::vector<bool> columns(10000);
		for (int i = 0; i < 100000; i++)
			if (faded[i])
				columns[i % 10000] = true;
		std::array<std::vector<GLuint>, 2> rest;
		std::array<std::map<int, std::vector<GLuint>>, 2> models;
		// Two triangles each, and the number of the model that they fade with.
		const auto split =
		    [&](bool custom, Batch &batch, const std::vector<int> &numbers, const auto &index)
		{
			if (std::none_of(numbers.begin(), numbers.end(), [](int n) { return n > 0; }))
				return;
			batch.rest = int(rest[custom].size());
			for (int i = 0; i < batch.count; i++)
			{
				const int number = numbers[i / 6];
				(number > 0 ? models[custom][number] : rest[custom])
				    .push_back(index(batch.first + i));
			}
			batch.left = int(rest[custom].size()) - batch.rest;
		};
		std::vector<int> numbers;
		for (auto &batch : chunks)
		{
			numbers.clear();
			for (int i = 0; i < batch.count; i += 6)
			{
				const int cell = faceCells[(batch.first + i) / 6];
				numbers.push_back(gone[cell] == 1 ? faded[cell] : 0);
			}
			split(false, batch, numbers, [&](int i) { return faces[i]; });
		}
		for (size_t n = 0; n < instances.size(); n++)
		{
			const auto &item = city->scene.instances[n];
			bool near = false;
			const auto tile = [](double v) { return clamp(int(std::floor(v / 32)), 0, 99); };
			for (int y = tile(item.center.y - item.radius); y <= tile(item.center.y + item.radius);
			     y++)
				for (int x = tile(item.center.x - item.radius);
				     x <= tile(item.center.x + item.radius); x++)
					near = near || columns[x + y * 100];
			if (!near)
				continue;
			// A shape within one tile belongs to that tile.
			double reach = 0;
			for (const auto &q : item.model->quads)
				for (const auto &p : q.points)
					reach = std::max({reach, std::abs(p.x), std::abs(p.y)});
			const bool narrow = reach < 17.5 && std::abs(std::fmod(item.center.x, 32) - 16) < .1 &&
			                    std::abs(std::fmod(item.center.y, 32) - 16) < .1;
			std::vector<int> cells; // where each surface is, or -1 for no part of the city
			std::map<int, int> votes;
			for (const auto &q : item.model->quads)
			{
				Point at{0, 0, 0};
				for (const auto &p : q.points)
					at += item.world(p) * .25;
				const double inward = narrow ? 32 : 4;
				at.x += clamp(item.center.x - at.x, -inward, inward);
				at.y += clamp(item.center.y - at.y, -inward, inward);
				cells.push_back(-1);
				// The part below the surface, or else the one above it.
				for (double z : {std::max(at.z - .5, item.center.z + .01), at.z + .5})
				{
					const int cell = tile(at.x) + tile(at.y) * 100 +
					                 clamp(int(std::floor(z / 16)), 0, 9) * 10000;
					if (owner[cell] < 0 || !gone[owner[cell]])
						continue;
					cells.back() = cell;
					if (gone[owner[cell]] == 1)
						votes[faded[owner[cell]]]++;
					break;
				}
			}
			const auto most = std::max_element(votes.begin(), votes.end(), [](auto &a, auto &b)
			                                   { return a.second < b.second; });
			const int whole = most == votes.end() ? 0 : most->first;
			numbers.clear();
			for (int cell : cells)
			{
				const int part = cell < 0 ? -1 : owner[cell];
				const int own = part >= 0 && (whole || part == cell) ? faded[part] : 0;
				numbers.push_back(part >= 0 && gone[part] == 2 ? 0 : own ? own : whole);
			}
			split(true, instances[n], numbers, [](int i) { return GLuint(i); });
		}
		for (bool custom : {false, true})
		{
			auto indices = std::move(rest[custom]);
			for (const auto &[number, triangles] : models[custom])
			{
				hazeRuns[number][custom] = {int(indices.size()), int(triangles.size())};
				indices.insert(indices.end(), triangles.begin(), triangles.end());
			}
			// The hand-made surfaces have no indices of their own, the faces do.
			glBindVertexArray(custom ? detail : 0);
			buffer(GL_ELEMENT_ARRAY_BUFFER, apartIndices[custom], indices);
			if (!custom)
				glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
		}
		glBindVertexArray(0);
	}

	// Draw parts of the city some way below where they stood.
	void fall(const CityCamera &camera, const std::vector<Falling> &parts,
	          const std::vector<int> &owner)
	{
		// What came loose together falls together.
		std::map<float, std::vector<int>> groups;
		for (const auto &part : parts)
			groups[part.drop].push_back(part.cell);
		std::vector<uint8_t> values(gone.size());
		for (size_t i = 0; i < values.size(); i++)
			values[i] = gone[i] != 0;
		int id = 1;
		for (const auto &[drop, group] : groups)
		{
			id = std::min(id + 1, 255);
			for (int cell : group)
				values[cell] = id;
		}
		upload(fallCells, values, owner);
		const auto toward = camera.toward();
		glUseProgram(fallen);
		glUniform3f(glGetUniformLocation(fallen, "toward"), toward.x, toward.y, toward.z);
		// Mark where a part shows. A wall next to it, moved along with it, can still lie in the
		// plane where it stands, and would be painted over itself.
		glClear(GL_STENCIL_BUFFER_BIT);
		glEnable(GL_STENCIL_TEST);
		id = 1;
		for (const auto &[drop, group] : groups)
		{
			id = std::min(id + 1, 255);
			Area area{INFINITY, INFINITY, -INFINITY, -INFINITY};
			for (int cell : group)
			{
				const double x = cell % 100 * 32, y = cell / 100 % 100 * 32;
				area = {std::min(area.left, x), std::min(area.top, y), std::max(area.right, x + 32),
				        std::max(area.bottom, y + 32)};
			}
			auto from = camera;
			from.center.z += drop;
			glUseProgram(fallen);
			look(fallen, from, viewport);
			glUniform1ui(glGetUniformLocation(fallen, "wanted"), id);
			glStencilFunc(GL_ALWAYS, id, 255);
			glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
			std::swap(program, fallen);
			cells = &fallCells;
			glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
			draw(&from, false, &area);
			glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
			cells = nullptr;
			std::swap(program, fallen);
			glUseProgram(program);
			look(program, from, viewport);
			glDepthFunc(GL_EQUAL);
			glStencilFunc(GL_EQUAL, id, 255);
			glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
			draw(&from, false, &area);
			glDepthFunc(GL_LESS);
		}
		glDisable(GL_STENCIL_TEST);
		look(program, camera, viewport);
	}

	// Only find the nearest surface. Unless something is gone the program leaves out nothing, so
	// the GPU need not run it to know what a pixel shows.
	template <typename F> void lookFirst(const CityCamera &camera, const F &paint)
	{
		auto &depth = pierced ? nearest : solid;
		std::swap(program, depth);
		glUseProgram(program);
		look(program, camera, viewport);
		const auto toward = camera.toward();
		glUniform3f(uniform("toward"), toward.x, toward.y, toward.z);
		glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
		cells = goneCells[0] ? &goneCells : nullptr;
		paint();
		cells = nullptr;
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		std::swap(program, depth);
		glUseProgram(program);
	}

	// Blend the models that hide what the view follows over the finished scene, each as one
	// outer surface.
	GLuint hazeFrame = 0, hazeDepth = 0;
	Vec2<int> hazeSize{};
	bool haze(const CityCamera &camera, const std::vector<SceneFade> &fades, bool light)
	{
		// The finishing touches need the depth of what stands behind, so work on a copy.
		if (light)
		{
			if (!hazeFrame)
			{
				glGenFramebuffers(1, &hazeFrame);
				glGenRenderbuffers(1, &hazeDepth);
			}
			glBindFramebuffer(GL_FRAMEBUFFER, hazeFrame);
			if (hazeSize != viewport)
			{
				glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
				                       targets[0], 0);
				glBindRenderbuffer(GL_RENDERBUFFER, hazeDepth);
				glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, viewport.x, viewport.y);
				glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
				                          GL_RENDERBUFFER, hazeDepth);
				if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
					return false;
				hazeSize = viewport;
			}
			glBindFramebuffer(GL_READ_FRAMEBUFFER, lit);
			glBlitFramebuffer(0, 0, viewport.x, viewport.y, 0, 0, viewport.x, viewport.y,
			                  GL_DEPTH_BUFFER_BIT, GL_NEAREST);
			glBindFramebuffer(GL_FRAMEBUFFER, hazeFrame);
		}
		const auto show = [&](int number)
		{
			for (bool custom : {false, true})
				if (const auto run = hazeRuns[number][custom]; run.count)
				{
					source(custom, true);
					drawApart(custom, run);
				}
		};
		glUniform1i(uniform("inMotion"), true);
		glEnable(GL_DEPTH_TEST);
		glDepthMask(GL_TRUE);
		glEnable(GL_STENCIL_TEST);
		glClear(GL_STENCIL_BUFFER_BIT);
		glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
		for (const auto &fade : fades)
		{
			// Mark the nearest surface of this model, then paint each marked pixel once.
			glDisable(GL_BLEND);
			glDepthFunc(GL_LESS);
			glStencilFunc(GL_ALWAYS, fade.number, 255);
			glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
			lookFirst(camera, [&] { show(fade.number); });
			glDepthFunc(GL_EQUAL);
			glStencilFunc(GL_EQUAL, fade.number, 255);
			glStencilOp(GL_KEEP, GL_KEEP, GL_ZERO);
			glEnable(GL_BLEND);
			glBlendColor(0, 0, 0, fade.opacity);
			show(fade.number);
		}
		glDisable(GL_BLEND);
		glDisable(GL_STENCIL_TEST);
		glDepthFunc(GL_LESS);
		glUniform1i(uniform("inMotion"), false);
		// Nobody reads the copy again.
		const GLenum copied = GL_DEPTH_STENCIL_ATTACHMENT;
		if (light)
			glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &copied);
		return true;
	}

	// The land around the city, see wasteland.js.
	const Toronto *toronto = nullptr;
	float landDirection = INFINITY; // of the sun in landShadow, as sunDirection
	struct Ruins
	{
		GLuint array = 0, data = 0;
		uint64_t version = 0;
	};
	std::vector<Ruins> ruins;
	size_t surfaces = 0; // that `corners` has room for
	// The height of the city and its shield on each tile as hiding() in wasteland.js reads it, and
	// the depth of the picture without the ruins that fade.
	std::vector<uint8_t> tops;
	GLuint veil = 0, behind = 0, behindDepth = 0;
	Vec2<int> behindSize{};
	GLuint landMap = 0, dryness = 0, corners = 0, landShadow = 0, landFrame = 0, ground = 0;
	static bool bare(int id) { return id >= 169 && id <= 174; }
	bool settle(const Toronto &land)
	{
		toronto = &land;
		if (!landMap)
			landMap = texture(14, GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR);
		glActiveTexture(GL_TEXTURE14);
		glBindTexture(GL_TEXTURE_2D, landMap);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, land.side, land.side, 0, GL_RGB, GL_UNSIGNED_BYTE,
		             land.map.data());
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glGenerateMipmap(GL_TEXTURE_2D);
		for (auto &old : ruins)
			old.version = 0;
		if (!ground)
		{
			glGenVertexArrays(1, &ground);
			landShadow = texture(15, GL_TEXTURE_2D, GL_LINEAR);
			glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT24, landShadows, landShadows);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
			GLint before = 0;
			glGetIntegerv(GL_FRAMEBUFFER_BINDING, &before);
			glGenFramebuffers(1, &landFrame);
			glBindFramebuffer(GL_FRAMEBUFFER, landFrame);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, landShadow,
			                       0);
			const GLenum none = GL_NONE;
			glDrawBuffers(1, &none);
			glReadBuffer(GL_NONE);
			const bool complete =
			    glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
			glBindFramebuffer(GL_FRAMEBUFFER, before);
			if (!complete)
				return false;
		}
		glActiveTexture(GL_TEXTURE0);
		for (auto p : {nearest, fallen, solid, veil, caster, holed, program})
		{
			glUseProgram(p);
			glUniform1i(glGetUniformLocation(p, "surrounded"), true);
		}
		// The ground around the city has changed, and so have its shadows.
		sunDirection = INFINITY;
		return glGetError() == GL_NO_ERROR;
	}
	// Take over the blocks that are others since the last picture. Returns whether it changes.
	bool raise()
	{
		if (!toronto)
			return false;
		const auto &blocks = toronto->blocks;
		// What falls moves in every picture.
		bool changed = ruins.size() != blocks.size() || int(blocks.size()) > toronto->standing;
		for (size_t i = blocks.size(); i < ruins.size(); i++)
		{
			glDeleteVertexArrays(1, &ruins[i].array);
			glDeleteBuffers(1, &ruins[i].data);
		}
		ruins.resize(blocks.size());
		size_t most = surfaces;
		for (const auto &block : blocks)
			most = std::max(most, block.vertices.size() / 4);
		glBindVertexArray(0);
		if (most > surfaces)
		{
			// Some room for the edges of new holes.
			surfaces = most + most / 4;
			std::vector<GLuint> order;
			order.reserve(surfaces * 6);
			for (GLuint i = 0; i < surfaces; i++)
				for (GLuint k : {0, 1, 2, 0, 2, 3})
					order.push_back(i * 4 + k);
			buffer(GL_ARRAY_BUFFER, corners, order);
		}
		using Corner = Toronto::Vertex;
		for (size_t i = 0; i < ruins.size(); i++)
		{
			auto &ruin = ruins[i];
			if (ruin.version == blocks[i].version)
				continue;
			ruin.version = blocks[i].version;
			changed = true;
			// Cast the shadows again.
			if (int(i) < toronto->standing)
				landDirection = INFINITY;
			if (!ruin.array)
				glGenVertexArrays(1, &ruin.array);
			glBindVertexArray(ruin.array);
			buffer(GL_ARRAY_BUFFER, ruin.data, blocks[i].vertices);
			// The light and the kind share the last number.
			glVertexAttribPointer(0, 4, GL_SHORT, GL_FALSE, sizeof(Corner), nullptr);
			glVertexAttribPointer(1, 2, GL_SHORT, GL_FALSE, sizeof(Corner),
			                      reinterpret_cast<void *>(offsetof(Corner, along)));
			glEnableVertexAttribArray(0);
			glEnableVertexAttribArray(1);
			glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, corners);
		}
		glBindVertexArray(0);
		return changed;
	}
	// Leave out the walls that face away. Broken ones are a little askew.
	void ruin(size_t i, Vec3<double> toward) const
	{
		const auto &walls = toronto->blocks[i].walls;
		const auto draw = [](int from, int to)
		{
			if (from < to)
				glDrawElements(GL_TRIANGLES, (to - from) / 4 * 6, GL_UNSIGNED_INT,
				               reinterpret_cast<void *>(from / 4 * 6 * sizeof(GLuint)));
		};
		if (!walls[4])
			return;
		const auto sink = [](double drop)
		{
			GLint program = 0;
			glGetIntegerv(GL_CURRENT_PROGRAM, &program);
			glUniform1f(glGetUniformLocation(program, "sunk"), float(drop));
		};
		const bool falls = int(i) >= toronto->standing;
		if (falls)
			sink(toronto->blocks[i].drop);
		glBindVertexArray(ruins[i].array);
		int from = 0, to = walls[0];
		const std::array<double, 4> faces{toward.x, -toward.x, toward.y, -toward.y};
		for (int k = 0; k < 4; k++)
		{
			if (faces[k] < -.2)
				continue;
			if (to != walls[k])
			{
				draw(from, to);
				from = walls[k];
			}
			to = walls[k + 1];
		}
		draw(from, to);
		if (falls)
			sink(0);
	}

	// The ruins shade each other and the land, except what is on its way down.
	static constexpr int landShadows = 4096;
	void shadeLand(Vec3<double> toSun)
	{
		glActiveTexture(GL_TEXTURE15);
		glBindTexture(GL_TEXTURE_2D, 0);
		glBindFramebuffer(GL_FRAMEBUFFER, landFrame);
		glViewport(0, 0, landShadows, landShadows);
		glEnable(GL_DEPTH_TEST);
		glDepthMask(GL_TRUE);
		glDisable(GL_CULL_FACE);
		glClear(GL_DEPTH_BUFFER_BIT);
		glEnable(GL_POLYGON_OFFSET_FILL);
		glPolygonOffset(1.5, 4);
		glUseProgram(solid);
		glUniform1i(glGetUniformLocation(solid, "outside"), 3);
		for (int i = 0; i < toronto->standing; i++)
			ruin(i, toSun);
		glUniform1i(glGetUniformLocation(solid, "outside"), 0);
		glDisable(GL_POLYGON_OFFSET_FILL);
		glBindVertexArray(0);
		glBindTexture(GL_TEXTURE_2D, landShadow);
		glActiveTexture(GL_TEXTURE0);
	}

	// How near each place is to bare land.
	void dry(const CityMesh &mesh)
	{
		if (alien)
			return;
		constexpr float reach = 4;
		std::vector<uint8_t> near(30000);
		tops.assign(10000, 0);
		for (int y = 0; y < 100; y++)
			for (int x = 0; x < 100; x++)
			{
				float best = std::min({x + 1, y + 1, 100 - x, 100 - y});
				for (int j = std::max(0, y - 4); j <= std::min(99, y + 4); j++)
					for (int i = std::max(0, x - 4); i <= std::min(99, x + 4); i++)
						if (bare(mesh.layout[j * 100 + i]))
							best = std::min(best, std::hypot(float(i - x), float(j - y)));
				const int tile = y * 100 + x;
				near[tile * 3] = uint8_t(255 * clamp(1 - best / reach, 0.f, 1.f));
				near[tile * 3 + 1] = bare(mesh.layout[tile]) ? 255 : 0;
				for (int z = 9; z >= 0 && !tops[tile]; z--)
					if (const int id = mesh.layout[z * 10000 + tile]; z ? id : id && !bare(id))
						tops[tile] = uint8_t(z * 16 + 32);
			}
		// The shield stands 64 units high on the wall, see Fleet::drawCurtain().
		for (const auto &item : mesh.scene.instances)
			if (item.model->wall != City3D::Model::Wall::None)
			{
				auto &top = tops[int(item.center.y / 32) * 100 + int(item.center.x / 32)];
				top = uint8_t(std::clamp(int(item.center.z) + 14 + 64, int(top), 255));
			}
		for (size_t i = 0; i < tops.size(); i++)
			near[i * 3 + 2] = tops[i];
		if (!dryness)
			dryness = texture(3, GL_TEXTURE_2D, GL_LINEAR);
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D, dryness);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 100, 100, 0, GL_RGB, GL_UNSIGNED_BYTE, near.data());
		glActiveTexture(GL_TEXTURE0);
	}

	// Whether some of the city may lie behind a group of ruins.
	bool hides(const Toronto::Block &block, Vec3<double> toward) const
	{
		const Vec2<double> start{block.x, block.y};
		const Vec2<double> end =
		    start - Vec2<double>{toward.x, toward.y} * (block.height / toward.z);
		const double reach = block.radius + 48, run = glm::dot(end - start, end - start);
		const auto tile = [](double v) { return std::clamp(int(std::floor(v / 32)), 0, 99); };
		for (int y = tile(std::min(start.y, end.y) - reach);
		     y <= tile(std::max(start.y, end.y) + reach); y++)
			for (int x = tile(std::min(start.x, end.x) - reach);
			     x <= tile(std::max(start.x, end.x) + reach); x++)
			{
				if (!tops[y * 100 + x])
					continue;
				const Vec2<double> to = Vec2<double>{x * 32 + 16, y * 32 + 16} - start;
				const double along =
				    run > 0 ? std::clamp(glm::dot(to, end - start) / run, 0., 1.) : 0;
				if (glm::length(to - (end - start) * along) < reach)
					return true;
			}
		return false;
	}

	// Lay the ruins that hide the city over it, each pixel once. What is drawn later goes by the
	// depth of the city behind them, so a craft there stays in full sight.
	void fadeRuins(const CityCamera &camera, const std::vector<size_t> &groups)
	{
		GLint target = 0;
		glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &target);
		if (!behind)
		{
			glGenFramebuffers(1, &behind);
			glGenRenderbuffers(1, &behindDepth);
		}
		if (behindSize != viewport)
		{
			glBindFramebuffer(GL_FRAMEBUFFER, behind);
			glBindRenderbuffer(GL_RENDERBUFFER, behindDepth);
			glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, viewport.x, viewport.y);
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
			                          behindDepth);
			behindSize = viewport;
		}
		const auto copyDepth = [&](GLuint from, GLuint to)
		{
			glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
			glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
			glBlitFramebuffer(0, 0, viewport.x, viewport.y, 0, 0, viewport.x, viewport.y,
			                  GL_DEPTH_BUFFER_BIT, GL_NEAREST);
		};
		copyDepth(target, behind);
		glBindFramebuffer(GL_FRAMEBUFFER, target);
		const Vec3<double> toward(camera.toward());
		glUseProgram(veil);
		glUniform1i(glGetUniformLocation(veil, "thin"), true);
		glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
		for (size_t i : groups)
			ruin(i, toward);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glUseProgram(program);
		glUniform1i(uniform("outside"), 2);
		glUniform1i(uniform("thin"), true);
		// Leave the city's own surface to the finishing touches.
		GLint second = GL_NONE;
		glGetIntegerv(GL_DRAW_BUFFER1, &second);
		const GLenum both[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
		const GLenum one[] = {GL_COLOR_ATTACHMENT0, GL_NONE};
		if (second != GL_NONE)
			glDrawBuffers(2, one);
		glEnable(GL_BLEND);
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
		glDepthFunc(GL_EQUAL);
		for (size_t i : groups)
			ruin(i, toward);
		glDepthFunc(GL_LESS);
		glDisable(GL_BLEND);
		if (second != GL_NONE)
			glDrawBuffers(2, both);
		glUniform1i(uniform("thin"), false);
		glUniform1i(uniform("outside"), 0);
		copyDepth(behind, target);
		glBindFramebuffer(GL_FRAMEBUFFER, target);
	}

	// Paint the land where the city leaves the picture empty, and the ruins that stand in it.
	void surroundings(const CityCamera &camera)
	{
		if (!toronto)
			return;
		// The models of the fleet share these units.
		glActiveTexture(GL_TEXTURE14);
		glBindTexture(GL_TEXTURE_2D, landMap);
		glActiveTexture(GL_TEXTURE15);
		glBindTexture(GL_TEXTURE_2D, landShadow);
		glActiveTexture(GL_TEXTURE0);
		glDisable(GL_CULL_FACE);
		std::vector<std::pair<double, size_t>> order;
		for (size_t i = 0; i < ruins.size(); i++)
		{
			const auto &block = toronto->blocks[i];
			const auto low = camera.project({block.x, block.y, 0}),
			           high = camera.project({block.x, block.y, block.height + 16});
			const double r = block.radius * camera.scale;
			if (std::abs(low.x) < viewport.x * .5 + r && low.y > viewport.y * -.5 - r &&
			    high.y < viewport.y * .5 + r)
				order.push_back({-camera.depth({block.x, block.y, 0}), i});
		}
		const Vec3<double> toward(camera.toward());
		// The nearest first. As in the city, light only what shows.
		std::sort(order.begin(), order.end());
		std::vector<size_t> hiding;
		glUseProgram(solid);
		look(solid, camera, viewport);
		glUniform1i(glGetUniformLocation(solid, "outside"), 2);
		glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
		for (const auto &[depth, i] : order)
			if (int(i) >= toronto->standing || hides(toronto->blocks[i], toward))
				hiding.push_back(i);
			else
				ruin(i, toward);
		if (!hiding.empty())
		{
			glUseProgram(veil);
			look(veil, camera, viewport);
			glUniform1i(glGetUniformLocation(veil, "outside"), 2);
			glUniform1i(glGetUniformLocation(veil, "thin"), false);
			for (size_t i : hiding)
				ruin(i, toward);
			glUseProgram(solid);
		}
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glUniform1i(glGetUniformLocation(solid, "outside"), 0);
		glUseProgram(program);
		glUniform1i(uniform("outside"), 2);
		glDepthFunc(GL_EQUAL);
		for (const auto &[depth, i] : order)
			ruin(i, toward);
		glDepthFunc(GL_LESS);
		glUniform1i(uniform("outside"), 1);
		glDepthMask(GL_FALSE);
		glBindVertexArray(ground);
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glDepthMask(GL_TRUE);
		glUniform1i(uniform("outside"), 0);
		if (!hiding.empty())
			fadeRuins(camera, hiding);
		glBindVertexArray(0);
	}

	// Find the nearest surface of each pixel first, so that the costly light is worked out
	// once. Of two in one plane the first wins, as it would without this.
	void lay(const CityCamera &camera, const Area *part = nullptr)
	{
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
		apart = !faded.empty();
		glActiveTexture(GL_TEXTURE3);
		glBindTexture(GL_TEXTURE_2D, dryness);
		glActiveTexture(GL_TEXTURE0);
		lookFirst(camera, [&] { draw(&camera, false, nullptr, part); });
		glUniform1i(uniform("parted"), apart);
		glDepthFunc(GL_EQUAL);
		glEnable(GL_STENCIL_TEST);
		glStencilFunc(GL_EQUAL, 0, 255);
		glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
		draw(&camera, false, nullptr, part);
		glUniform1i(uniform("parted"), false);
		apart = false;
		glDisable(GL_STENCIL_TEST);
		glDepthFunc(GL_LESS);
		surroundings(camera);
	}

	void copy(GLuint from, GLuint to, int colours)
	{
		const auto blit = [size = viewport](GLbitfield what)
		{ glBlitFramebuffer(0, 0, size.x, size.y, 0, 0, size.x, size.y, what, GL_NEAREST); };
		glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
		const GLenum all[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
		for (int i = 0; i < colours; i++)
		{
			GLenum one[] = {GL_NONE, GL_NONE};
			one[i] = all[i];
			glReadBuffer(all[i]);
			glDrawBuffers(colours, one);
			blit(GL_COLOR_BUFFER_BIT);
		}
		blit(GL_DEPTH_BUFFER_BIT);
		glReadBuffer(all[0]);
		glDrawBuffers(colours, all);
	}

	// Draw the city, or show it again while neither the camera nor the light has moved.
	// `parts` are where shots and blasts light it. Only those follow their flicker.
	void scenery(const CityCamera &camera, const CityLight *light, const std::vector<Area> &parts,
	             bool same)
	{
		const GLuint target = light ? lit : frame;
		const int colours = light ? 2 : 1;
		std::vector<float> glow;
		if (light)
			for (const auto &s : light->sources)
				for (auto v : {s.position, s.tail, s.color, Vec3<float>(s.radius, s.power, 0)})
					glow.insert(glow.end(), {v.x, v.y, v.z});
		if (!same)
		{
			kept = false;
			lay(camera);
			return;
		}
		if (!kept)
		{
			lay(camera);
			if (!keep)
			{
				glGenFramebuffers(1, &keep);
				glGenRenderbuffers(2, keepColor.data());
				glGenRenderbuffers(1, &keepDepth);
			}
			if (keepSize != viewport)
			{
				glBindFramebuffer(GL_FRAMEBUFFER, keep);
				for (int i = 0; i < 3; i++)
				{
					const GLuint name = i < 2 ? keepColor[i] : keepDepth;
					glBindRenderbuffer(GL_RENDERBUFFER, name);
					glRenderbufferStorage(GL_RENDERBUFFER, i < 2 ? GL_RGBA8 : GL_DEPTH24_STENCIL8,
					                      viewport.x, viewport.y);
					glFramebufferRenderbuffer(GL_FRAMEBUFFER,
					                          i < 2 ? GL_COLOR_ATTACHMENT0 + i
					                                : GL_DEPTH_STENCIL_ATTACHMENT,
					                          GL_RENDERBUFFER, name);
				}
				keepSize = viewport;
			}
			copy(target, keep, colours);
			glBindFramebuffer(GL_FRAMEBUFFER, target);
			kept = true;
		}
		else
		{
			if (glow != keptGlow)
			{
				glBindFramebuffer(GL_FRAMEBUFFER, keep);
				glEnable(GL_SCISSOR_TEST);
				auto changed = keptParts;
				for (const auto &part : parts)
					join(changed, part);
				for (const auto &part : changed)
				{
					const int left = int(std::floor(viewport.x * .5 + part.left)),
					          right = int(std::ceil(viewport.x * .5 + part.right)),
					          low = int(std::floor(viewport.y * .5 - part.bottom)),
					          high = int(std::ceil(viewport.y * .5 - part.top));
					glScissor(left, low, right - left, high - low);
					lay(camera, &part);
				}
				glDisable(GL_SCISSOR_TEST);
			}
			copy(keep, target, colours);
			glBindFramebuffer(GL_FRAMEBUFFER, target);
		}
		keptGlow = std::move(glow);
		keptParts = parts;
	}
#endif

	void lightUniforms(const CityLight &light, Vec3<double> focus)
	{
		glUniform1f(uniform("wet"), light.wet);
		glUniform1f(uniform("night"), light.night);
		glUniform3f(uniform("sceneSun"), light.sun.x, light.sun.y, light.sun.z);
		glUniform3f(uniform("sceneSky"), light.sky.x, light.sky.y, light.sky.z);
		glUniform3f(uniform("sceneKey"), light.sunColor.x, light.sunColor.y, light.sunColor.z);
		glUniform3f(uniform("focus"), focus.x, focus.y, focus.z);
		nearby(program, light);
	}

	bool compact = false;
	bool init(const CityMesh &mesh, bool compact)
	{
		this->compact = compact;
		city = &mesh;
#ifdef CITY_DEPTH
		// The live view shows only one published scene, that of the Alien Dimension.
		alien = !mesh.scene.swatches.empty();
		program = alien ? link(alienVertex, alienFragment) : link(cityVertex, cityFragment);
#else
		program = link(cityVertex, cityFragment);
#endif
		if (!program)
			return false;
#ifdef CITY_DEPTH
		nearest = alien ? link(alienVertex, alienDepth) : link(cityVertex, cityDepth);
		fallen = alien ? link(alienVertex, alienFallen) : link(cityVertex, cityFallen);
		solid = link(alien ? alienVertex : cityVertex, "#version 300 es\nvoid main(){}");
		if (!nearest || !fallen || !solid)
			return false;
		if (!alien)
		{
			veil = link(cityVertex, ruinDepths);
			if (!veil)
				return false;
			glUseProgram(veil);
			glUniform1i(glGetUniformLocation(veil, "models"), 4);
			glUniform1i(glGetUniformLocation(veil, "dryness"), 3);
		}
#endif
		glUseProgram(program);
		glEnable(GL_DEPTH_TEST);
		glFrontFace(GL_CW);
		geometry(mesh, compact);
#ifdef CITY_DEPTH
		glUniform1i(uniform("gone"), 8);
		glUniform1i(uniform("toronto"), 14);
		glUniform1i(uniform("ruinDepth"), 15);
		glUniform1i(uniform("dryness"), 3);
		for (auto p : {nearest, fallen, solid})
		{
			glUseProgram(p);
			glUniform1i(glGetUniformLocation(p, "models"), 4);
			glUniform1i(glGetUniformLocation(p, "sharedShapes"), compact);
			glUniform1i(glGetUniformLocation(p, p == nearest ? "gone" : "cells"), 8);
		}
		glUseProgram(program);
#endif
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
		sunFrame = frame;
		sunMap = textures[2];
		glBindTexture(GL_TEXTURE_2D, sunMap);
		glActiveTexture(GL_TEXTURE0);
		return glGetError() == GL_NO_ERROR;
	}

	// Colour rows of the atlas.
	void ink(const CityMesh &mesh, int top, int rows)
	{
		auto indexed = colours;
		indexed.resize(256);
		indexed[0] = Colour{};
		std::vector<Colour> data(size_t(rows) * atlasWidth);
		const auto from = mesh.scene.atlas.begin() + size_t(top) * atlasWidth;
		for (size_t i = 0; i < data.size(); i++)
			data[i] = indexed[from[i]];
		// Raw projection distinguishes original sprite pixels from filled gaps.
		for (size_t t = 0; t < mesh.tiles.size(); t++)
			for (int y = 0; y < 49; y++)
			{
				const int row = int(t) / 32 * 64 + y + 8 - top;
				if (row < 0 || row >= rows)
					continue;
				for (int x = 0; x < 65; x++)
					data[row * atlasWidth + t % 32 * 80 + x + 8].a =
					    mesh.tiles[t].sprite[y * 65 + x] ? 255 : 0;
			}
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, top, atlasWidth, rows, GL_RGBA, GL_UNSIGNED_BYTE,
		                data.data());
	}

	// Whether the picture changed.
	bool paint(const CityMesh &mesh, const std::vector<Colour> &palette, bool dusk)
	{
		if (!mesh.scene.swatches.empty())
		{
			int shift = dusk ? 0 : 12;
			if (shift == swatchShift)
				return false;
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
			return true;
		}
		if (colours == palette)
			return false;
		if (colours.empty())
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, atlasWidth, atlasHeight, 0, GL_RGBA,
			             GL_UNSIGNED_BYTE, nullptr);
		colours = palette;
		ink(mesh, 0, atlasHeight);
		glGenerateMipmap(GL_TEXTURE_2D);
		return true;
	}
};

bool CityGL::render(const CityMesh &mesh, const CityCamera &camera, Vec2<int> size,
                    const std::vector<Colour> &palette, Colour *pixels, Settings settings)
{
	const auto [style, lighting, dusk, extra, light, map, focus, finish, opaque, gone, owner,
	            falling, faded, fades, outside] = settings;
	if (mesh.scene.swatches.empty() && mesh.scene.atlas.size() != atlasWidth * atlasHeight)
		return false;
	RestoreContext restore;
	if (!state)
		state = mksp<State>();
	auto &s = *state;
	if (!s.open() || (!s.program && !s.init(mesh, map != nullptr)) || !s.resize(size))
		return false;
#ifdef CITY_DEPTH
	// The clock moves the light a little each frame. Hold it until that would show.
	if (light)
		s.hold(*light);
	const auto parts = light ? s.reach(*light, camera, size) : std::vector<State::Area>{};
#endif
	if (map && s.city != &mesh)
		s.replace(mesh, *map);
	if (map && !s.prepareLight(*map))
		return false;
#ifdef CITY_DEPTH
	if (outside && s.toronto != outside && !s.settle(*outside))
		return false;
	const bool pierced = gone && s.pierce(*gone, *owner, *falling, faded), raised = s.raise();
#endif
	if (map && !s.castSun(camera, size, light))
		return false;
	glBindFramebuffer(GL_FRAMEBUFFER, s.frame);
	if (light && !s.beginLit(size))
		return false;
#ifdef CITY_DEPTH
	const bool painted = s.paint(mesh, palette, dusk);
	const bool same = s.seen(camera, size, focus, light, dusk) && !painted && !pierced && !raised;
#else
	s.paint(mesh, palette, dusk);
#endif
	bool upscale = style == CityMesh::Style::Upscaled;
	int mode = style == CityMesh::Style::Projection ? 1 : style == CityMesh::Style::Voxels ? 2 : 0;
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, upscale ? GL_LINEAR : GL_NEAREST);
	glViewport(0, 0, size.x, size.y);
	glUniform1i(s.uniform("flight"), 0);
	s.look(s.program, camera, size);
	glUniform1i(s.uniform("lighting"), lighting);
	glUniform1i(s.uniform("dusk"), dusk);
	glUniform1i(s.uniform("upscale"), upscale);
	glUniform1i(s.uniform("unpainted"), style == CityMesh::Style::Mesh);
	glUniform1i(s.uniform("style"), mode);
	glUniform1i(s.uniform("shadows"), mode ? 3 : 1);
	if (light)
		s.lightUniforms(*light, focus);
	else if (map)
		glUniform1i(s.uniform("nearbyCount"), 0);
#ifdef CITY_DEPTH
	s.scenery(camera, light, parts, same);
	if (gone && !falling->empty())
		s.fall(camera, *falling, *owner);
	// Start on the city while the objects are still being worked out.
	glFlush();
#else
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	s.draw(&camera, mode != 0);
#endif
	glBindVertexArray(0);
	if (extra)
	{
		(*extra)();
		glBindVertexArray(0);
		glActiveTexture(GL_TEXTURE0);
		glEnable(GL_DEPTH_TEST);
		glUseProgram(s.program);
	}
#ifdef CITY_DEPTH
	if (faded && !s.haze(camera, *fades, light))
		return false;
#endif
	if (light)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, s.frame);
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		(*finish)(s.targets);
		glEnable(GL_DEPTH_TEST);
		glActiveTexture(GL_TEXTURE0);
		glUseProgram(s.program);
	}
	if (opaque)
		return *opaque = s.present();
	return s.read(pixels);
}

void CityGL::nearby(unsigned program, const CityLight &light)
{
	constexpr size_t limit = 8;
	std::array<float, limit * 4> source{}, color{};
	std::array<float, limit * 3> tail{};
	const int count = int(std::min(limit, light.sources.size()));
	for (int i = 0; i < count; i++)
	{
		const auto &s = light.sources[i];
		for (int k = 0; k < 3; k++)
		{
			source[i * 4 + k] = s.position[k];
			color[i * 4 + k] = s.color[k];
			tail[i * 3 + k] = s.tail[k];
		}
		source[i * 4 + 3] = s.radius;
		color[i * 4 + 3] = s.power;
	}
	auto at = [program](const char *name) { return glGetUniformLocation(program, name); };
	glUniform1i(at("nearbyCount"), count);
	glUniform1f(at("nearbyRise"), CityLight::rise);
	glUniform4fv(at("nearbySource"), limit, source.data());
	glUniform4fv(at("nearbyColor"), limit, color.data());
	glUniform3fv(at("nearbyTail"), limit, tail.data());
}
} // namespace OpenApoc

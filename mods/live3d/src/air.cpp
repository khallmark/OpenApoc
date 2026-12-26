#include "air.h"
#include "explorergl.h"
#include "modelshaders.h"
#include <chrono>
#include <cmath>
#include <glm/geometric.hpp>

namespace OpenApoc
{
namespace
{
constexpr double pi = 3.141592653589793;
constexpr int GLOW = 8, SCENE = 10, CLOUDS = 13;
GLint at(GLuint program, const char *name) { return glGetUniformLocation(program, name); }

bool filled(const CityLightMap &map, Vec3<double> p)
{
	if (p.x < 0 || p.y < 0 || p.z < 0 || p.x >= 3200 || p.y >= 3200 || p.z >= 192)
		return false;
	return map.occupancy[size_t(p.z) / 8 * 160000 + size_t(p.y) / 8 * 400 + size_t(p.x) / 8];
}
} // namespace

bool Air::prepare()
{
	if (mirrors)
		return true;
	mirrors = ExplorerGL::link(screenVertex, mirrorFragment);
	glow = ExplorerGL::link(screenVertex, glowFragment);
	lines = ExplorerGL::link(lineVertex, lineFragment);
	if (!mirrors || !glow || !lines)
		return false;
	glUseProgram(mirrors);
	for (auto [name, unit] : {std::pair{"image", SCENE},
	                          {"normals", SCENE + 1},
	                          {"depthMap", SCENE + 2},
	                          {"cloudMap", CLOUDS}})
		glUniform1i(at(mirrors, name), unit);
	glUseProgram(glow);
	glUniform1i(at(glow, "image"), GLOW);
	glGenVertexArrays(1, &plain);
	glGenVertexArrays(1, &strip);
	glGenBuffers(1, &buffer);
	glBindVertexArray(strip);
	glBindBuffer(GL_ARRAY_BUFFER, buffer);
	for (int i = 0; i < 2; i++)
	{
		glEnableVertexAttribArray(i);
		glVertexAttribPointer(i, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
		                      reinterpret_cast<void *>(intptr_t(i * 8)));
	}
	glGenTextures(1, &glowPicture);
	glGenFramebuffers(1, &glowFrame);
	return glGetError() == GL_NO_ERROR;
}

double Air::random(double from, double to)
{
	return std::uniform_real_distribution<double>(from, to)(dice);
}

void Air::branch(Vec2<float> from, Vec2<float> way, int depth)
{
	auto p = from;
	for (int i = 0; i < 16; i++)
	{
		const auto q = p + Vec2<float>{way.x / 16 + way.y * random(-.5, .5) * .095, way.y / 16};
		channel.emplace_back(p, q);
		p = q;
		if (depth && (i == 4 || i == 10))
			branch(p, {way.y * (i == 4 ? .28f : -.24f), way.y * .32f}, depth - 1);
	}
}

// Pick a roof near the middle of the picture that nothing hides, and shape the bolt once
// so that it holds still while it fades.
void Air::strike(const CityCamera &camera, Vec2<int> size, const CityLightMap &map)
{
	hit = false;
	double best = -INFINITY;
	const auto way = camera.toward();
	for (const Vec3<double> roof : map.rooftops)
	{
		const auto p = camera.project(roof) / Vec2<double>(size);
		if (std::abs(p.x) > .42 || std::abs(p.y) > .34)
			continue;
		const double rank = random(0, 1) + roof.z / 120 - 2 * glm::length(p);
		if (rank <= best)
			continue;
		bool open = true;
		// Start past the cells of the roof itself.
		for (double d = 14; open && d < 460; d += 5)
		{
			const auto point = roof + Vec3<double>{0, 0, 9} + way * d;
			if (point.z >= 192)
				break;
			open = !filled(map, point);
		}
		if (!open)
			continue;
		best = rank;
		impact = roof;
		hit = true;
	}
	if (!hit)
		return;
	channel.clear();
	branch({0, 0}, {random(-.5, .5), -1}, 2);
	arcs.clear();
	for (int i = 0; i < 8; i++)
	{
		const double angle = (i + random(0, .5)) * pi / 4, length = random(9, 26);
		const Vec3<double> along{std::cos(angle), std::sin(angle), 0}, aside{-along.y, along.x, 0};
		auto &arc = arcs.emplace_back(1, impact);
		for (double r = 1; r < length; r += 1.3)
		{
			const auto p = impact + along * r + aside * random(-.9, .9) + Vec3<double>{0, 0, .45};
			if (!filled(map, p - Vec3<double>{0, 0, 2}))
				break;
			arc.push_back(p);
		}
	}
}

void Air::line(Vec2<float> from, Vec2<float> to, float width, float strength)
{
	const auto way = to - from;
	const float length = glm::length(way);
	if (length < .001f)
		return;
	const Vec2<float> side = Vec2<float>{-way.y, way.x} * (width / length);
	const Vertex corners[] = {{from + side, {1, strength}},
	                          {from - side, {-1, strength}},
	                          {to + side, {1, strength}},
	                          {to - side, {-1, strength}}};
	for (int i : {0, 1, 2, 2, 1, 3})
		vertices.push_back(corners[i]);
}

void Air::flush(Vec2<int> size, Vec3<float> color, bool add)
{
	glUseProgram(lines);
	glUniform2f(at(lines, "size"), size.x, size.y);
	glUniform3f(at(lines, "color"), color.x, color.y, color.z);
	glEnable(GL_BLEND);
	// Keep the alpha: it says where the city ends.
	glBlendFuncSeparate(GL_SRC_ALPHA, add ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
	glBindVertexArray(strip);
	glBindBuffer(GL_ARRAY_BUFFER, buffer);
	glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(),
	             GL_STREAM_DRAW);
	glDrawArrays(GL_TRIANGLES, 0, int(vertices.size()));
	glDisable(GL_BLEND);
	vertices.clear();
}

void Air::rain(Vec2<int> size, double time)
{
	const double w = size.x, h = size.y;
	for (int layer = 1; layer <= 3; layer++)
		for (int i = 1; i < w * h / (1200 * layer); i++)
		{
			const double y =
			    std::fmod(i * 139.71 + layer * 87 + time * 1000 * (.33 + .115 * layer), h + 30) -
			    15;
			const double x =
			    std::fmod(double(i) * i * 7.153 + layer * 131 + w + h - y * .235, w + 30) - 15;
			line({x, y}, {x - layer * 1.38, y + layer * 5.9}, 1, .052f * layer);
		}
	flush(size, {.73f, .855f, 1}, false);
}

void Air::bolt(const CityCamera &camera, Vec2<int> size, float flash)
{
	const auto screen = [&](Vec3<double> p)
	{ return Vec2<float>(camera.project(p) + Vec2<double>(size) * .5); };
	const auto p = screen(impact);
	const float height = float(size.y);
	for (const auto &[a, b] : channel)
		line(p + a * height, p + b * height, 7, .3f * flash);
	flush(size, {.47f, .62f, 1}, true);
	for (const auto &[a, b] : channel)
		line(p + a * height, p + b * height, 1.4f, flash);
	flush(size, {1, 1, 1}, false);

	const float power = std::sqrt(flash);
	const float radius = float(clamp(camera.scale * 7, 10., 64.));
	for (int i = 0; i < 24; i++)
	{
		const auto rim = [&](int k)
		{
			const double angle = k * pi / 12;
			return Vertex{p + radius * Vec2<float>{std::cos(angle), std::sin(angle)}, {1, power}};
		};
		vertices.push_back({p, {0, power}});
		vertices.push_back(rim(i));
		vertices.push_back(rim(i + 1));
	}
	for (const auto &arc : arcs)
		for (size_t i = 1; i < arc.size(); i++)
			line(screen(arc[i - 1]), screen(arc[i]), 1.5f, power);
	flush(size, {.6f, .9f, 1}, true);
}

// Light bleeds from what is bright. See bloom() in renderer.js.
bool Air::shine(Vec2<int> size, float strength)
{
	GLint target;
	glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &target);
	const Vec2<int> half{(size.x + 1) / 2, (size.y + 1) / 2};
	glActiveTexture(GL_TEXTURE0 + GLOW);
	glBindTexture(GL_TEXTURE_2D, glowPicture);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, glowFrame);
	if (half != glowSize)
	{
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, half.x, half.y, 0, GL_RGBA, GL_UNSIGNED_BYTE,
		             nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 4);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
			glTexParameteri(GL_TEXTURE_2D, axis, GL_CLAMP_TO_EDGE);
		glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
		                       glowPicture, 0);
		if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			return false;
		glowSize = half;
	}
	glBlitFramebuffer(0, 0, size.x, size.y, 0, 0, half.x, half.y, GL_COLOR_BUFFER_BIT, GL_LINEAR);
	glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target);
	glGenerateMipmap(GL_TEXTURE_2D);
	glUseProgram(glow);
	glUniform1f(at(glow, "strength"), strength);
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE_MINUS_DST_COLOR, GL_ONE);
	glBindVertexArray(plain);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glDisable(GL_BLEND);
	return true;
}

bool Air::draw(const std::array<unsigned, 3> &targets, const CityCamera &camera,
               const SceneFrame &frame, const CityLight &light, const CityLightMap &map,
               const std::function<bool()> &gates)
{
	if (!prepare())
		return false;
	using namespace std::chrono;
	static const auto start = steady_clock::now();
	const double time = duration<double>(steady_clock::now() - start).count();
	const Vec2<int> size{frame.city.width, frame.city.height};
	float flash = 0;
	if (frame.weather != Storm)
		next = 0;
	else
	{
		if (time >= next)
		{
			started = time;
			next = time + random(7, 15);
			strike(camera, size, map);
		}
		const double age = time - started;
		if (hit && age < 1.05)
			flash = age < .09 ? 1 : float(std::exp(-(age - .09) / .285));
	}

	// The craft bind textures of their own on some of these units.
	for (int i = 0; i < 3; i++)
	{
		glActiveTexture(GL_TEXTURE0 + SCENE + i);
		glBindTexture(GL_TEXTURE_2D, targets[i]);
	}
	const double yaw = camera.yaw * pi / 180, pitch = camera.pitch * pi / 180;
	glUseProgram(mirrors);
	glUniform3f(at(mirrors, "camera"), camera.center.x, camera.center.y, camera.center.z);
	glUniform3f(at(mirrors, "impact"), impact.x, impact.y, impact.z);
	glUniform1f(at(mirrors, "flash"), flash);
	glUniform1f(at(mirrors, "waterTime"), light.wet ? float(time) : -1);
	glUniform4f(at(mirrors, "basis"), std::cos(yaw), std::sin(yaw), std::sin(pitch),
	            std::cos(pitch));
	glUniform2f(at(mirrors, "scale"), 2 * camera.scale / size.x, 2 * camera.scale / size.y);
	glBindVertexArray(plain);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	if (light.night > 0 && !shine(size, light.night * (1 - flash * .72f)))
		return false;
	if (!gates())
		return false;
	if (light.wet)
		rain(size, time);
	if (flash > 0)
		bolt(camera, size, flash);
	return glGetError() == GL_NO_ERROR;
}
} // namespace OpenApoc

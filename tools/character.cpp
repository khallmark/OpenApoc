#include "character.h"
#include "charactershaders.h"
#include <algorithm>
#include <boost/property_tree/json_parser.hpp>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <png.h>
#include <tuple>
#include <webp/decode.h>

namespace OpenApoc
{
namespace
{
using Tree = boost::property_tree::ptree;
constexpr double rad = 3.14159265358979323846 / 180;
Vec2<double> pairOf(const Tree &array)
{
	if (array.size() != 2)
		throw std::runtime_error("Expected two coordinates");
	return {array.front().second.get_value<double>(), array.back().second.get_value<double>()};
}

struct Vertex
{
	Vec3<float> position{}, normal{};
	float paint[12]{};
};

// The three file types share the index list, but not the vertex layout.
std::vector<uint32_t> geometry(const std::string &path, const Tree &pose, int stride,
                               std::vector<Vertex> &v)
{
	std::ifstream in(path, std::ios::binary | std::ios::ate);
	in.exceptions(std::ios::failbit | std::ios::badbit);
	auto length = in.tellg();
	in.seekg(0);
	uint32_t count = pose.get<uint32_t>("count");
	if (stride != 3)
		in.read(reinterpret_cast<char *>(&count), 4);
	int64_t bytes = int64_t(length) - int64_t(in.tellg()) - int64_t(count) * stride * 4;
	if (!count || count > 2000000 || bytes <= 0 || bytes % 12 || bytes > 64000000)
		throw std::runtime_error("Invalid character mesh: " + path);
	std::vector<float> src(count * stride);
	in.read(reinterpret_cast<char *>(src.data()), src.size() * 4);
	std::vector<uint32_t> indices(bytes / 4);
	in.read(reinterpret_cast<char *>(indices.data()), bytes);
	const double base = pose.get<double>("base");
	v.resize(count);
	for (size_t i = 0; i < count; i++)
	{
		auto p = src.data() + i * stride;
		if (stride == 3)
			v[i].position =
			    Vec3<double>{p[0] * sqrt(2.), p[2] * 2.30940108 + base, p[1] * sqrt(2.)};
		else
		{
			v[i].position = {p[0], p[1], p[2]};
			std::copy_n(p + 3, stride - 3, v[i].paint);
		}
	}
	// Three computes in double precision, rounding each accumulated normal back
	// into its Float32BufferAttribute after every incident triangle.
	for (size_t i = 0; i < indices.size(); i += 3)
	{
		if (stride == 3)
			std::swap(indices[i], indices[i + 1]);
		auto &a = v.at(indices[i]), &b = v.at(indices[i + 1]), &c = v.at(indices[i + 2]);
		Vec3<double> mid = b.position;
		auto n = glm::cross(Vec3<double>(c.position) - mid, Vec3<double>(a.position) - mid);
		for (auto point : {&a, &b, &c})
			point->normal = Vec3<double>(point->normal) + n;
	}
	for (auto &point : v)
	{
		Vec3<double> n = point.normal;
		if (glm::dot(n, n) > 0)
			point.normal = glm::normalize(n);
	}
	return indices;
}
} // namespace

CharacterImage::CharacterImage(const std::string &path)
{
	if (path.substr(path.size() - 4) == ".png")
	{
		png_image image{};
		image.version = PNG_IMAGE_VERSION;
		if (!png_image_begin_read_from_file(&image, path.c_str()))
			throw std::runtime_error("Cannot read " + path);
		image.format = PNG_FORMAT_RGBA;
		width = image.width;
		height = image.height;
		pixels.resize(size_t(width) * height);
		if (!png_image_finish_read(&image, nullptr, pixels.data(), 0, nullptr))
			throw std::runtime_error(image.message);
	}
	else
	{
		std::ifstream in(path, std::ios::binary);
		std::vector<uint8_t> data(std::istreambuf_iterator<char>(in), {});
		if (!WebPGetInfo(data.data(), data.size(), &width, &height))
			throw std::runtime_error("Cannot read " + path);
		pixels.resize(size_t(width) * height);
		if (!WebPDecodeRGBAInto(data.data(), data.size(),
		                        reinterpret_cast<uint8_t *>(pixels.data()), pixels.size() * 4,
		                        width * 4))
			throw std::runtime_error("Invalid WebP: " + path);
	}
}

Character::Character(std::string directory) : root(directory + "/")
{
	Tree list;
	boost::property_tree::read_json(root + "catalog.json", list);
	for (auto &item : list)
	{
		auto key = item.second.get<std::string>("key");
		// Both eggs pulse against a single stationary sprite in the JS viewer.
		if (artwork(key) == "mwegg" && std::ifstream(root + "rigs/" + key + ".json"))
		{
			auto &idle = item.second.get_child("poses.Idle");
			item.second.put("clip.pulse", true);
			item.second.put("clip.length", 1);
			item.second.put("clip.size", idle.get<int>("size"));
			item.second.put_child("clip.extent", idle.get_child("extent"));
		}
		catalog.push_back({key, item.second});
	}
	RestoreContext restore;
	if (!open())
		throw std::runtime_error("Cannot open character renderer");
	hull = link(hullVS, hullFS);
	plate = link(plateVS, plateFS);
	if (!hull || !plate)
		throw std::runtime_error("Cannot link character shaders");
	glGenBuffers(1, &vertices);
	glGenBuffers(1, &indices);
	GLuint textures[2];
	glGenTextures(2, textures);
	for (int i : {1, 0})
	{
		glActiveTexture(GL_TEXTURE0 + i);
		glBindTexture(GL_TEXTURE_2D, textures[i]);
		for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
			glTexParameteri(GL_TEXTURE_2D, axis, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	}
	glEnable(GL_DEPTH_TEST);
	glDepthFunc(GL_LEQUAL);
}

std::string Character::artwork(const std::string &key)
{
	if (key == "chrys1" || key == "chrys2" || key == "mwegg1" || key == "mwegg2")
		return key.substr(0, key.size() - 1);
	return key;
}

void Character::load(const std::string &key, const std::string &pose, const std::string &surface)
{
	const auto &unit = catalog.get_child(key);
	bool cycle = pose == "Cycle", painted = surface == "Painted";
	sculpt = surface == "Sculpt";
	const auto &data = unit.get_child("poses." + (cycle ? "Idle" : pose));
	const auto &clip = cycle ? unit.get_child("clip") : data;
	frames = cycle ? clip.get<int>("length") : 0;
	bool pulse = clip.get<bool>("pulse", false);
	duration = pulse ? 2600 : clip.get<bool>("heavy", false) ? 1550 : std::max(950, frames * 115);
	cell = 2 * clip.get<int>("size");
	spriteExtent = pairOf(clip.get_child("extent"));
	extent = sculpt ? Vec2<double>{27, 29} : spriteExtent;
	ids.clear();
	offsets.clear();
	grid.clear();
	for (auto &o : data.get_child("offsets"))
		offsets.push_back(pairOf(o.second));
	for (auto &i : data.get_child("ids"))
		ids.push_back(i.second.get_value<int>());
	if (ids.empty())
		throw std::runtime_error("Missing character facings");
	if (auto samples = clip.get_child_optional("grid"))
	{
		for (auto &sample : *samples)
		{
			auto &points = grid.emplace_back();
			size_t i = 0;
			for (auto &point : sample.second)
				for (auto &v : point.second)
					points.at(i++) = v.second.get_value<double>();
			if (i != 81)
				throw std::runtime_error("Expected 27 control points");
		}
		if (int(grid.size()) != frames)
			throw std::runtime_error("Incomplete animation grid");
	}
	std::string model = root + data.get<std::string>("path");
	std::string rear;
	reference = (cycle && !pulse ? root + key + "-cycle" : model) + ".png";
	articulated = surface == "Articulated" || surface == "Standing";
	portrait = sculpt || (surface == "Articulated" && !cycle);
	portraitYaw = 0;
	artOffset = {67.5, 23.5};
	if (articulated)
	{
		if (cycle)
			extent = {28, 38};
		loadStudy(key, cycle ? clip.get<double>("swing", .44) : 0);
		if (portrait)
		{
			reference = root + artwork(key) + "-art.png";
			extent = {27, 29};
		}
		return;
	}
	if (sculpt)
	{
		model = root + artwork(key);
		reference = model + "-art.png";
		rear = model + "-back.webp";
		model += "-plate";
	}
	else if (painted)
		model = root + key + "-painted";
	std::vector<Vertex> points;
	auto faces = geometry(model + ".bin", data, sculpt ? 5 : painted ? 15 : 3, points);
	RestoreContext restore;
	if (!open())
		throw std::runtime_error("Cannot bind character renderer");
	GLuint program = sculpt ? plate : hull;
	glUseProgram(program);
	glDeleteVertexArrays(1, &vao);
	glGenVertexArrays(1, &vao);
	glBindVertexArray(vao);
	glBindBuffer(GL_ARRAY_BUFFER, vertices);
	glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(Vertex), points.data(), GL_STATIC_DRAW);
	auto attribute = [&](const char *name, int count, size_t offset)
	{
		auto loc = glGetAttribLocation(program, name);
		glEnableVertexAttribArray(loc);
		glVertexAttribPointer(loc, count, GL_FLOAT, GL_FALSE, sizeof(Vertex),
		                      reinterpret_cast<void *>(offset));
	};
	attribute("position", 3, offsetof(Vertex, position));
	attribute("normal", 3, offsetof(Vertex, normal));
	auto upload = [](int slot, const std::string &file)
	{
		CharacterImage atlas(file);
		glActiveTexture(GL_TEXTURE0 + slot);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, atlas.width, atlas.height, 0, GL_RGBA,
		             GL_UNSIGNED_BYTE, atlas.pixels.data());
		glGenerateMipmap(GL_TEXTURE_2D);
	};
	if (sculpt)
	{
		if (auto loc = glGetUniformLocation(plate, "rear"); loc >= 0)
		{
			glUniform1i(loc, 1);
			upload(1, rear);
		}
		attribute("uv", 2, offsetof(Vertex, paint));
		glEnable(GL_CULL_FACE);
	}
	else
	{
		glDisable(GL_CULL_FACE);
		attribute("confidence", 4, offsetof(Vertex, paint));
		attribute("frontSide", 4, offsetof(Vertex, paint) + 16);
		attribute("backSide", 4, offsetof(Vertex, paint) + 32);
		auto bounds = std::minmax_element(points.begin(), points.end(), [](auto &a, auto &b)
		                                  { return a.position.y < b.position.y; });
		auto uniform = [&](const char *s) { return glGetUniformLocation(hull, s); };
		glUniform1f(uniform("floorY"), bounds.first->position.y);
		glUniform1f(uniform("height"), bounds.second->position.y - bounds.first->position.y);
		glUniform1i(uniform("painted"), painted);
		glUniform1f(uniform("rig"), !cycle || pulse ? 0 : grid.empty() ? 1 : 2);
		glUniform1f(uniform("swing"), clip.get<double>("swing", 0));
		glUniform1f(uniform("gridScale"), .75 * data.get<double>("size"));
		glUniform2f(uniform("cells"), ids.size(), 2 * data.get<int>("size"));
	}
	upload(0, model + (sculpt || painted      ? ".webp"
	                   : surface == "Scale2x" ? "-4.png"
	                                          : "-neural.webp"));
	triangles = faces.size() / 3;
	// Three's wireframe draws all three edges, including shared edges.
	for (int i = 0; i < triangles; i++)
	{
		auto a = faces[i * 3], b = faces[i * 3 + 1], c = faces[i * 3 + 2];
		faces.insert(faces.end(), {a, b, b, c, c, a});
	}
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, faces.size() * 4, faces.data(), GL_STATIC_DRAW);
}

void Character::render(const CharacterView &view, Vec2<int> size, Colour *pixels)
{
	double angle = fmod(fmod(view.yaw, 360.) + 360., 360.);
	int n = ids.size(),
	    hi = (std::upper_bound(ids.begin(), ids.end(), angle / 45) - ids.begin()) % n,
	    lo = (hi + n - 1) % n;
	double fraction =
	    fmod(angle - ids[lo] * 45 + 360., 360.) / (((ids[hi] - ids[lo] + 7) % 8 + 1) * 45);
	nearest = fraction < .5 ? lo : hi;
	scale = view.zoom * std::min(size.x / extent.x, size.y / extent.y) * .5;
	auto uniform = [&](const char *s) { return glGetUniformLocation(sculpt ? plate : hull, s); };
	double polar = (90 - view.pitch) * rad, radius = 400 * sin(polar);
	glm::dvec3 eye(radius * sin(angle * rad), 400 * cos(polar), radius * cos(angle * rad));
	auto transform = glm::lookAt(eye, glm::dvec3(0), glm::dvec3(0, 1, 0));
	double w = size.x / (scale * 2), h = size.y / (scale * 2);
	glm::mat4 projection = glm::ortho(-w, w, -h, h, .1, 1000.);
	if (articulated)
		return drawStudy(view, size, transform, projection, pixels);
	RestoreContext restore;
	if (!open() || !resize(size, 4))
		throw std::runtime_error("Cannot prepare character frame");
	glm::mat4 camera = transform;
	glUniformMatrix4fv(uniform("projectionMatrix"), 1, GL_FALSE, glm::value_ptr(projection));
	glUniformMatrix4fv(uniform("modelViewMatrix"), 1, GL_FALSE, glm::value_ptr(camera));
	if (sculpt)
	{
		glUniformMatrix3fv(uniform("normalMatrix"), 1, GL_FALSE, glm::value_ptr(glm::mat3(camera)));
		glUniform1i(uniform("mode"), view.mode);
	}
	else
	{
		glUniform3f(uniform("cameraPosition"), eye.x, eye.y, eye.z);
		glUniform1f(uniform("mode"), view.mode);
		for (auto [name, slot] : {std::make_pair("a", lo), std::make_pair("b", hi)})
		{
			int id = ids[slot];
			auto o = offsets.at(id);
			glUniform4f(uniform(name), sin(id * 45 * rad), cos(id * 45 * rad), o.x, o.y);
		}
		glUniform2f(uniform("slots"), lo, hi);
		glUniform1f(uniform("blend"), glm::smoothstep(.22, .78, fraction));
		glUniform1f(uniform("phase"), view.clock * 360 * rad);
		if (!grid.empty())
		{
			double time = view.clock * frames, t = time - floor(time);
			int k = int(floor(time)) % frames;
			const auto &a = grid[(k + frames - 1) % frames], &b = grid[k],
			           &c = grid[(k + 1) % frames], &d = grid[(k + 2) % frames];
			float sampled[81];
			for (int i = 0; i < 81; i++)
			{
				double start = (c[i] - a[i]) * .5, end = (d[i] - b[i]) * .5, delta = c[i] - b[i];
				sampled[i] = b[i] + start * t + (3 * delta - 2 * start - end) * t * t +
				             (-2 * delta + start + end) * t * t * t;
			}
			glUniform3fv(uniform("grid"), 27, sampled);
		}
	}
	glViewport(0, 0, size.x, size.y);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	if (view.mode == 2)
		glDrawElements(GL_LINES, triangles * 6, GL_UNSIGNED_INT,
		               reinterpret_cast<void *>(size_t(triangles) * 12));
	else
		glDrawElements(GL_TRIANGLES, triangles * 3, GL_UNSIGNED_INT, nullptr);
	if (!read(pixels))
		throw std::runtime_error("Character readback failed");
}

int characterFrames(const std::string &root)
{
	Character model(root);
	std::string key, pose, surface;
	std::tuple<std::string, std::string, std::string> loaded;
	CharacterView view;
	Vec2<int> size;
	while (std::cin >> key >> pose >> surface >> view.yaw >> view.pitch >> view.zoom >>
	       view.clock >> view.mode >> size.x >> size.y)
	{
		if (size.x < 1 || size.y < 1 || size.x > 4096 || size.y > 4096 || view.clock < 0 ||
		    view.clock > 1)
			return 1;
		if (loaded != std::tie(key, pose, surface))
		{
			model.load(key, pose, surface);
			loaded = std::tie(key, pose, surface);
		}
		std::vector<Colour> pixels(size.x * size.y);
		model.render(view, size, pixels.data());
		std::cout.write(reinterpret_cast<char *>(pixels.data()), pixels.size() * 4);
	}
	return !std::cin.eof();
}
} // namespace OpenApoc

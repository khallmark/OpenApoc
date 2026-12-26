#include "fleet.h"
#include "burning.h"
#include "citygl.h"
#include "explorergl.h"
#include "levels.h"
#include "modelshaders.h"
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <sstream>
#include <string_view>

namespace OpenApoc
{
namespace
{
// Texture units left free by the city pass, which keeps its sun map on 2.
constexpr int SUN = 2, BASE = 11, SURFACE = 12, BUMPS = 15;
constexpr int SMALL_PICTURE = 128;
constexpr int CLOSE_MODELS = 8;

// The shapes of light. Jet is one unit long and points along -Z from the origin.
enum Shape
{
	Jet,
	Burst,
	Ball
};
constexpr const char *SHAPES[] = {"effect:flame", "effect:flash", "effect:shield"};
// The model shader takes this many lamps for one craft.
constexpr size_t LAMPS = 6;

GLint at(GLuint program, const char *name) { return glGetUniformLocation(program, name); }

// A colour of effects.js, as linear light.
glm::vec3 light(int color)
{
	const auto part = [color](int shift)
	{
		const float c = float(color >> shift & 255) / 255;
		return c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f);
	};
	return {part(16), part(8), part(0)};
}

// A white picture whose opacity is shade(u, v), both from 0 to 1.
template <typename Shade> GLuint picture(int width, int height, Shade shade)
{
	std::vector<uint8_t> pixels(size_t(width) * height * 4, 255);
	for (int y = 0, i = 3; y < height; y++)
		for (int x = 0; x < width; x++, i += 4)
			pixels[i] =
			    uint8_t(255 * glm::clamp(shade((x + .5f) / width, (y + .5f) / height), 0.f, 1.f));
	GLuint texture;
	glGenTextures(1, &texture);
	glActiveTexture(GL_TEXTURE0 + BASE);
	glBindTexture(GL_TEXTURE_2D, texture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
	             pixels.data());
	glGenerateMipmap(GL_TEXTURE_2D);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
		glTexParameteri(GL_TEXTURE_2D, axis, GL_CLAMP_TO_EDGE);
	return texture;
}

// Eight floats a vertex: position, normal and texture coordinates.
GLuint upload(const std::vector<float> &vertices, const std::vector<uint32_t> &indices)
{
	GLuint mesh, buffers[2];
	glGenVertexArrays(1, &mesh);
	glBindVertexArray(mesh);
	glGenBuffers(2, buffers);
	glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
	glBufferData(GL_ARRAY_BUFFER, vertices.size() * 4, vertices.data(), GL_STATIC_DRAW);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * 4, indices.data(), GL_STATIC_DRAW);
	for (int i = 0; i < 3; i++)
	{
		glEnableVertexAttribArray(i);
		glVertexAttribPointer(i, i < 2 ? 3 : 2, GL_FLOAT, GL_FALSE, 32,
		                      reinterpret_cast<void *>(intptr_t(i * 12)));
	}
	glBindVertexArray(0);
	return mesh;
}

void setCamera(GLuint program, const SceneFrame &frame, const CityCamera &camera,
               const CityLight *light)
{
	const double yaw = frame.yaw * City3D::pi / 180, pitch = frame.pitch * City3D::pi / 180;
	const auto toSun = light ? light->toSun : Vec3<float>{-1, .5, 1};
	const auto shadow = light ? light->shadow : Vec3<float>{0, 0, 0};
	glUseProgram(program);
	glUniform3f(at(program, "toSun"), toSun.x, toSun.y, toSun.z);
	glUniform1f(at(program, "evening"), light ? light->direction * light->direction : -1);
	glUniform3f(at(program, "localShadow"), shadow.x, shadow.y, shadow.z);
	glUniform3f(at(program, "center"), camera.center.x, camera.center.y, camera.center.z);
	glUniform4f(at(program, "angle"), cos(yaw), sin(yaw), sin(pitch), sqrt(2. / 3) * cos(pitch));
	glUniform2f(at(program, "scale"), 2 * frame.scale / frame.city.width,
	            2 * frame.scale / frame.city.height);
}
} // namespace

Ground::Ground(const CityMesh &mesh) : items(mesh.scene.instances), cells(10000)
{
	for (size_t i = 0; i < items.size(); i++)
	{
		const auto &item = items[i];
		const auto cell = [&](double v) { return clamp(int(std::floor(v / 32)), 0, 99); };
		for (int y = cell(item.center.y - item.radius); y <= cell(item.center.y + item.radius); y++)
			for (int x = cell(item.center.x - item.radius); x <= cell(item.center.x + item.radius);
			     x++)
				cells[y * 100 + x].push_back(int(i));
	}
}

std::optional<float> Ground::height(Vec3<double> point) const
{
	std::optional<float> best;
	if (point.x < 0 || point.y < 0 || point.x >= 3200 || point.y >= 3200)
		return best;
	for (int i : cells[int(point.y) / 32 * 100 + int(point.x) / 32])
	{
		const auto &item = items[i];
		// Into the shape's own axes, so that only the face that is hit needs turning.
		const auto flat =
		    City3D::turn(point.x - item.center.x, point.y - item.center.y, 4 - (item.rotation & 3));
		for (const auto &quad : item.model->quads)
			for (int j : {1, 2})
			{
				const auto &a = quad.points[0];
				const auto b = quad.points[j] - a, c = quad.points[j + 1] - a;
				const double area = b.x * c.y - b.y * c.x;
				const auto normal = glm::cross(b, c);
				// Steeper than a ramp is a kerb or a wall.
				if (std::abs(area) < 1e-6 || std::abs(area) < .7 * glm::length(normal))
					continue;
				const double x = flat.x - a.x, y = flat.y - a.y;
				const double u = (x * c.y - y * c.x) / area, v = (b.x * y - b.y * x) / area;
				if (u < -1e-6 || v < -1e-6 || u + v > 1 + 1e-6)
					continue;
				const double z = item.center.z + a.z + u * b.z + v * c.z;
				if (z > point.z - 12 && z < point.z + 10 && (!best || z > *best))
					best = float(z);
			}
	}
	return best;
}

Fleet::Fleet(const std::string &pack) : file(pack, std::ios::binary)
{
	std::string line;
	bool good = std::getline(file, line) && line == "OAL3";
	Model *model = nullptr;
	while (good && std::getline(file, line) && !line.empty())
	{
		std::istringstream row(line);
		std::string kind;
		row >> kind;
		if (kind == "model")
		{
			std::string key;
			row >> key;
			model = &models[key];
			*model = {};
			row >> model->vertices >> model->vertexCount >> model->indices >> model->indexCount >>
			    model->pixels >> model->size;
			good = model->vertices >= 0 && model->indices >= 0 && model->pixels >= 0 &&
			       model->vertexCount > 0 && model->vertexCount < 1 << 20 &&
			       model->indexCount > 0 && model->indexCount < 1 << 22 && model->size >= 0 &&
			       model->size <= 4096;
		}
		else if (kind == "part" && model)
		{
			Part p;
			float error = 0;
			row >> p.level >> error >> p.first >> p.count >> p.textured >> p.color[0] >>
			    p.color[1] >> p.color[2] >> p.metalRough[0] >> p.metalRough[1] >> p.glow[0] >>
			    p.glow[1] >> p.glow[2] >> p.works >> p.move;
			good = p.level >= 0 && p.level < 16 && p.move >= 0 &&
			       p.move <= int(model->moves.size()) && p.first >= 0 && p.count >= 0 &&
			       p.first + p.count <= model->indexCount;
			if (good && p.level)
			{
				model->errors.resize(std::max(model->errors.size(), size_t(p.level)), INFINITY);
				model->errors[p.level - 1] = error;
			}
			model->parts.push_back(p);
		}
		else if (kind == "slot" && model)
		{
			int number;
			Slot slot;
			row >> number >> slot.hidden;
			for (int i = 0; i < 16; i++)
				row >> glm::value_ptr(slot.place)[i];
			model->slots[number] = slot;
		}
		else if (kind == "move" && model)
		{
			std::string what;
			Move move;
			row >> what >> move.root >> move.radius;
			for (int i = 0; i < 16; i++)
				row >> glm::value_ptr(move.place)[i];
			move.kind = what == "flame"    ? Move::Flame
			            : what == "recoil" ? Move::Recoil
			            : what == "rotor"  ? Move::Rotor
			                               : Move::Fan;
			model->moves.push_back(move);
		}
		else if (kind == "size" && model)
			row >> model->low.x >> model->low.y >> model->low.z >> model->high.x >> model->high.y >>
			    model->high.z;
		else if ((kind == "end" || kind == "exhaust" || kind == "muzzle") && model)
		{
			glm::vec3 point;
			row >> point.x >> point.y >> point.z;
			if (kind == "exhaust")
				model->exhaust = point;
			else
				(kind == "end" ? model->ends : model->weapon.muzzles).push_back(point);
		}
		else if (kind == "weapon" && model)
		{
			std::string what;
			auto &weapon = model->weapon;
			row >> what >> weapon.size >> weapon.color.r >> weapon.color.g >> weapon.color.b;
			weapon.launcher = what == "launcher";
			weapon.beam = what == "beam";
		}
		else if (kind == "halo" && model)
		{
			Halo halo;
			row >> halo.center.x >> halo.center.y >> halo.center.z >> halo.radius >> halo.color.r >>
			    halo.color.g >> halo.color.b;
			model->halos.push_back(halo);
		}
		else if (kind == "opacity" && model)
			row >> model->opacity;
		else if (kind == "device" && model)
			row >> model->device >> model->deviceColor.r >> model->deviceColor.g >>
			    model->deviceColor.b;
		else
			good = false;
		good = good && bool(row);
	}
	start = file.tellg();
	for (auto shape : SHAPES)
		good = good && models.count(shape);
	if (!good || !file)
	{
		std::cerr << "Live 3D: no usable model pack at " << pack
		          << ", using the classic view. Make it with tools/bake_live3d.py\n";
		models.clear();
	}
}

bool Fleet::prepare()
{
	if (surface)
		return true;
	for (auto shape : SHAPES)
		if (!load(shape, models.at(shape)))
			return false;
	surface = ExplorerGL::link(modelVertex, modelFragment);
	flat = ExplorerGL::link(flatVertex, flatFragment);
	if (!surface || !flat)
		return false;
	glGenVertexArrays(1, &plain);
	makePictures();
	glUseProgram(surface);
	for (auto [name, unit] :
	     {std::pair{"sunDepth", SUN}, {"base", BASE}, {"surface", SURFACE}, {"bumps", BUMPS}})
		glUniform1i(at(surface, name), unit);
	glUniform3f(at(surface, "squash"), 1, 1, sqrt(2. / 3));
	glUniform1i(at(surface, "ortho"), 1);
	const glm::mat4 same(1);
	glUniformMatrix4fv(at(surface, "local"), 1, GL_FALSE, glm::value_ptr(same));
	glUseProgram(flat);
	glUniform1i(at(flat, "picture"), BASE);
	return glGetError() == GL_NO_ERROR;
}

// The pictures at the top of models/effects.js.
void Fleet::makePictures()
{
	using glm::smoothstep;
	const auto beyond = [](float a, float b, float x) { return 1 - smoothstep(a, b, x); };
	// Along v from the nozzle to the tip, narrowing, with a hot root.
	plume = picture(64, 128,
	                [&](float u, float v)
	                {
		                const float wide =
		                    .42f * std::pow(1 - v, .6f) * (.72f + .28f * smoothstep(0.f, .18f, v)) +
		                    .01f;
		                return beyond(.15f, 1, std::abs(u - .5f) / wide) * std::pow(1 - v, 1.2f) *
		                       smoothstep(0.f, .03f, v);
	                });
	spot = picture(64, 64, [&](float u, float v)
	               { return std::pow(beyond(0, 1, std::hypot(u - .5f, v - .5f) * 2), 1.5f); });
	// Rows of hexagons round a ball, faint inside and bright along the seams.
	net = picture(512, 256,
	              [&](float u, float v)
	              {
		              const float x = u * 28, y = v * 14 * 1.1547f;
		              float first = 1e9f, second = 1e9f;
		              const int row = int(std::floor(y / .866f));
		              for (int j = row - 1; j <= row + 2; j++)
			              for (int i = -1; i <= 1; i++)
			              {
				              const float shift = (j & 1) / 2.f;
				              const float far =
				                  std::hypot(std::round(x - shift) + i + shift - x, j * .866f - y);
				              second = std::min(second, std::max(first, far));
				              first = std::min(first, far);
			              }
		              return (.1f + .9f * beyond(.02f, .14f, second - first)) *
		                     smoothstep(0.f, .12f, v) * smoothstep(0.f, .12f, 1 - v);
	              });
}

float Fleet::flicker(int k) const
{
	const float time = float(std::fmod(seconds, 3600));
	return .5f + .25f * sin(time * 37 + k * 2.1f) + .15f * sin(time * 61 + k * 4.7f) +
	       .1f * sin(time * 97 + k);
}

float Fleet::breath() const
{
	const float wave = sin(float(std::fmod(seconds, 3600)) * 3.4f);
	return .5f + .5f * wave * wave * wave;
}

// Energy weapons breathe, dip as they discharge and gather again.
float Fleet::charge(float shot) const
{
	return (.12f + 1.15f * breath()) * glm::smoothstep(-.25f, .7f, shot) + 2.5f * exp(-shot * 9);
}

bool Fleet::load(const std::string &type, Model &model)
{
	if (model.mesh)
		return true;
	if (model.broken)
		return false;
	std::vector<float> vertices(size_t(model.vertexCount) * 8);
	std::vector<uint32_t> indices(model.indexCount);
	file.clear();
	file.seekg(start + model.vertices);
	file.read(reinterpret_cast<char *>(vertices.data()), vertices.size() * 4);
	file.seekg(start + model.indices);
	file.read(reinterpret_cast<char *>(indices.data()), indices.size() * 4);
	auto last = std::max_element(indices.begin(), indices.end());
	if (!file || *last >= uint32_t(model.vertexCount) ||
	    !loadPictures(model, model.small, SMALL_PICTURE))
	{
		model.broken = true;
		report("unreadable model " + type);
		return false;
	}
	for (size_t i = 1; i < vertices.size(); i += 8)
		model.lowest = std::min(model.lowest, vertices[i]);
	model.mesh = upload(vertices, indices);
	return true;
}

// Read each picture's levels from `limit` pixels down.
bool Fleet::loadPictures(Model &model, std::array<GLuint, 3> &to, int limit)
{
	if (!model.size)
		return true;
	int64_t offset = start + model.pixels;
	std::vector<char> pixels;
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glActiveTexture(GL_TEXTURE0 + BASE);
	glGenTextures(3, to.data());
	for (int i = 0; i < 3; i++)
	{
		glBindTexture(GL_TEXTURE_2D, to[i]);
		int level = 0;
		for (int side = i ? model.size / 2 : model.size; side; side /= 2)
		{
			const int64_t bytes = int64_t(side) * side * 3;
			if (side <= limit)
			{
				pixels.resize(bytes);
				file.seekg(offset);
				if (!file.read(pixels.data(), bytes))
					return false;
				glTexImage2D(GL_TEXTURE_2D, level++, i ? GL_RGB8 : GL_SRGB8, side, side, 0, GL_RGB,
				             GL_UNSIGNED_BYTE, pixels.data());
			}
			offset += bytes;
		}
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, level - 1);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	}
	glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
	return glGetError() == GL_NO_ERROR;
}

Fleet::Model *Fleet::find(const std::string &type)
{
	auto found = models.find(type);
	if (found == models.end())
	{
		report("no model of " + type);
		return nullptr;
	}
	return load(type, found->second) ? &found->second : nullptr;
}

void Fleet::report(const std::string &problem)
{
	if (reported.insert(problem).second)
		std::cerr << "Live 3D: " << problem << '\n';
}

// The floor under it is a plane: slopes along X and Y, and the height at the map's corner.
static glm::mat4 hullPose(const SceneObject &object, float lowest, const Ground &ground,
                          glm::vec3 &floor)
{
	// Library axes: X to port, Y up and the nose along Z. See craft.js.
	const float a = object.facing + float(City3D::pi), u = cos(a), v = sin(a);
	const float c = cos(object.bank), s = sin(object.bank);
	const float r = sqrt(1.5f);
	float z = object.position[2], pitch = object.pitch, under = object.shadow;
	floor = {0, 0, under};
	if (object.road)
	{
		// Stand on what is drawn below the front and the back.
		constexpr double reach = 6;
		const Vec3<double> middle{object.position[0], object.position[1], z},
		    ahead{-v * reach, u * reach, 0};
		const auto front = ground.height(middle + ahead), back = ground.height(middle - ahead),
		           here = ground.height(middle);
		if (front && back)
		{
			const float slope = (*front - *back) / float(2 * reach);
			under = (*front + *back) / 2;
			// Over a crest the middle carries the car.
			if (here)
				under = std::max(under, *here);
			pitch = std::atan2(slope / r, 1.f);
			floor = {-v * slope, u * slope, 0};
			floor.z = under - floor.x * object.position[0] - floor.y * object.position[1];
		}
		else if (here)
			floor.z = under = *here;
	}
	if (under >= 0)
		z = std::max(object.road ? 0.f : z, under + .4f - lowest * r);
	const float b = cos(pitch), t = sin(pitch);
	const glm::mat4 place(u * c - v * s * t, v * c + u * s * t, -s * b * r, 0, //
	                      u * s + v * c * t, v * s - u * c * t, c * b * r, 0,  //
	                      -v * b, u * b, t * r, 0,                             //
	                      object.position[0], object.position[1], z, 1);
	return place;
}

// Aim in socket space: this also removes the city's unequal vertical scale and the
// hull's bank. Ease back to the stowed position after the discharge.
static glm::mat4 aimed(const glm::mat4 &socket, const SceneFire &fire)
{
	const auto d = glm::inverse(socket) * glm::vec4(glm::make_vec3(fire.target), 1);
	const float weight = 1 - glm::smoothstep(.5f, 1.f, fire.mount->shot);
	return glm::rotate(socket, weight * std::atan2(d.x, d.z), glm::vec3(0, 1, 0));
}

// The pack stores tips in mount space. Move them with the gun, not its cradle. A
// saddle gun recoils at the origin; a turret gun also pitches around its trunnion.
glm::mat4 Fleet::barrelPose(const glm::mat4 &place, const Model &model, const SceneFire *fire,
                            float shot)
{
	for (const auto &motion : model.moves)
	{
		if (motion.kind != Move::Recoil)
			continue;
		auto gun = place * motion.place;
		if (fire && motion.place[3].y > 0)
		{
			const auto d = glm::inverse(gun) * glm::vec4(glm::make_vec3(fire->target), 1);
			const float angle = -std::atan2(d.y, std::hypot(d.x, d.z));
			gun =
			    glm::rotate(gun, angle * (1 - glm::smoothstep(.5f, 1.f, shot)), glm::vec3(1, 0, 0));
		}
		const float back = shot < .5f ? std::min(shot / .03f, 1.f) *
		                                    (1 - glm::smoothstep(.05f, .5f, shot)) *
		                                    model.weapon.size * .45f
		                              : 0;
		return glm::translate(gun, glm::vec3(0, 0, -back)) * glm::inverse(motion.place);
	}
	return place;
}

bool Fleet::muzzle(const SceneObject &object, const SceneFire &fire, const Ground &ground,
                   float *tip) const
{
	// Only metadata is needed, before the GL context is current.
	auto hull = models.find(object.type), item = models.find(fire.mount->type);
	if (hull == models.end() || item == models.end())
		return false;
	if (object.health < .5f)
		if (auto damaged = models.find(object.type + std::string(":damaged"));
		    damaged != models.end())
			hull = damaged;
	const auto slot = hull->second.slots.find(fire.mount->slot);
	const auto &tips = item->second.weapon.muzzles;
	if (slot == hull->second.slots.end() || slot->second.hidden || tips.empty())
		return false;
	glm::vec3 floor;
	const auto &body = hull->second;
	const auto place =
	    hullPose(object, body.mesh ? body.lowest : std::min(0.f, body.low.y), ground, floor);
	const auto gun = aimed(place * slot->second.place, fire);
	const auto at = barrelPose(gun, item->second, &fire, fire.mount->shot) *
	                glm::vec4(tips[fire.barrel % tips.size()], 1);
	std::copy_n(glm::value_ptr(at), 3, tip);
	return true;
}

// Put the hull and everything on its open mounts together. An item without a model or a
// socket fails the whole craft: a hull with the wrong equipment would be a lie.
bool Fleet::assemble(const SceneObject &object, double scale, const Ground &ground,
                     std::vector<Piece> &pieces, glm::vec3 &floor, const Fire &fire)
{
	auto hull = object.type ? find(object.type) : nullptr;
	// Few hulls have a damaged model.
	if (hull && object.health < .5f && models.count(object.type + std::string(":damaged")))
		if (auto damaged = find(object.type + std::string(":damaged")))
			hull = damaged;
	if (!hull)
		return false;
	auto &known = levels[object.id ? object.id : ""];
	known.first = frames;
	// The hull is mount -1. Another model on the same mount starts afresh.
	auto level = [&](const Model &model, int mount)
	{
		auto &[drawn, last] = known.second[mount];
		last = chooseLevel(model.errors, scale, object.id && drawn == &model ? last : -1);
		drawn = &model;
		return last;
	};
	const auto place = hullPose(object, hull->lowest, ground, floor);
	const auto before = pieces.size();
	const float burner = object.burner, thrust = std::max(object.thrust, burner);
	pieces.push_back({hull, place, level(*hull, -1), thrust, burner, INFINITY});
	for (int i = 0; i < object.mountCount; i++)
	{
		if (object.mounts[i].slot < 0)
			continue;
		auto slot = hull->slots.find(object.mounts[i].slot);
		if (slot != hull->slots.end() && slot->second.hidden)
			continue;
		if (slot == hull->slots.end())
			report(object.type + std::string(" has no mount ") +
			       std::to_string(object.mounts[i].slot));
		auto item = slot != hull->slots.end() ? find(object.mounts[i].type) : nullptr;
		if (!item)
		{
			pieces.resize(before);
			return false;
		}
		const float shot = object.mounts[i].shot;
		pieces.push_back({item, place * slot->second.place, level(*item, i), thrust, burner,
		                  shot < 0 ? INFINITY : shot});
		if (auto found = fire.find(&object.mounts[i]); found != fire.end())
		{
			auto &piece = pieces.back();
			piece.fire = found->second;
			piece.place = aimed(piece.place, *piece.fire);
		}
	}
	return true;
}

// See createEffects() in models/effects.js. The game has no moment of a jump and no use
// for the missile evasion matrix, so their looks are not here.
void Fleet::work(const SceneObject &object, const std::vector<Piece> &pieces, size_t first,
                 Craft &craft)
{
	const auto &hull = pieces[first];
	const float throttle = hull.thrust, burner = hull.burner,
	            time = float(std::fmod(seconds, 3600));
	const auto add = [&](int shape, GLuint picture, const glm::mat4 &place, glm::vec3 color,
	                     float power, float strength)
	{
		if (strength > .004f)
			glows.push_back({shape, picture, place, color * power, std::min(strength, 1.f)});
	};
	const auto move = [](const glm::mat4 &place, glm::vec3 by)
	{ return glm::translate(place, by); };
	const auto size = [](const glm::mat4 &place, glm::vec3 by) { return glm::scale(place, by); };
	// Lamps are in the space with equal axes that the shader's light uses. It has the
	// scale of the library.
	const auto shine = [&](const glm::mat4 &place, glm::vec3 color, float reach, float power)
	{
		const auto at = glm::vec3(place[3]) * glm::vec3(1, 1, sqrt(2.f / 3));
		if (power > .01f)
			craft.lamps.push_back({at, reach, color * power});
	};
	const auto turnedBack = [](const glm::mat4 &place)
	{ return glm::rotate(place, float(City3D::pi), glm::vec3(0, 1, 0)); };
	const auto burn = [&](const glm::mat4 &nozzle, float r, int k)
	{
		static const auto blue = light(0x58a8ff), orange = light(0xff7208);
		if (throttle <= 0)
			return;
		const float wave = flicker(k);
		const float length = r * (2 + 11 * throttle - 5 * burner) * (.9f + .2f * wave);
		const float wide = r * (3.7f + .5f * wave);
		const auto color = glm::mix(blue, orange, .85f * burner);
		add(Jet, plume, size(nozzle, {r * 1.7f, r * 1.7f, length}), blue, 1.6f + .8f * throttle,
		    .25f + .65f * throttle - .35f * burner);
		add(Jet, plume, size(nozzle, {wide, wide, r * (6 + 22 * burner) * (.88f + .24f * wave)}),
		    orange, 1.3f, .8f * burner);
		add(Burst, spot, size(nozzle, glm::vec3(r * (1.6f + 1.8f * burner))), color, 1.5f,
		    .15f + .3f * throttle + .25f * burner);
		shine(move(nozzle, {0, 0, -3 * r}), color, r * 26,
		      r * r * (10 + 50 * throttle + 170 * burner) * (.8f + .4f * wave));
	};

	// The craft's own axes: its size with what it carries, and its outermost points.
	const auto home = glm::inverse(hull.place);
	glm::vec3 low(INFINITY), high(-INFINITY);
	const glm::vec3 ways[] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
	std::array<glm::vec3, 4> ends;
	ends.fill(glm::vec3(0));
	std::array<float, 4> far;
	far.fill(-INFINITY);
	for (size_t i = first; i < pieces.size(); i++)
	{
		const auto &piece = pieces[i];
		const auto &model = *piece.model;
		const auto fitted = home * piece.place;
		for (int corner = 0; corner < 8; corner++)
		{
			const glm::vec3 p(corner & 1 ? model.high.x : model.low.x,
			                  corner & 2 ? model.high.y : model.low.y,
			                  corner & 4 ? model.high.z : model.low.z);
			const glm::vec3 q(fitted * glm::vec4(p, 1));
			low = glm::min(low, q);
			high = glm::max(high, q);
		}
		for (size_t k = 0; k < model.ends.size() && k < ends.size(); k++)
		{
			const glm::vec3 q(fitted * glm::vec4(model.ends[k], 1));
			if (glm::dot(q, ways[k]) > far[k])
			{
				far[k] = glm::dot(q, ways[k]);
				ends[k] = q;
			}
		}

		// The soft flame starts at the mouth of the nozzle, a little inside.
		for (size_t k = 0; k < model.moves.size(); k++)
			if (const auto &m = model.moves[k]; m.kind == Move::Flame)
				burn(move(piece.place * m.place, {0, 0, m.root * 1.3f}), m.radius * 1.3f,
				     int(k) + 1);
		for (const auto &halo : model.halos)
			add(Burst, spot, size(move(piece.place, halo.center), glm::vec3(halo.radius)),
			    halo.color, 1, .3f * charge(piece.shot));
		const auto &weapon = model.weapon;
		const float life = weapon.launcher ? .45f : weapon.beam ? .22f : .12f;
		if (weapon.muzzles.empty() || piece.shot >= life)
			continue;
		const float a = std::pow(1 - piece.shot / life, 1.4f);
		const auto barrels = weapon.muzzles.size();
		const auto count = piece.fire ? std::min<size_t>(barrels, piece.fire->rounds) : barrels;
		const auto gun = barrelPose(piece.place, model, piece.fire, piece.shot);
		for (size_t i = 0; i < count; i++)
		{
			const auto barrel = (i + (piece.fire ? piece.fire->barrel : 0)) % barrels;
			const auto tip = move(gun, weapon.muzzles[barrel]);
			shine(move(tip, {0, 0, weapon.size}), weapon.color, weapon.size * 16,
			      a * weapon.size * weapon.size * 90 / count);
			add(Burst, spot,
			    size(tip,
			         glm::vec3(weapon.size * (weapon.launcher ? 1.6f - .7f * a : .7f + .6f * a))),
			    weapon.color, 1.3f, a);
			add(Jet, plume,
			    size(turnedBack(tip), glm::vec3(.7f, .7f, weapon.beam ? 7.f : 3.2f) * weapon.size),
			    weapon.color, 1.3f, a);
		}
	}
	const auto middle = (low + high) * .5f, half = (high - low) * .5f;
	const float across = glm::length(half);

	if (object.shield > 0 || object.hit > 0)
		add(Ball, net,
		    size(move(hull.place, middle), glm::max(half * 1.28f, glm::vec3(across * .42f))),
		    light(0x3c9cff), .9f + 1.6f * object.hit,
		    object.shield * (.15f + .08f * breath()) + object.hit * .6f);

	// Two items of one kind share their place, so they show once.
	std::vector<const Model *> seen;
	for (int i = 0; i < object.mountCount; i++)
	{
		const auto &mount = object.mounts[i];
		auto found = models.find(mount.type);
		if (found == models.end())
			continue;
		const auto &item = found->second;
		if (mount.slot >= 0)
		{
			// The hull hides this engine; its fire leaves by the craft's nozzle.
			auto slot = hull.model->slots.find(mount.slot);
			float radius = 0;
			for (const auto &m : item.moves)
				if (m.kind == Move::Flame)
					radius = std::max(radius, m.radius);
			if (hull.model->exhaust && slot != hull.model->slots.end() && slot->second.hidden &&
			    radius > 0)
				burn(move(hull.place, *hull.model->exhaust), radius * 1.3f, 1);
			continue;
		}
		if (item.device.empty() ||
		    std::any_of(
		        seen.begin(), seen.end(), [&](auto other)
		        { return other->device == item.device && other->deviceColor == item.deviceColor; }))
			continue;
		seen.push_back(&item);
		if (item.device == "lamps")
		{
			// Two short flashes, then dark, like the lamps of an aircraft.
			float flash = 0;
			for (float when : {.1f, .34f})
				flash = std::max(flash,
				                 exp(-std::pow((std::fmod(time + 1.1f, 1.5f) - when) / .07f, 2.f)));
			for (int k = 0; k < 3; k++)
				add(Burst, spot, size(move(hull.place, ends[k]), glm::vec3(.35f + across * .07f)),
				    item.deviceColor, 1.6f, .12f + .88f * flash);
		}
		else if (item.device == "sight" && object.aiming)
		{
			// A thin beam that searches ahead of the nose.
			const auto nose = move(hull.place, ends[3]);
			const auto swing =
			    glm::rotate(glm::rotate(nose, .1f * sin(time * 1.7f), glm::vec3(1, 0, 0)),
			                float(City3D::pi) + .22f * sin(time * 1.1f), glm::vec3(0, 1, 0));
			const float wide = .12f + across * .02f;
			add(Jet, plume, size(swing, {wide, wide, 2 + across * 2.2f}), item.deviceColor, 1.4f,
			    .55f + .25f * breath());
			add(Burst, spot, size(nose, glm::vec3(.3f + across * .06f)), item.deviceColor, 1.2f,
			    .4f + .4f * breath());
		}
	}
	std::sort(craft.lamps.begin(), craft.lamps.end(), [](const Lamp &a, const Lamp &b)
	          { return a.color.r + a.color.g + a.color.b > b.color.r + b.color.g + b.color.b; });
	if (craft.lamps.size() > LAMPS)
		craft.lamps.resize(LAMPS);
}

// See pose() in models/effects.js.
std::optional<glm::mat4> Fleet::placed(const Piece &piece, const Part &part) const
{
	if (!part.move)
		return piece.place;
	const auto &move = piece.model->moves[part.move - 1];
	const auto at = piece.place * move.place;
	const float time = float(std::fmod(seconds, 3600));
	if (move.kind == Move::Recoil)
		return barrelPose(piece.place, *piece.model, piece.fire, piece.shot) * move.place;
	if (move.kind == Move::Rotor)
	{
		const float step = glm::smoothstep(.12f, .30f, piece.shot) * float(City3D::pi / 3);
		return glm::rotate(barrelPose(piece.place, *piece.model, piece.fire, piece.shot) *
		                       move.place,
		                   step, glm::vec3(0, 0, 1));
	}
	if (move.kind == Move::Fan)
		// One turn a second. A blade is one of many, so faster would seem to turn back.
		return piece.thrust > 0 ? glm::rotate(at, time * 2 * float(City3D::pi), glm::vec3(0, 0, 1))
		                        : at;
	if (piece.thrust <= .12f)
		return {};
	const float wave = flicker(part.move);
	const float length =
	                std::max(.05f, .75f * piece.thrust * (.9f + .2f * wave) + .45f * piece.burner),
	            width = .55f + .3f * piece.thrust;
	return glm::scale(glm::translate(at, glm::vec3(0, 0, move.root * (1 - length))),
	                  glm::vec3(width, width, length));
}

void Fleet::setLamps(const Craft &craft)
{
	std::array<glm::vec4, LAMPS> places;
	std::array<glm::vec3, LAMPS> colors;
	for (size_t i = 0; i < craft.lamps.size(); i++)
	{
		places[i] = glm::vec4(craft.lamps[i].at, craft.lamps[i].reach);
		colors[i] = craft.lamps[i].color;
	}
	const auto count = GLsizei(craft.lamps.size());
	glUniform1i(at(surface, "lampCount"), count);
	if (count)
	{
		glUniform4fv(at(surface, "lamps"), count, glm::value_ptr(places[0]));
		glUniform3fv(at(surface, "lampColors"), count, glm::value_ptr(colors[0]));
	}
}

void Fleet::drawModel(const Piece &piece, double scale, float opacity)
{
	auto &model = *piece.model;
	auto *textures = &model.small;
	// At this size the small picture would blur.
	if (scale > 3 && model.size > SMALL_PICTURE)
	{
		if (!model.full[0] && !loadPictures(model, model.full, model.size))
		{
			glDeleteTextures(3, model.full.data());
			model.full = {};
		}
		if (model.full[0])
		{
			model.lastClose = frames;
			textures = &model.full;
		}
	}
	const int units[] = {BASE, SURFACE, BUMPS};
	for (int i = 0; i < 3; i++)
	{
		glActiveTexture(GL_TEXTURE0 + units[i]);
		glBindTexture(GL_TEXTURE_2D, (*textures)[i]);
	}
	glBindVertexArray(model.mesh);
	const float working = model.weapon.muzzles.empty()
	                          ? .3f + .7f * piece.thrust + .5f * piece.burner
	                          : charge(piece.shot);
	for (const auto &part : model.parts)
	{
		if (part.level != piece.level)
			continue;
		const auto place = placed(piece, part);
		if (!place)
			continue;
		const glm::mat3 upright(
		    glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, sqrt(2.f / 3))) *
		    glm::mat3(*place));
		glUniformMatrix4fv(at(surface, "place"), 1, GL_FALSE, glm::value_ptr(*place));
		glUniformMatrix3fv(at(surface, "upright"), 1, GL_FALSE, glm::value_ptr(upright));
		glUniform4f(at(surface, "color"), part.color[0], part.color[1], part.color[2], opacity);
		glUniform2fv(at(surface, "metalRough"), 1, part.metalRough);
		const float bright = part.works ? working : 1;
		glUniform3f(at(surface, "glow"), part.glow[0] * bright, part.glow[1] * bright,
		            part.glow[2] * bright);
		glUniform1i(at(surface, "textured"), part.textured);
		glUniform1i(at(surface, "bumpy"), part.textured);
		glDrawElements(GL_TRIANGLES, part.count, GL_UNSIGNED_INT,
		               reinterpret_cast<void *>(intptr_t(part.first) * 4));
	}
}

void Fleet::drawGlows()
{
	glUseProgram(surface);
	glUniform1i(at(surface, "lampCount"), 0);
	glUniform1i(at(surface, "added"), 1);
	glUniform1i(at(surface, "textured"), 1);
	glUniform1i(at(surface, "bumpy"), 0);
	glUniform2f(at(surface, "metalRough"), 0, 1);
	for (int unit : {SURFACE, BUMPS})
	{
		glActiveTexture(GL_TEXTURE0 + unit);
		glBindTexture(GL_TEXTURE_2D, 0);
	}
	glActiveTexture(GL_TEXTURE0 + BASE);
	glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE);
	for (const auto &glow : glows)
	{
		const auto &shape = models.at(SHAPES[glow.shape]);
		const glm::mat3 upright(glow.place);
		glBindVertexArray(shape.mesh);
		glBindTexture(GL_TEXTURE_2D, glow.picture);
		glUniformMatrix4fv(at(surface, "place"), 1, GL_FALSE, glm::value_ptr(glow.place));
		glUniformMatrix3fv(at(surface, "upright"), 1, GL_FALSE, glm::value_ptr(upright));
		glUniform4f(at(surface, "color"), 0, 0, 0, glow.strength);
		glUniform3fv(at(surface, "glow"), 1, glm::value_ptr(glow.color));
		glDrawElements(GL_TRIANGLES, shape.indexCount, GL_UNSIGNED_INT, nullptr);
	}
	glUniform1i(at(surface, "added"), 0);
}

bool Fleet::isWreckPlume(const SceneObject &object)
{
	return object.type && std::string_view(object.type) == "DOODAD_13_SMOKE_FUME";
}

void Fleet::drawPlume(const SceneObject &object, const SceneFrame &frame)
{
	const auto p = object.position;
	const float seed = Burning::source(p), surge = Burning::draft(seconds, seed);
	const float x = 2 * frame.scale / frame.city.width, y = 2 * frame.scale / frame.city.height;
	const auto origin = at(flat, "place"), rect = at(flat, "quad"), plume = at(flat, "plume");
	auto puff = [&](float dx, float dy, float dz, float r, int kind, float field, float alpha)
	{
		glm::mat4 place(1);
		place[3] = {p[0] + dx, p[1] + dy, p[2] + dz, 1};
		glUniformMatrix4fv(origin, 1, GL_FALSE, glm::value_ptr(place));
		glUniform4f(rect, -x * r, -y * r, 2 * x * r, 2 * y * r);
		glUniform3f(plume, float(kind), field, alpha);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	};
	// Smoke behind the bright gas. Each parcel fades at both ends of its path.
	Burning::Tongue tongues[5];
	for (int n = 0; n < 5; n++)
	{
		auto &f = tongues[n];
		f = Burning::tongue(seconds, seed, n, 10, surge);
		const float u = f.smoke;
		puff(f.x + 12 * u, f.y - 6 * u, 6 + 30 * u, 7 + 15 * u, 1, f.gas, 2 * u * (1 - u));
	}
	for (const auto &f : tongues)
	{
		const float k = f.spark;
		puff(f.x, f.y, .82f * f.size, f.size, 2, f.gas, .96f);
		puff(f.x + 6 * k, f.y, 6 + 18 * k, .85f, 3, 0, 4 * k * (1 - k));
	}
	glUniform3f(plume, 0, 0, 0);
}

void Fleet::drawSprite(const SceneObject &object, const SceneFrame &frame)
{
	const auto &sprite = object.sprite;
	auto &[texture, used] = pictures[sprite.key];
	glActiveTexture(GL_TEXTURE0 + BASE);
	if (!texture)
	{
		glGenTextures(1, &texture);
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, sprite.width, sprite.height, 0, GL_RGBA,
		             GL_UNSIGNED_BYTE, sprite.rgba);
		for (auto filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
			glTexParameteri(GL_TEXTURE_2D, filter, GL_NEAREST);
		for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
			glTexParameteri(GL_TEXTURE_2D, axis, GL_CLAMP_TO_EDGE);
	}
	glBindTexture(GL_TEXTURE_2D, texture);
	used = frames;
	glm::mat4 place(1);
	place[3] = {object.position[0], object.position[1], object.position[2], 1};
	const double zoom = frame.scale / sqrt(2.);
	const double x = 2 * zoom / frame.city.width, y = -2 * zoom / frame.city.height;
	glUniformMatrix4fv(at(flat, "place"), 1, GL_FALSE, glm::value_ptr(place));
	glUniform4f(at(flat, "quad"), sprite.x * x, sprite.y * y, sprite.width * x, sprite.height * y);
	glUniform4f(at(flat, "tint"), object.tint[0] / 255.f, object.tint[1] / 255.f,
	            object.tint[2] / 255.f, object.tint[3] / 255.f);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void Fleet::setLight(const SceneFrame &frame, const CityLight *light)
{
	// The fixed light of the viewer's city, or what craftLight() makes of the scene's. See
	// craft.js.
	Vec3<float> sun{-.539, .27, .798}, sunColor{1.8, 1.7, 1.55}, sky{.34, .4, .48},
	    ground{.12, .115, .11};
	if (light)
	{
		const auto linear = [](Vec3<float> c)
		{ return Vec3<float>{std::pow(c.x, 2.2f), std::pow(c.y, 2.2f), std::pow(c.z, 2.2f)}; };
		sun = light->sun;
		sky = linear(light->sky);
		sunColor = linear(light->sky + light->sunColor) - sky;
		ground = sky * .38f + Vec3<float>{.075, .058, .036} * light->night;
		CityGL::nearby(surface, *light);
	}
	else
		glUniform1i(at(surface, "nearbyCount"), 0);
	for (auto [name, value] :
	     {std::pair{"sun", sun}, {"sunColor", sunColor}, {"sky", sky}, {"ground", ground}})
		glUniform3f(at(surface, name), value.x, value.y, value.z);
	glUniform1i(at(surface, "staged"), light != nullptr);
	glUniform1i(at(surface, "dusk"), !light && frame.city.dusk);
	glUniform1f(at(surface, "night"), light ? light->night : 0);
	glUniform1f(at(surface, "wet"), light && light->wet);
	glUniform3f(at(surface, "focus"), frame.center[0], frame.center[1], frame.center[2]);
}

bool Fleet::draw(SceneFrame &frame, const CityCamera &camera, const CityLight *light,
                 const Ground &ground, const Fire &fire)
{
	if (!prepare())
		return false;
	++frames;
	seconds = frame.seconds;
	std::vector<Piece> pieces;
	std::vector<Craft> crafts;
	glows.clear();
	std::vector<const SceneObject *> sprites;
	gates.clear();
	for (int i = 0; i < frame.objectCount; i++)
	{
		auto &object = frame.objects[i];
		// The fixed light has no pass over the finished city, so there a gate keeps its picture.
		if (light && isGate(object) && findGate())
		{
			object.drawn = DrawnModel;
			gates.push_back(&object);
			continue;
		}
		glm::vec3 floor;
		const auto first = pieces.size();
		if (!isGate(object) && !isWreckPlume(object) &&
		    assemble(object, frame.scale, ground, pieces, floor, fire))
		{
			object.drawn = DrawnModel;
			if (object.shadow < 0 && !object.road)
				floor.z = NAN;
			auto &craft =
			    crafts.emplace_back(Craft{pieces.size(), floor, object.tint[3] / 255.f, {}});
			// What works on it would tell the player what it carries.
			if (object.mountCount >= 0)
				work(object, pieces, first, craft);
		}
		else if (object.sprite.rgba)
		{
			object.drawn = DrawnSprite;
			sprites.push_back(&object);
		}
	}

	setCamera(surface, frame, camera, light);
	setLight(frame, light);
	const double yaw = frame.yaw * City3D::pi / 180, pitch = frame.pitch * City3D::pi / 180;
	glUniform3f(at(surface, "eye"), cos(yaw) * cos(pitch), sin(yaw) * cos(pitch), sin(pitch));
	glDisable(GL_CULL_FACE);
	const auto drawCraft = [&](size_t index)
	{
		const auto &craft = crafts[index];
		for (size_t i = index ? crafts[index - 1].end : 0; i < craft.end; i++)
			drawModel(pieces[i], frame.scale, craft.opacity);
	};
	for (size_t i = 0; i < crafts.size(); i++)
		if (crafts[i].opacity >= 1)
		{
			setLamps(crafts[i]);
			drawCraft(i);
		}

	// Shadows and pictures leave the shapes below them as they are.
	const GLenum colourOnly[] = {GL_COLOR_ATTACHMENT0, GL_NONE};
	if (light)
		glDrawBuffers(2, colourOnly);
	setCamera(flat, frame, camera, light);
	glUniform1i(at(flat, "sprite"), 0);
	glUniform4f(at(flat, "tint"), 0, 0, 0,
	            light             ? .42f - .2f * light->night
	            : frame.city.dusk ? .25f
	                              : .38f);
	glEnable(GL_BLEND);
	glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glDepthMask(GL_FALSE);
	// Darken each pixel of the ground once, however many triangles fall on it.
	glClear(GL_STENCIL_BUFFER_BIT);
	glEnable(GL_STENCIL_TEST);
	glStencilFunc(GL_EQUAL, 0, 255);
	glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
	size_t next = 0;
	for (const auto &craft : crafts)
	{
		const auto floor = craft.floor;
		glUniform3fv(at(flat, "ground"), 1, glm::value_ptr(floor));
		for (; next < craft.end; next++)
		{
			const auto &piece = pieces[next];
			if (std::isnan(floor.z))
				continue;
			glBindVertexArray(piece.model->mesh);
			for (const auto &part : piece.model->parts)
			{
				if (part.level != piece.level ||
				    (part.move && piece.model->moves[part.move - 1].kind == Move::Flame))
					continue;
				glUniformMatrix4fv(at(flat, "place"), 1, GL_FALSE,
				                   glm::value_ptr(*placed(piece, part)));
				glDrawElements(GL_TRIANGLES, part.count, GL_UNSIGNED_INT,
				               reinterpret_cast<void *>(intptr_t(part.first) * 4));
			}
		}
	}
	glDisable(GL_STENCIL_TEST);

	// Cloaked craft show what is behind them, but not their own insides.
	glUseProgram(surface);
	for (size_t i = 0; i < crafts.size(); i++)
	{
		if (crafts[i].opacity >= 1)
			continue;
		setLamps(crafts[i]);
		glDepthMask(GL_TRUE);
		glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
		drawCraft(i);
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
		glDepthMask(GL_FALSE);
		glDepthFunc(GL_LEQUAL);
		drawCraft(i);
		glDepthFunc(GL_LESS);
	}

	glUseProgram(flat);
	glUniform1i(at(flat, "sprite"), 1);
	glBindVertexArray(plain);
	for (auto sprite : sprites)
		if (isWreckPlume(*sprite))
			drawPlume(*sprite, frame);
		else
			drawSprite(*sprite, frame);
	drawGlows();
	glDepthMask(GL_TRUE);
	glDisable(GL_BLEND);

	// Animations and palette changes leave pictures behind.
	for (auto it = pictures.begin(); it != pictures.end();)
	{
		if (frames - it->second.second > 300)
		{
			glDeleteTextures(1, &it->second.first);
			it = pictures.erase(it);
		}
		else
			++it;
	}
	for (auto it = levels.begin(); it != levels.end();)
		it = it->second.first == frames ? std::next(it) : levels.erase(it);
	std::vector<Model *> close;
	for (auto &[key, model] : models)
		if (model.full[0])
			close.push_back(&model);
	std::sort(close.begin(), close.end(),
	          [](auto a, auto b) { return a->lastClose > b->lastClose; });
	for (size_t i = CLOSE_MODELS; i < close.size(); i++)
		if (close[i]->lastClose != frames)
		{
			glDeleteTextures(3, close[i]->full.data());
			close[i]->full = {};
		}
	return glGetError() == GL_NO_ERROR;
}

// Only the caps placed by citymodules.cpp emit light. Keep the sheet out of
// the city's depth, shadow, picking and occupancy passes, even on a bend.
void Fleet::drawCurtain(const SceneFrame &frame, const CityCamera &camera,
                        const std::vector<City3D::Instance> &walls, const std::vector<int> &built)
{
	using Wall = City3D::Model::Wall;
	auto straight = find("curtain:straight"), bend = find("curtain:bend");
	if (!straight || !bend)
		return; // A pack from before the curtain.
	if (!curtain)
	{
		curtain = ExplorerGL::link(curtainVertex, curtainFragment);
		if (!curtain)
			return;
		glGenBuffers(1, &sections);
		glBindBuffer(GL_ARRAY_BUFFER, sections);
		for (auto model : {straight, bend})
		{
			glBindVertexArray(model->mesh);
			for (int slot : {3, 4})
			{
				glEnableVertexAttribArray(slot);
				glVertexAttribDivisor(slot, 1);
				glVertexAttribPointer(slot, slot == 3 ? 4 : 3, GL_FLOAT, GL_FALSE, 28,
				                      reinterpret_cast<void *>(slot == 3 ? 0 : 16));
			}
		}
	}
	std::vector<glm::vec3> ships;
	for (int i = 0; i < frame.objectCount; i++)
	{
		const auto &o = frame.objects[i];
		if (o.id && !o.road && o.tint[3] && o.drawn)
			ships.push_back(glm::make_vec3(o.position));
	}
	std::vector<std::array<float, 7>> rows[2];
	for (const auto &item : walls)
	{
		const auto wall = item.model->wall;
		const glm::vec3 p = item.center;
		const int cell = int(p.x / 32) + 100 * int(p.y / 32) + 10000 * int(p.z / 16);
		// A falling vent occupies three cells. Its mesh can outlive its cap until the rebuild.
		const auto gone = [&](int i) { return frame.city.layout[i] != built[i]; };
		if (gone(cell) || (wall == Wall::Vent && (gone(cell + 10000) || gone(cell + 20000))))
			continue;
		glm::vec3 ship{0, 0, -1000};
		float nearest = 80 * 80;
		for (auto v : ships)
		{
			const auto d = p + glm::vec3(0, 0, 38) - v;
			if (glm::dot(d, d) < nearest)
			{
				nearest = glm::dot(d, d);
				ship = v;
			}
		}
		const float k = item.rotation + (wall == Wall::Vent ? 4 : 0);
		rows[wall == Wall::Bent].push_back({p.x, p.y, p.z + 14, k, ship.x, ship.y, ship.z});
	}
	setCamera(curtain, frame, camera, nullptr);
	glUniform1i(at(curtain, "base"), BASE);
	glActiveTexture(GL_TEXTURE0 + BASE);
	glEnable(GL_BLEND);
	glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	glDepthMask(GL_FALSE);
	glBindBuffer(GL_ARRAY_BUFFER, sections);
	for (auto model : {straight, bend})
	{
		const auto &batch = rows[model == bend];
		glBindTexture(GL_TEXTURE_2D, model->small[0]);
		glBindVertexArray(model->mesh);
		glBufferData(GL_ARRAY_BUFFER, batch.size() * sizeof(batch[0]), batch.data(),
		             GL_STREAM_DRAW);
		glDrawElementsInstanced(GL_TRIANGLES, model->indexCount, GL_UNSIGNED_INT, nullptr,
		                        int(batch.size()));
	}
	glDepthMask(GL_TRUE);
	glDisable(GL_BLEND);
}
} // namespace OpenApoc

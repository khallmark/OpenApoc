#include "people.h"
#include "explorergl.h"
#include "levels.h"
#include "unitshaders.h"
#include <algorithm>
#include <boost/property_tree/json_parser.hpp>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace OpenApoc
{
namespace
{
// Texture units the ground scene leaves free. It keeps its sun map on 1, the sky's on 6 and
// the walls on 10.
constexpr int BASE = 11, SURFACE = 12, BUMPS = 15;
// The tactical map draws a unit of height 1.633 times as long as one along the ground.
constexpr float RISE = 1.633f;
constexpr const char *ARMOUR[] = {"body", "helmet", "left_arm", "right_arm", "legs"};
constexpr float CONTACT_SHADOW = 6; // a sprite shape of ground/effects.js
constexpr float VEILED = .22f;
// The game stands units 1.5 texels above a tile's base; the drawn floors are 2 thick.
constexpr float FLOOR = .5f;
const char *const dance = std::getenv("LIVE3D_DANCE");
const bool groupFinale = dance && !std::strcmp(dance, "finale");
const bool danceBattle = dance && !std::strcmp(dance, "battle");

bool atRest(const SceneUnit &u)
{
	return u.body == OA_STANDING && u.nextBody == OA_STANDING && u.gait == OA_STILL &&
	       u.hand == OA_AT_EASE && u.nextHand == OA_AT_EASE;
}

// The square around a lying body whose heights are known, in texels.
constexpr int SPAN = 64;
// A body this far above a unit's feet lies on another floor, not in its way.
constexpr float STAIR = 8;

using Tree = boost::property_tree::ptree;
template <typename T> std::vector<T> row(const Tree &tree)
{
	std::vector<T> values;
	for (const auto &field : tree)
		values.push_back(field.second.get_value<T>());
	return values;
}

glm::mat4 matrix(glm::vec3 at, glm::quat turn, glm::vec3 size)
{
	auto m = glm::mat4_cast(turn);
	for (int i = 0; i < 3; i++)
		m[i] *= size[i];
	m[3] = glm::vec4(at, 1);
	return m;
}

// Library units have Y up and face along Z. The map is left-handed and flatter.
glm::mat4 stand(const float *at, float yaw)
{
	const float c = std::cos(yaw), s = std::sin(yaw);
	return {{s, -c, 0, 0}, {0, 0, 1 / RISE, 0}, {c, s, 0, 0}, {at[0], at[1], at[2], 1}};
}

// How much a state applies to a unit that may be changing from one to another.
float share(const SceneUnit &u, bool (*state)(int))
{
	const bool before = state(u.body), after = state(u.nextBody);
	return before == after ? float(after) : after ? u.bodyDone : 1 - u.bodyDone;
}

bool down(int body) { return body == OA_DOWNED || body == OA_DEAD; }
// Whether the feet are off the floor.
bool aloft(int body) { return body == OA_FLYING || down(body); }
bool low(int body) { return body == OA_KNEELING || body == OA_PRONE || down(body); }

// The shortest turn between two unit vectors that are not opposite.
glm::quat swing(glm::vec3 from, glm::vec3 to)
{
	return glm::normalize(glm::quat(1 + glm::dot(from, to), glm::cross(from, to)));
}
} // namespace

void addSprite(std::vector<float> &to, const GroundCamera &camera,
               const std::array<float, 11> &sprite)
{
	// How far the walls that face the camera are, then how far they and the ceiling run.
	constexpr float FAR = 1e6f;
	to.insert(to.end(), sprite.begin(), sprite.end());
	to.insert(to.end(),
	          {std::cos(camera.yaw) > 0 ? FAR : -FAR, std::sin(camera.yaw) > 0 ? FAR : -FAR, FAR,
	           -FAR, FAR, -FAR, FAR, -FAR, FAR, -FAR, FAR});
}

People::People(const std::string &pack) : file(pack, std::ios::binary)
{
	uint32_t length = 0;
	file.read(reinterpret_cast<char *>(&length), 4);
	if (!file || length > 1u << 26)
		return;
	std::string text(length, '\0');
	file.read(text.data(), length);
	if (!file)
		return;
	base = 4 + int64_t(length);
	std::istringstream stream(text);
	Tree data;
	boost::property_tree::read_json(stream, data);
	if (data.get<int>("format") != 2)
		return;
	stamp = data.get<std::string>("stamp", "");
	names = row<std::string>(data.get_child("names"));
	auto readClips = [&](const Tree &from, std::map<std::string, Clip> &to)
	{
		for (const auto &[name, entry] : from)
		{
			auto &clip = to[name];
			clip.duration = entry.front().second.get_value<float>();
			for (const auto &track : entry.back().second)
			{
				const auto v = row<int64_t>(track.second);
				clip.tracks.push_back(
				    {int(v.at(0)), int(v.at(1)), int(v.at(2)), v.at(3), v.at(4), v.at(5) != 0});
			}
		}
	};
	readClips(data.get_child("clips"), shared);
	for (const auto &[id, entry] : data.get_child("models"))
	{
		auto &model = models[id];
		model.id = id;
		model.kind = entry.get<std::string>("kind");
		model.art = entry.get<std::string>("art");
		model.humanoid = entry.get<std::string>("rig") == "humanoid";
		model.alienFinale = entry.get<bool>("alienFinale", false);
		model.hands = entry.get<int>("hands");
		for (const auto &node : entry.get_child("nodes"))
		{
			const auto v = row<float>(node.second);
			model.nodes.push_back({int(v.at(0)),
			                       int(v.at(1)),
			                       {v.at(2), v.at(3), v.at(4)},
			                       {v.at(9), v.at(10), v.at(11)},
			                       glm::quat(v.at(8), v.at(5), v.at(6), v.at(7))});
		}
		for (const auto &skin : entry.get_child("skins"))
			model.skins.push_back({row<int>(skin.second.front().second),
			                       skin.second.back().second.get_value<int64_t>()});
		for (const auto &part : entry.get_child("parts"))
		{
			const auto v = row<std::string>(part.second);
			auto n = [&](int i) { return std::stof(v.at(i)); };
			model.parts.push_back({v.at(0),
			                       std::stoi(v.at(1)),
			                       std::stoi(v.at(2)),
			                       std::stoi(v.at(3)),
			                       std::stoi(v.at(4)),
			                       std::stoi(v.at(5)),
			                       n(6) != 0,
			                       {n(7), n(8), n(9)},
			                       {n(10), n(11)},
			                       {n(12), n(13), n(14)},
			                       n(15)});
		}
		model.errors = row<float>(entry.get_child("errors"));
		// What is seen through goes last.
		std::stable_partition(model.parts.begin(), model.parts.end(),
		                      [](const Part &p) { return p.opacity >= 1; });
		readClips(entry.get_child("clips"), model.clips);
		const auto vertices = row<int64_t>(entry.get_child("vertices"));
		const auto indices = row<int64_t>(entry.get_child("indices"));
		const auto pictures = row<int64_t>(entry.get_child("pictures"));
		model.vertices = vertices.at(0);
		model.vertexCount = int(vertices.at(1));
		model.indices = indices.at(0);
		model.indexCount = int(indices.at(1));
		model.pictures = pictures.at(0);
		model.size = int(pictures.at(1));
		for (const auto &type : row<std::string>(entry.get_child("covers")))
			covers[type].push_back(&model);
	}
	// A model's own clip holds only the turns that differ from the shared one, as load() in
	// models/stage.js. With a weapon in hand cloth moves as without one.
	for (auto &[id, model] : models)
	{
		if (!model.humanoid || model.clips.empty())
			continue;
		auto merged = shared;
		for (auto &[name, clip] : merged)
		{
			auto own = model.clips.find(name);
			for (const std::string held : {"_one_handed", "_two_handed"})
				if (own == model.clips.end() && name.size() > held.size() &&
				    name.compare(name.size() - held.size(), held.size(), held) == 0)
					own = model.clips.find(name.substr(0, name.size() - held.size()));
			if (own == model.clips.end())
				continue;
			const auto &turns = own->second.tracks;
			auto &all = clip.tracks;
			all.erase(std::remove_if(all.begin(), all.end(),
			                         [&](const Track &t)
			                         {
				                         return std::any_of(
				                             turns.begin(), turns.end(), [&](const Track &o)
				                             { return o.name == t.name && o.path == t.path; });
			                         }),
			          all.end());
			all.insert(all.end(), turns.begin(), turns.end());
		}
		model.clips = std::move(merged);
	}
	// Poses look numbers up on every frame, so keep the clips in memory. They are small.
	auto keep = [&](std::map<std::string, Clip> &clips)
	{
		for (auto &[name, clip] : clips)
			for (auto &track : clip.tracks)
			{
				track.times = numbers(track.times, track.count);
				track.values = numbers(track.values, track.count * (track.path == 1 ? 4 : 3));
			}
	};
	keep(shared);
	for (auto &[id, model] : models)
	{
		keep(model.clips);
		for (auto &skin : model.skins)
			skin.inverse = numbers(skin.inverse, skin.joints.size() * 16);
	}
}

size_t People::numbers(int64_t offset, size_t count)
{
	auto [found, fresh] = loaded.emplace(offset, floats.size());
	if (fresh)
	{
		floats.resize(floats.size() + count);
		file.seekg(base + offset);
		file.read(reinterpret_cast<char *>(floats.data() + found->second), count * sizeof(float));
		if (!file)
			throw std::runtime_error("Incomplete battle models");
	}
	return found->second;
}

GLint People::at(const char *name)
{
	auto [found, fresh] = places.emplace(name, -1);
	if (fresh)
		found->second = glGetUniformLocation(program, name);
	return found->second;
}

People::Model *People::find(const char *type, const char *look)
{
	auto found = type ? covers.find(type) : covers.end();
	if (found == covers.end())
		return nullptr;
	if (look && found->second.size() > 1)
	{
		// Variants of one type differ in their picture set. The longest name that fits wins:
		// `gang2` also contains `gang`.
		Model *best = nullptr;
		for (auto *model : found->second)
			if (!model->art.empty() && std::strstr(look, model->art.c_str()) &&
			    (!best || model->art.size() > best->art.size()))
				best = model;
		return best;
	}
	return found->second.front();
}

const People::Clip *People::clip(const Model &model, const std::string &name) const
{
	if (auto own = model.clips.find(name); own != model.clips.end())
		return &own->second;
	auto common = model.humanoid ? shared.find(name) : shared.end();
	return common == shared.end() ? nullptr : &common->second;
}

bool People::load(Model &model)
{
	if (model.mesh || model.broken)
		return !model.broken;
	std::vector<float> vertices(size_t(model.vertexCount) * 16);
	std::vector<uint32_t> indices(model.indexCount);
	std::vector<uint8_t> pictures(size_t(model.size) * model.size * 3 * 3 / 2);
	auto read = [&](int64_t offset, auto &to)
	{
		file.clear();
		file.seekg(base + offset);
		file.read(reinterpret_cast<char *>(to.data()), to.size() * sizeof(to[0]));
		return bool(file);
	};
	if (!read(model.vertices, vertices) || !read(model.indices, indices) ||
	    !read(model.pictures, pictures) ||
	    std::any_of(indices.begin(), indices.end(),
	                [&](uint32_t i) { return i >= uint32_t(model.vertexCount); }))
	{
		std::cerr << "Live 3D: unusable battle model " << model.id << '\n';
		model.broken = true;
		return false;
	}
	GLuint buffers[2];
	glGenVertexArrays(1, &model.mesh);
	glBindVertexArray(model.mesh);
	glGenBuffers(2, buffers);
	glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
	glBufferData(GL_ARRAY_BUFFER, vertices.size() * 4, vertices.data(), GL_STATIC_DRAW);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * 4, indices.data(), GL_STATIC_DRAW);
	int offset = 0, slot = 0;
	for (int width : {3, 3, 2, 4, 4})
	{
		glEnableVertexAttribArray(slot);
		glVertexAttribPointer(slot++, width, GL_FLOAT, false, 64,
		                      reinterpret_cast<void *>(size_t(offset) * 4));
		offset += width;
	}
	glBindVertexArray(0);
	if (model.size)
	{
		glGenTextures(3, model.textures.data());
		glActiveTexture(GL_TEXTURE0 + BASE);
		size_t start = 0;
		for (int i = 0; i < 3; i++)
		{
			const int side = i ? model.size / 2 : model.size;
			glBindTexture(GL_TEXTURE_2D, model.textures[i]);
			// GLES averages linear colours into mip levels only for pictures with alpha.
			std::vector<uint8_t> full(size_t(side) * side * 4, 255);
			for (size_t p = 0; p < size_t(side) * side; p++)
				std::copy_n(&pictures[start + p * 3], 3, &full[p * 4]);
			glTexImage2D(GL_TEXTURE_2D, 0, i ? GL_RGBA8 : GL_SRGB8_ALPHA8, side, side, 0, GL_RGBA,
			             GL_UNSIGNED_BYTE, full.data());
			glGenerateMipmap(GL_TEXTURE_2D);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
			start += size_t(side) * side * 3;
		}
	}
	return true;
}

bool People::prepare()
{
	if (program)
		return true;
	program = ExplorerGL::link(unitVertex, unitFragment);
	if (!program)
		return false;
	glUseProgram(program);
	for (auto [name, unit] : {std::pair{"base", BASE},
	                          {"surface", SURFACE},
	                          {"bumps", BUMPS},
	                          {"sunDepth", 1},
	                          {"skyDepth", 6},
	                          {"nearbyWalls", 10}})
		glUniform1i(at(name), unit);
	return true;
}

People::Pose People::pose(const Model &model, const std::vector<Step> &steps, float lean,
                          const glm::vec3 *support, const Under &under, float stiff) const
{
	struct Mix
	{
		glm::vec3 at{0}, size{0};
		glm::quat turn{0, 0, 0, 0};
		std::array<float, 3> weight{};
	};
	std::unordered_map<int, Mix> mixes;
	for (const auto &step : steps)
	{
		auto *source = clip(model, step.clip);
		if (!source || step.weight <= 0)
			continue;
		const float end = std::max(source->duration, 1e-4f);
		const float time = step.share ? step.time * end * .9999f : std::fmod(step.time, end);
		for (const auto &track : source->tracks)
		{
			const float *times = &floats[track.times], *values = &floats[track.values];
			int i = int(std::upper_bound(times, times + track.count, time) - times) - 1;
			i = std::max(0, i);
			const int j = std::min(i + 1, track.count - 1);
			const float span = times[j] - times[i];
			const float k =
			    track.step || span <= 0 ? 0 : std::clamp((time - times[i]) / span, 0.f, 1.f);
			auto &mix = mixes[track.name];
			mix.weight[track.path] += step.weight;
			if (track.path == 1)
			{
				auto read = [&](int n)
				{
					return glm::quat(values[n * 4 + 3], values[n * 4], values[n * 4 + 1],
					                 values[n * 4 + 2]);
				};
				auto turn = glm::slerp(read(i), read(j), k);
				if (glm::dot(turn, mix.turn) < 0)
					turn = -turn;
				mix.turn = mix.turn + turn * step.weight;
			}
			else
			{
				auto read = [&](int n) { return glm::make_vec3(values + n * 3); };
				(track.path ? mix.size : mix.at) += glm::mix(read(i), read(j), k) * step.weight;
			}
		}
	}
	Pose world(model.nodes.size());
	std::vector<glm::mat4> local(model.nodes.size());
	auto settle = [&](size_t from)
	{
		for (size_t i = from; i < model.nodes.size(); i++)
		{
			const int parent = model.nodes[i].parent;
			world[i] = parent < 0 ? local[i] : world[parent] * local[i];
		}
	};
	std::unordered_map<std::string, int> bones;
	for (size_t i = 0; i < model.nodes.size(); i++)
	{
		const auto &node = model.nodes[i];
		bones.emplace(names.at(node.name), int(i));
		auto at = node.at, size = node.size;
		auto turn = node.turn;
		if (auto found = mixes.find(node.name); found != mixes.end())
		{
			const auto &mix = found->second;
			if (mix.weight[0] > 0)
				at = mix.at / mix.weight[0];
			if (mix.weight[1] > 0)
				turn = glm::normalize(mix.turn);
			if (mix.weight[2] > 0)
				size = mix.size / mix.weight[2];
		}
		local[i] = matrix(at, turn, size);
	}
	settle(0);
	// Turn one bone about a point of its own by a rotation given in the model's space.
	auto twist = [&](int bone, glm::quat by)
	{
		const int parent = model.nodes[bone].parent;
		const auto outer = parent < 0 ? glm::mat4(1) : world[parent];
		const glm::vec3 at(world[bone][3]);
		auto turned = glm::mat4_cast(by) * world[bone];
		turned[3] = glm::vec4(at, 1);
		local[bone] = glm::inverse(outer) * turned;
		settle(bone);
	};
	auto has = [&](const char *name)
	{
		auto found = bones.find(name);
		return found == bones.end() ? -1 : found->second;
	};
	if (const int spine = has("spine"); lean != 0 && spine >= 0)
		twist(spine, glm::angleAxis(-lean, glm::vec3(1, 0, 0)));
	auto spot = [&](int i) { return glm::vec3(world[i][3]); };
	// Bend a limb so that its end reaches the goal and keeps its own direction.
	auto bend = [&](int upper, int fore, int hand, glm::vec3 goal)
	{
		const auto facing = glm::quat_cast(glm::mat3(world[hand]));
		const auto s = spot(upper), e = spot(fore), h = spot(hand);
		const float a = glm::distance(s, e), b = glm::distance(e, h);
		const auto reach = goal - s;
		const float far = glm::length(reach);
		if (far <= 1e-3f)
			return;
		const auto dir = reach / far;
		const float d = std::min(far, (a + b) * .999f), along = (a * a - b * b + d * d) / (2 * d);
		auto out = e - s;
		out -= dir * glm::dot(out, dir);
		if (glm::length(out) <= 1e-3f)
			return;
		const auto elbow =
		    s + dir * along + glm::normalize(out) * std::sqrt(std::max(0.f, a * a - along * along));
		twist(upper, swing(glm::normalize(e - s), glm::normalize(elbow - s)));
		twist(fore, swing(glm::normalize(spot(hand) - spot(fore)),
		                  glm::normalize(s + dir * d - spot(fore))));
		twist(hand, facing * glm::inverse(glm::quat_cast(glm::mat3(world[hand]))));
	};
	const int upper = has("upperarm_l"), fore = has("forearm_l"), hand = has("hand_l"),
	          grip = has("grip_l"), right = has("grip_r");
	if (support && upper >= 0 && fore >= 0 && hand >= 0 && grip >= 0 && right >= 0)
		// Bring the left hand to the weapon, as steady() in models/stage.js.
		bend(upper, fore, hand,
		     glm::vec3(world[right] * glm::vec4(*support, 1)) - spot(grip) + spot(hand));
	if (!under)
		return world;
	// Every foot rests on what lies below it and the hips follow the lower one. A unit that
	// kneels or crawls rises as a whole, and so does one without a person's legs.
	const int hips = has("hips"), chest = has("chest");
	const std::array legs{std::array{has("thigh_l"), has("shin_l"), has("foot_l")},
	                      std::array{has("thigh_r"), has("shin_r"), has("foot_r")}};
	float lift = under(hips < 0 ? glm::vec3(0) : spot(hips));
	if (model.humanoid && legs[0][2] >= 0 && legs[1][2] >= 0)
	{
		// The sole's middle is ahead of the ankle.
		auto sole = [&](int side) { return under(spot(legs[side][2]) + glm::vec3(0, 0, 1.2f)); };
		const std::array rise{sole(0), sole(1)};
		const float step = std::min(rise[0], rise[1]);
		lift = std::max({lift, rise[0], rise[1], chest < 0 ? 0 : under(spot(chest))});
		lift = glm::mix(step, lift, stiff);
		for (int side = 0; side < 2; side++)
			if (const float more = (rise[side] - step) * (1 - stiff); more > 0)
				bend(legs[side][0], legs[side][1], legs[side][2],
				     spot(legs[side][2]) + glm::vec3(0, more, 0));
	}
	for (auto &bone : world)
		bone[3].y += lift;
	return world;
}

// The clips for what the game says this unit is doing. The first that the model has counts.
std::vector<People::Step> People::steps(const SceneUnit &u, const Model &model, int hands,
                                        double seconds) const
{
	const std::string held = hands == 2 ? "_two_handed" : hands == 1 ? "_one_handed" : "";
	const std::string free = hands == 1 ? "_one_handed" : "";
	const float idle = float(std::fmod(seconds + u.phase, 600.));
	auto first = [&](std::initializer_list<std::string> choice, float time, bool share = false)
	{
		for (const auto &name : choice)
			if (clip(model, name))
				return std::vector<Step>{{name, time, 1, share}};
		return std::vector<Step>{{"idle", idle, 1, false}};
	};
	const float done = u.bodyDone;
	if (u.body != u.nextBody)
	{
		if (u.nextBody == OA_DOWNED || u.nextBody == OA_DEAD)
			return first({u.nextBody == OA_DEAD ? "die" : "fall",
			              u.body == OA_KNEELING ? "fall_kneel"
			              : u.body == OA_PRONE  ? "fall_prone"
			              : u.body == OA_FLYING ? "fall_fly"
			                                    : "fall",
			              "fall", "dead"},
			             done, true);
		if (u.body == OA_DOWNED)
			return first({"get_up", "rise", "idle"}, done, true);
		if (u.nextBody == OA_THROWING)
			return first({"throw"}, done * .5f, true);
		if (u.body == OA_THROWING)
			return first({"throw"}, .5f + done * .5f, true);
		auto word = [](int body)
		{
			return body == OA_KNEELING ? "kneel" : body == OA_PRONE ? "prone" : "stand";
		};
		const std::string from = word(u.body), to = word(u.nextBody);
		const auto change = from + "_to_" + to;
		if (clip(model, change))
			return first({change + held, change}, done, true);
		// Straight between standing and prone passes through kneeling.
		if (from != to && from != "kneel" && to != "kneel")
			return done < .5f
			           ? first({from + "_to_kneel" + held, from + "_to_kneel"}, done * 2, true)
			           : first({"kneel_to_" + to + held, "kneel_to_" + to}, done * 2 - 1, true);
	}
	switch (u.nextBody)
	{
		case OA_DEAD:
			return first({"dead", "downed"}, 0);
		case OA_DOWNED:
			return first({"downed", "down", "dead"}, idle);
		case OA_THROWING:
			return first({"throw"}, .5f, true);
		case OA_JUMPING:
			return first({"jump_air", "jump", "leap"}, idle);
	}
	const std::string way = u.nextBody == OA_KNEELING ? "_kneel"
	                        : u.nextBody == OA_PRONE  ? "_prone"
	                        : u.nextBody == OA_FLYING ? "_fly"
	                                                  : "";
	std::vector<Step> rest;
	if (u.gait != OA_STILL && u.nextBody != OA_KNEELING)
	{
		if (u.gait == OA_BRAINSUCK)
			rest = first({"suck", "idle"}, idle);
		else if (u.nextBody == OA_PRONE)
			rest = first({"crawl" + held, "crawl", "walk"}, u.stride, true);
		else if (u.nextBody == OA_FLYING)
			rest = first({"fly_forward", "walk", "fly"}, idle);
		else if (u.gait == OA_RUN)
			rest = first({"run" + held, "run", "walk" + held, "walk"}, u.stride, true);
		else if (u.gait == OA_STRAFE)
			rest =
			    first({"strafe_left" + held, "strafe_left", "walk" + held, "walk"}, u.stride, true);
		else if (u.gait == OA_BACKWARD)
			rest = first({"walk_back" + held, "walk_back", "walk"}, u.stride, true);
		else
			rest = first({"walk" + held, "walk"}, u.stride, true);
	}
	else
		rest = u.nextBody == OA_KNEELING ? first({"kneel" + held, "kneel"}, idle)
		       : u.nextBody == OA_PRONE  ? first({"prone" + held, "prone"}, idle)
		       : u.nextBody == OA_FLYING ? first({"fly" + held, "fly", "idle"}, idle)
		                                 : first({"idle" + held, "idle"}, idle);
	// Aiming takes the legs along as well, so keep walking units on their feet.
	const bool moving = u.gait != OA_STILL;
	auto armed = [&](const std::string &verb, float time, bool share)
	{
		if (moving && way.empty())
			return first({verb + "_moving" + free, verb + "_moving", verb + free, verb}, time,
			             share);
		return first({verb + way + free, verb + way, verb + free, verb}, time, share);
	};
	if (u.nextHand == OA_FIRING || (u.hand == OA_FIRING && u.nextHand == OA_FIRING))
		return clip(model, "fire") ? armed("fire", u.handDone, true) : rest;
	if (!clip(model, "aim"))
		return rest;
	const float raised = u.hand == u.nextHand       ? float(u.hand != OA_AT_EASE)
	                     : u.nextHand == OA_AT_EASE ? 1 - u.handDone
	                                                : u.handDone;
	if (raised <= 0)
		return rest;
	auto up = armed("aim", idle, false);
	for (auto &step : rest)
		step.weight = 1 - raised;
	up[0].weight = raised;
	rest.push_back(up[0]);
	return rest;
}

People::Outfit People::outfit(const SceneUnit &u)
{
	Outfit made{find(u.type, u.look), {}};
	auto &worn = made.worn;
	for (int i = 0; i < 5; i++)
		worn[i] = find(u.armour[i]);
	// A full suit hides whoever is in it, so any person can wear it.
	if (!made.body && std::all_of(worn.begin(), worn.end(), [](auto *m) { return m; }))
		made.body = worn[0];
	return made;
}

// Where a node goes. The bones of a suit are those of whoever wears it, by name.
glm::mat4 People::placed(const Model &model, int node, const Pose &pose, const Model *wearer) const
{
	if (!wearer)
		return pose[node];
	// Cloth hangs from the nearest bone that both have.
	auto rest = glm::mat4(1);
	for (int n = node; n >= 0; n = model.nodes[n].parent)
	{
		for (size_t i = 0; i < wearer->nodes.size(); i++)
			if (wearer->nodes[i].name == model.nodes[n].name)
				return pose[i] * rest;
		rest = matrix(model.nodes[n].at, model.nodes[n].turn, model.nodes[n].size) * rest;
	}
	return rest;
}

const People::Relief &People::relief(const SceneUnit &u, const Outfit &outfit)
{
	// It may be getting up.
	const int state = down(u.nextBody) ? u.nextBody : u.body;
	auto key = outfit.body->id + (state == OA_DEAD ? " dead" : " downed");
	for (auto *suit : outfit.worn)
		key += ' ' + (suit ? suit->id : "");
	auto [found, fresh] = reliefs.emplace(key, Relief());
	auto &top = found->second;
	if (!fresh)
		return top;
	auto rest = u;
	rest.body = rest.nextBody = state;
	rest.phase = 0;
	const auto pose = this->pose(*outfit.body, steps(rest, *outfit.body, 0, 0), 0, nullptr);
	Relief peaks(SPAN * SPAN, 0);
	auto add = [&](const Model &model, const char *only, const Model *wearer)
	{
		std::vector<float> vertices(size_t(model.vertexCount) * 16);
		std::vector<uint32_t> indices(model.indexCount);
		file.clear();
		file.seekg(base + model.vertices);
		file.read(reinterpret_cast<char *>(vertices.data()), vertices.size() * 4);
		file.seekg(base + model.indices);
		file.read(reinterpret_cast<char *>(indices.data()), indices.size() * 4);
		if (!file)
			return;
		for (const auto &part : model.parts)
		{
			if (part.level || (only && part.name != only))
				continue;
			std::vector<glm::mat4> bones;
			if (part.skin < 0)
				bones.push_back(placed(model, part.node, pose, wearer));
			else
			{
				const auto &skin = model.skins.at(part.skin);
				for (size_t i = 0; i < skin.joints.size(); i++)
					bones.push_back(placed(model, skin.joints[i], pose, wearer) *
					                glm::make_mat4(&floats[skin.inverse + i * 16]));
			}
			for (int i = part.first; i < part.first + part.count; i++)
			{
				// Position, normal, texture coordinates, four joints and their weights.
				const float *v = &vertices[size_t(indices.at(i)) * 16];
				const glm::vec4 at(v[0], v[1], v[2], 1);
				glm::vec4 p(0);
				if (part.skin < 0)
					p = bones[0] * at;
				else
					for (int k = 0; k < 4; k++)
						if (v[12 + k] > 0)
							p += bones.at(size_t(v[8 + k])) * at * v[12 + k];
				const int x = int(std::floor(p.x)) + SPAN / 2, z = int(std::floor(p.z)) + SPAN / 2;
				if (x >= 0 && z >= 0 && x < SPAN && z < SPAN)
					peaks[z * SPAN + x] = std::max(peaks[z * SPAN + x], p.y);
			}
		}
	};
	if (outfit.body->humanoid)
		for (int i = 0; i < 5; i++)
			add(outfit.worn[i] ? *outfit.worn[i] : *outfit.body, ARMOUR[i],
			    outfit.worn[i] && outfit.worn[i] != outfit.body ? outfit.body : nullptr);
	else
		add(*outfit.body, nullptr, nullptr);
	// A sole is wider than a texel, so it rests on the highest point near its middle. The
	// average after that turns the body's edge into a slope to step up.
	auto around = [](const Relief &from, auto join)
	{
		constexpr int REACH = 2;
		Relief to(from.size(), 0);
		for (int z = REACH; z < SPAN - REACH; z++)
			for (int x = REACH; x < SPAN - REACH; x++)
			{
				float sum = 0;
				int count = 0;
				for (int j = -REACH; j <= REACH; j++)
					for (int i = -REACH; i <= REACH; i++)
						if (i * i + j * j <= REACH * REACH)
							sum = join(sum, from[(z + j) * SPAN + x + i], ++count);
				to[z * SPAN + x] = sum;
			}
		return to;
	};
	top = around(around(peaks, [](float a, float b, int) { return std::max(a, b); }),
	             [](float a, float b, int n) { return a + (b - a) / n; });
	return top;
}

void People::render(Model &model, const Pose &pose, const glm::mat4 &place, float opacity,
                    const char *only, const Model *wearer)
{
	if (!load(model))
		return;
	glUniformMatrix4fv(at("place"), 1, false, glm::value_ptr(place));
	const auto upright = glm::mat3(glm::scale(glm::mat4(1), glm::vec3(1, 1, RISE)) * place);
	glUniformMatrix3fv(at("upright"), 1, false, glm::value_ptr(upright));
	glUniform1i(at("textured"), model.size > 0);
	glUniform1i(at("bumpy"), model.size > 0);
	for (int i = 0; i < 3; i++)
	{
		glActiveTexture(GL_TEXTURE0 + std::array{BASE, SURFACE, BUMPS}[i]);
		glBindTexture(GL_TEXTURE_2D, model.textures[i]);
	}
	glBindVertexArray(model.mesh);
	int bound = -2;
	for (const auto &part : model.parts)
	{
		if (part.level != model.level || (only && part.name != only))
			continue;
		if (part.skin != bound && part.skin >= 0)
		{
			const auto &skin = model.skins.at(part.skin);
			std::array<float, unitBones * 12> rows{};
			for (size_t i = 0; i < skin.joints.size() && i < size_t(unitBones); i++)
			{
				const auto bone = placed(model, skin.joints[i], pose, wearer) *
				                  glm::make_mat4(&floats[skin.inverse + i * 16]);
				for (int r = 0; r < 3; r++)
					for (int c = 0; c < 4; c++)
						rows[i * 12 + r * 4 + c] = bone[c][r];
			}
			glUniform4fv(at("bones"), unitBones * 3, rows.data());
			bound = part.skin;
		}
		glUniform1i(at("skinned"), part.skin >= 0);
		const auto local = part.skin >= 0 ? glm::mat4(1) : placed(model, part.node, pose, wearer);
		glUniformMatrix4fv(at("local"), 1, false, glm::value_ptr(local));
		const float see = part.opacity * opacity;
		glUniform4f(at("color"), part.color[0], part.color[1], part.color[2], see);
		glUniform3fv(at("glow"), 1, part.glow);
		glUniform2fv(at("metalRough"), 1, part.metalRough);
		glUniform1i(at("textured"), part.textured);
		glUniform1i(at("bumpy"), part.textured);
		if (see < 1)
		{
			glEnable(GL_BLEND);
			glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
			                    GL_ONE_MINUS_SRC_ALPHA);
		}
		glDrawElements(GL_TRIANGLES, part.count, GL_UNSIGNED_INT,
		               reinterpret_cast<void *>(size_t(part.first) * 4));
		glDisable(GL_BLEND);
	}
	glBindVertexArray(0);
}

glm::vec3 releasedPosition(const BattleFrame &frame, const Release &release, glm::vec3 point,
                           float distance)
{
	const float *tip = release.tipKnown ? release.tip : nullptr;
	if (!tip && release.firer > 0 && release.firer <= frame.unitCount)
	{
		const auto &unit = frame.units[release.firer - 1];
		if (unit.hasMuzzle)
			tip = unit.muzzle;
	}
	if (!tip)
		return point;
	const auto origin = glm::make_vec3(release.launch);
	return point + (glm::make_vec3(tip) - origin) *
	                   std::max(0.f, 1 - glm::distance(point, origin) / distance);
}

bool People::item(const char *type, const glm::mat4 &place, float opacity, SceneUnit *holder)
{
	auto *model = find(type);
	if (!model || !load(*model))
		return false;
	Pose rest(model->nodes.size());
	for (size_t i = 0; i < rest.size(); i++)
	{
		const auto &node = model->nodes[i];
		const auto local = matrix(node.at, node.turn, node.size);
		rest[i] = node.parent < 0 ? local : rest[node.parent] * local;
		if (holder && holder->nextHand == OA_FIRING && names.at(node.name) == "rotor")
		{
			// The eight barrels advance one step during recovery. The muzzle is on the body.
			const float step =
			    glm::smoothstep(.3f, .95f, holder->handDone) * glm::quarter_pi<float>();
			rest[i] = glm::rotate(rest[i], step, glm::vec3(0, 0, 1));
		}
		if (holder && names.at(node.name) == "muzzle")
		{
			// The same grip, pose and GLB hierarchy that draw the barrel below.
			const auto tip = place * rest[i][3];
			std::copy_n(glm::value_ptr(tip), 3, holder->muzzle);
			holder->hasMuzzle = 1;
		}
	}
	render(*model, rest, place, opacity);
	return true;
}

// Match ground/units.js: mirrored salutes, two hops and a four-beat freeze.
std::vector<People::Step> People::finale(double seconds, bool left)
{
	const float t = std::fmod(seconds, 6.);
	if (t < 2)
	{
		const float blend = std::max(0.f, (t - 1.75f) * 4);
		return {{"salute", left ? 2 - t : t, 1 - blend}, {"victory", 0, blend}};
	}
	if (t < 5.5f)
		return {{"victory", std::min(t - 2, 1.5f), 1}};
	const float blend = std::max(0.f, (t - 5.75f) * 4);
	return {{"victory", t - 4, 1 - blend}, {"salute", 0, blend}};
}

bool People::person(SceneUnit &u, const GroundCamera &camera, double seconds, GroundFx &fx,
                    bool leftWing)
{
	u.hasMuzzle = 0;
	const auto [body, worn] = outfit(u);
	if (!body || !load(*body))
		return false;
	auto *weapon = find(u.item);
	// Whatever has no model fails the whole unit, so that the game shows it the classic way.
	// The built-in weapons of aliens are part of their bodies.
	if (body->humanoid)
	{
		if (u.item && (!weapon || !load(*weapon)))
			return false;
		for (int i = 0; i < 5; i++)
			if (u.armour[i] && (!worn[i] || !worn[i]->humanoid || !load(*worn[i])))
				return false;
	}
	const int hands = !u.item ? 0 : weapon ? weapon->hands : 1;
	const float opacity = u.cloaked ? VEILED : 1;
	const float yaw = u.facing - float(M_PI_2);
	const float feet[3]{u.position[0], u.position[1], u.position[2] + FLOOR};
	const auto place = stand(feet, yaw);
	const bool raised = u.hand != OA_AT_EASE && u.nextHand != OA_AT_EASE;
	glm::vec3 support;
	const glm::vec3 *left = nullptr;
	if (hands == 2 && weapon && body->humanoid && u.nextBody <= OA_JUMPING && u.body <= OA_JUMPING)
	{
		glm::mat4 rest(1);
		for (const auto &node : weapon->nodes)
			if (names.at(node.name) == "support")
			{
				for (int n = int(&node - weapon->nodes.data()); n >= 0; n = weapon->nodes[n].parent)
				{
					const auto &link = weapon->nodes[n];
					rest = matrix(link.at, link.turn, link.size) * rest;
				}
				support = glm::vec3(rest[3]);
				left = &support;
			}
	}
	Under under;
	if (const float afoot = 1 - share(u, aloft);
	    !lying.empty() && afoot > 0 && u.gait != OA_BRAINSUCK)
		under = [&, afoot](const glm::vec3 &spot)
		{
			const auto at = place * glm::vec4(spot.x, 0, spot.z, 1);
			float top = 0;
			for (const auto &other : lying)
			{
				const float above = other.base - feet[2];
				if (other.unit == &u || above > STAIR)
					continue;
				const auto p = other.inverse * at;
				const float x = p.x + SPAN / 2 - .5f, z = p.z + SPAN / 2 - .5f;
				const int i = int(std::floor(x)), j = int(std::floor(z));
				if (i < 0 || j < 0 || i >= SPAN - 1 || j >= SPAN - 1)
					continue;
				const float *cell = &(*other.relief)[j * SPAN + i];
				const float high =
				    other.share * glm::mix(glm::mix(cell[0], cell[1], x - i),
				                           glm::mix(cell[SPAN], cell[SPAN + 1], x - i), z - j);
				top = std::max(top, high + std::min(1.f, high) * above * RISE);
			}
			return top * afoot;
		};
	// Preview only at rest. The weapon follows the grip, but the off hand dances freely.
	auto motion = steps(u, *body, hands, seconds);
	if (dance && atRest(u))
	{
		if (groupFinale && body->alienFinale && clip(*body, "salute") && clip(*body, "victory"))
		{
			motion = finale(seconds, leftWing);
			left = nullptr;
		}
		else if (danceBattle && clip(*body, "salute") && clip(*body, "victory") &&
		         clip(*body, body->alienFinale ? "power" : "breakbeat"))
		{
			// Match the Battlescape viewer's two six-second turns and joint finish.
			const float t = std::fmod(seconds, 16.);
			const bool together = t >= 12;
			const float local = std::fmod(t, 6.f);
			const float duration = together ? 4.f : 6.f;
			const float weight = together || body->alienFinale == (t >= 6)
			                         ? std::min({1.f, 4 * local, 4 * (duration - local)})
			                         : 0.f;
			motion = {{"salute", 1.5f - .1f * std::sin(12.566371f * t), 1 - weight},
			          {together            ? "victory"
			           : body->alienFinale ? "power"
			                               : "breakbeat",
			           together ? std::min(local, 1.5f) : local, weight}};
			left = nullptr;
		}
		else if (const auto *loop = clip(*body, dance);
		         loop && (!std::strcmp(dance, "swing") || !std::strcmp(dance, "shuffle") ||
		                  !std::strcmp(dance, "robot") || !std::strcmp(dance, "victory") ||
		                  !std::strcmp(dance, "salute") || !std::strcmp(dance, "breakbeat") ||
		                  !std::strcmp(dance, "power")))
		{
			motion = {{dance, float(std::fmod(seconds, loop->duration)), 1, false}};
			left = nullptr;
		}
	}
	const auto pose = this->pose(*body, motion, raised ? std::clamp(u.aim, -.6f, .6f) : 0, left,
	                             under, share(u, low));
	if (body->humanoid)
		for (int i = 0; i < 5; i++)
		{
			auto *suit = worn[i] ? worn[i] : body;
			render(*suit, pose, place, opacity, ARMOUR[i], suit == body ? nullptr : body);
		}
	else
		render(*body, pose, place, opacity);
	if (weapon && body->humanoid)
		for (size_t i = 0; i < body->nodes.size(); i++)
			if (names.at(body->nodes[i].name) == "grip_r")
				item(u.item, place * pose[i], opacity, &u);
	const float radius = u.large ? 20 : u.nextBody >= OA_PRONE && u.nextBody != OA_JUMPING ? 11 : 8;
	if (u.ground >= 0)
		addSprite(fx.sprites, camera,
		          {u.position[0], u.position[1], u.ground + FLOOR + .2f, radius, 0, 0, 0,
		           .6f * opacity, CONTACT_SHADOW, 0, 0});
	return true;
}

bool People::draw(BattleFrame &frame, const GroundCamera &camera, Vec2<int> size,
                  const GroundStage &stage, GroundFx &fx, bool riders)
{
	if (!prepare())
		return false;
	glUseProgram(program);
	const float a = std::cos(camera.yaw), b = std::sin(camera.yaw), t = std::sin(camera.pitch),
	            c = std::cos(camera.pitch);
	glUniform4f(at("angle"), a, b, t, c);
	glUniform2f(at("scale"), 2 * camera.zoom / size.x, 2 * camera.zoom / size.y);
	glUniform2f(at("pan"), 2 * camera.pan.x / size.x, -2 * camera.pan.y / size.y);
	glUniform3f(at("center"), frame.size[0] * 12.f, frame.size[1] * 12.f, frame.size[2] * 10.f);
	glUniform3f(at("eye"), a * c, b * c, t);
	glUniform3f(at("squash"), 1, 1, RISE);
	// The frame of groundLight() in scene-light.js.
	const auto toSun = glm::normalize(glm::vec3(-.72f, .46f, RISE));
	std::array<float, 3> sky, ground, sun;
	for (int i = 0; i < 3; i++)
	{
		sky[i] = std::pow(stage.room[i] + .05f, 2.2f);
		ground[i] = std::pow(std::max(0.f, stage.room[i] - .05f), 2.2f);
		sun[i] = std::pow(stage.room[i] + stage.key[i] + .05f, 2.2f) - sky[i];
		// Brighter than the room around them, like the drawn sprites, to stand out from the floor.
		sky[i] *= 1.4f;
		sun[i] *= 1.6f;
	}
	glUniform3fv(at("sun"), 1, glm::value_ptr(toSun));
	glUniform3fv(at("sunColor"), 1, sun.data());
	glUniform3fv(at("sky"), 1, sky.data());
	glUniform3fv(at("ground"), 1, ground.data());
	glUniform3fv(at("room"), 1, stage.room);
	glUniform3fv(at("open"), 1, stage.sky);
	glUniform3fv(at("key"), 1, stage.key);
	glUniform3fv(at("fog"), 1, stage.fog);
	glUniform1f(at("haze"), stage.haze);
	glUniform1f(at("front"), 12 * std::sqrt(2.f) *
	                             (frame.size[0] * std::fabs(a) + frame.size[1] * std::fabs(b)));
	glUniform1i(at("ortho"), 1);
	glUniform1i(at("staged"), 1);
	glUniform1i(at("added"), 0);
	glUniform1i(at("lampCount"), 0);
	glUniform1f(at("wet"), 0);
	const int lights = std::min<int>(8, fx.lights.size() / 4);
	glUniform1i(at("nearbyCount"), lights);
	if (lights)
	{
		glUniform1f(at("nearbyRise"), RISE);
		glUniform4fv(at("nearbySource"), lights, fx.lights.data());
		glUniform4fv(at("nearbyColor"), lights, fx.tints.data());
		glUniform3fv(at("nearbyTail"), lights, fx.tails.data());
	}
	// A unit of the library is as long as a texel of the map.
	for (auto &[id, model] : models)
		model.level = chooseLevel(model.errors, camera.zoom, model.level);
	// Split the cast along the projected screen axis, independent of unit order.
	auto side = [&](const SceneUnit &u) { return b * u.position[0] - a * u.position[1]; };
	float first = std::numeric_limits<float>::max(), last = -first;
	lying.clear();
	for (int i = 0; i < frame.unitCount; i++)
	{
		const auto &u = frame.units[i];
		const auto wears = outfit(u);
		if (groupFinale && wears.body && wears.body->alienFinale && atRest(u))
		{
			first = std::min(first, side(u));
			last = std::max(last, side(u));
		}
		if (share(u, down) <= 0 || !wears.body)
			continue;
		const float base = u.position[2] + FLOOR, feet[3]{u.position[0], u.position[1], base};
		lying.push_back({&u, &relief(u, wears), glm::inverse(stand(feet, u.facing - float(M_PI_2))),
		                 base, share(u, down)});
	}
	auto drawUnit = [&](SceneUnit &u, GroundFx &effects)
	{
		return person(u, camera, frame.seconds, effects,
		              groupFinale && side(u) < (first + last) / 2);
	};
	glEnable(GL_DEPTH_TEST);
	glDepthMask(GL_TRUE);
	glDisable(GL_BLEND);
	if (riders)
	{
		// Their own first drawing is in the depth buffer already.
		glDepthFunc(GL_LEQUAL);
		GroundFx shadows;
		for (int i = 0; i < frame.unitCount; i++)
			if (frame.units[i].lift)
				drawUnit(frame.units[i], shadows);
		glDepthFunc(GL_LESS);
		return glGetError() == GL_NO_ERROR;
	}
	for (int i = 0; i < frame.unitCount; i++)
		frame.units[i].drawn = drawUnit(frame.units[i], fx) ? DrawnModel : NotDrawn;
	for (int i = 0; i < frame.itemCount; i++)
	{
		auto &item = frame.items[i];
		// A pod clears its owner in one tile. Only resting items need the floor offset.
		auto at = glm::make_vec3(item.position);
		if (item.release.firer || item.release.tipKnown)
			at = releasedPosition(frame, item.release, at, 24);
		else
			at.z += FLOOR;
		const auto place = stand(glm::value_ptr(at), item.facing) *
		                   glm::rotate(glm::mat4(1), float(M_PI_2), glm::vec3(0, 0, 1));
		item.drawn = this->item(item.type, place, 1) ? DrawnModel : NotDrawn;
	}
	return glGetError() == GL_NO_ERROR;
}
} // namespace OpenApoc

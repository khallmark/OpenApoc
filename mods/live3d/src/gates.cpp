#include "citygl.h"
#include "explorergl.h"
#include "fleet.h"
#include "modelshaders.h"
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <string_view>

// The dimension gate of portals.js: a pyramid in a swirl of sparks, with a flash and a bubble
// when a craft crosses. Shapes and paint come from dimension-gate.glb, the shaders from the web.
namespace OpenApoc
{
namespace
{
constexpr const char *GATE = "DOODAD_6_DIMENSION_GATE";
constexpr int SCENE = 10, BASE = 11, DEPTH = 12;
constexpr int SPARKS = 620;
// Eight turns of the pyramid in 32 pictures of 1/18 second each, and four of the sparks.
constexpr double LOOP = 128. / 9;
// Seconds from the flash until the bubble is gone.
constexpr float CROSSING = 2.8f;
constexpr float pi = 3.14159265f;

enum
{
	Bubble,
	Pyramid,
	Edges,
	Cool,
	Hot
};

// portalFrame() and projectPortals() in portals.js, for one crossing at a time.
struct Gate
{
	glm::vec2 origin;
	float depth, time, pulse, flash = 0, open = 0;
	int waves = 0;
	glm::vec2 wave{};
};

// What differs between the draws of one gate.
struct Look
{
	float turn = 0, grow = 1, swell = 0, lift = 0, side = 1, ring = 0, flash = 0, kind = 0;
};

float shown(float v) { return v < .0031308f ? 12.92f * v : 1.055f * std::pow(v, 1 / 2.4f) - .055f; }
} // namespace

bool Fleet::isGate(const SceneObject &object)
{
	return object.type && std::string_view(object.type) == GATE;
}

// All of its shapes, or the gate keeps its classic picture.
bool Fleet::findGate()
{
	for (size_t i = 0; i < gateParts.size(); i++)
	{
		auto part = gateParts[i] = find(GATE + std::string(":") + GATE_PARTS[i]);
		if (!part || part->parts.empty())
			return false;
		if (part->size && !part->full[0] && !loadPictures(*part, part->full, part->size))
			return false;
		part->lastClose = frames;
	}
	return true;
}

bool Fleet::drawGates(const SceneFrame &frame, const CityCamera &camera)
{
	if (gates.empty())
		return true;
	if (!glass)
	{
		glass = ExplorerGL::link(gateVertex, gateGlass);
		bars = ExplorerGL::link(gateVertex, gateBars);
		bubble = ExplorerGL::link(gateVertex, gateBubble);
		sparks = ExplorerGL::link(sparkVertex, sparkFragment);
		if (!glass || !bars || !bubble || !sparks)
			return false;
	}
	const double yaw = camera.yaw * City3D::pi / 180, pitch = camera.pitch * City3D::pi / 180;
	const glm::vec4 basis(cos(yaw), sin(yaw), sin(pitch), sqrt(2. / 3) * cos(pitch));
	const glm::vec2 scale(2 * camera.scale / frame.city.width,
	                      2 * camera.scale / frame.city.height);

	std::vector<Gate> visible;
	for (const auto *object : gates)
	{
		const auto &at = object->position;
		const float x = float(at[0] - camera.center.x), y = float(at[1] - camera.center.y),
		            z = float(at[2] - camera.center.z), along = x * basis.x + y * basis.y;
		Gate gate;
		gate.origin = {(x * basis.y - y * basis.x) * scale.x,
		               (z * basis.w - along * basis.z) * scale.y};
		gate.depth = along * basis.w + z * basis.z;
		gate.time = float(std::fmod(frame.seconds, LOOP));
		gate.pulse = .5f + .5f * sin(gate.time * 8 * pi / float(LOOP) + at[0] * .03f);
		const float age = object->crossed;
		if (object->crossing && age < CROSSING)
		{
			const auto cube = [](float v) { return v * v * v; };
			const float fall = std::max(0.f, (age - 2) / (CROSSING - 2)),
			            dim = std::max(0.f, 1 - age / .45f);
			gate.flash = dim * dim;
			gate.open =
			    (1 - cube(1 - std::min(1.f, age / .22f))) * (1 - fall * fall * (3 - 2 * fall));
			if (age < .5f)
			{
				gate.waves = 1;
				gate.wave = {object->crossing > 0 ? age * 2 : 1 - age * 2, 1 - age * 2};
			}
		}
		visible.push_back(gate);
	}
	std::sort(visible.begin(), visible.end(),
	          [](const Gate &a, const Gate &b) { return a.depth < b.depth; });

	const auto &ball = *gateParts[Bubble];
	const float middle = (ball.low.y + ball.high.y) / 2, radius = ball.high.x;
	const auto draw = [&](GLuint program, int which, const Gate &gate, float strength, Look look)
	{
		const auto &model = *gateParts[which];
		const auto &part = model.parts.front();
		const auto at = [program](const char *name) { return glGetUniformLocation(program, name); };
		glUseProgram(program);
		glBindVertexArray(model.mesh);
		glActiveTexture(GL_TEXTURE0 + BASE);
		glBindTexture(GL_TEXTURE_2D, model.full[0]);
		for (auto [name, unit] : {std::pair{"image", SCENE}, {"depthMap", DEPTH}, {"base", BASE}})
			glUniform1i(at(name), unit);
		glUniform4f(at("basis"), basis.x, basis.y, basis.z, basis.w);
		glUniform2f(at("scale"), scale.x, scale.y);
		glUniform2f(at("origin"), gate.origin.x, gate.origin.y);
		glUniform3f(at("tint"), shown(part.glow[0]), shown(part.glow[1]), shown(part.glow[2]));
		glUniform1i(at("count"), gate.waves);
		glUniform2f(at("waves"), gate.wave.x, gate.wave.y);
		for (auto [name, value] : {std::pair{"depth", gate.depth},
		                           {"seconds", gate.time},
		                           {"pulse", gate.pulse},
		                           {"middle", middle},
		                           {"strength", strength},
		                           {"turn", look.turn},
		                           {"grow", look.grow},
		                           {"swell", look.swell},
		                           {"lift", look.lift},
		                           {"side", look.side},
		                           {"ring", look.ring},
		                           {"flash", look.flash},
		                           {"kind", look.kind}})
			glUniform1f(at(name), value);
		if (program == sparks)
			glDrawElementsInstanced(GL_TRIANGLES, part.count, GL_UNSIGNED_INT, nullptr, SPARKS);
		else
			glDrawElements(GL_TRIANGLES, part.count, GL_UNSIGNED_INT, nullptr);
	};

	// The scene's depth is in a texture, so this buffer is free to sort a gate.
	glDepthMask(GL_TRUE);
	glClear(GL_DEPTH_BUFFER_BIT);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
	for (const auto &gate : visible)
	{
		// One turn in 32 pictures, clockwise as in the sprite. The marble turns the other way,
		// once in a loop.
		const float turn = -.11f - gate.time * 3.53429174f;
		const float solid = gateParts[Pyramid]->opacity, film = ball.opacity * gate.open;
		Look around, body, edge;
		around.turn = gate.time * 2 * pi / float(LOOP);
		around.grow = .35f + .65f * gate.open;
		body.turn = edge.turn = turn;
		glDisable(GL_DEPTH_TEST);
		around.side = body.side = -1;
		if (gate.open > .01f)
			draw(bubble, Bubble, gate, film, around);
		draw(glass, Pyramid, gate, solid, body);
		edge.swell = .4f;
		draw(bars, Edges, gate, .25f, edge);
		around.side = body.side = 1;
		glEnable(GL_DEPTH_TEST);
		glDepthMask(GL_TRUE);
		draw(glass, Pyramid, gate, solid, body);
		glDepthMask(GL_FALSE);
		edge.swell = .3f;
		draw(bars, Edges, gate, .3f, edge);
		Look blue;
		blue.kind = 1;
		draw(sparks, Cool, gate, 1, blue);
		draw(sparks, Hot, gate, 1, {});
		glDisable(GL_DEPTH_TEST);
		if (gate.open > .01f)
			draw(bubble, Bubble, gate, film, around);
		if (gate.waves)
		{
			Look wave;
			wave.ring = gate.wave.y;
			wave.grow = (9 + 17 * gate.wave.x) / radius;
			draw(bubble, Bubble, gate, ball.opacity, wave);
		}
		if (gate.flash > .01f)
		{
			// Lifted towards the eye, so it covers the ship in the gate too.
			Look burst;
			burst.flash = gate.flash;
			burst.lift = 24;
			burst.grow = 2.3f - .3f * (1 - gate.flash);
			draw(bubble, Bubble, gate, ball.opacity, burst);
		}
	}
	glDepthMask(GL_TRUE);
	glDisable(GL_BLEND);
	glBindVertexArray(0);
	return glGetError() == GL_NO_ERROR;
}
} // namespace OpenApoc

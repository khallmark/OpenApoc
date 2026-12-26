#pragma once

#include "citylight.h"
#include "scene.h"
#include <GLES3/gl3.h>
#include <array>
#include <functional>
#include <random>
#include <vector>

namespace OpenApoc
{
// What lies between the lit city and the screen: reflections, rain, lightning and the glow
// of lamps. A port of reflections.js, storm.js and the overview's weather in study.js. It
// runs on the clock on the wall and never touches the game.
class Air
{
  public:
	// Draw the finished picture from the scene's colour, normals and depth. The camera is
	// the one that drew them.
	// Gates bend the finished city behind them, and the rain falls in front of both.
	bool draw(const std::array<unsigned, 3> &targets, const CityCamera &camera,
	          const SceneFrame &frame, const CityLight &light, const CityLightMap &map,
	          const std::function<bool()> &gates);

  private:
	struct Vertex
	{
		Vec2<float> position, edge;
	};
	GLuint mirrors = 0, glow = 0, lines = 0, plain = 0, strip = 0, buffer = 0;
	GLuint glowPicture = 0, glowFrame = 0;
	Vec2<int> glowSize{};
	std::vector<Vertex> vertices;

	std::minstd_rand dice;
	double started = 0, next = 0; // seconds
	bool hit = false;
	Vec3<double> impact{};
	std::vector<std::pair<Vec2<float>, Vec2<float>>> channel; // in screen heights from the hit
	std::vector<std::vector<Vec3<double>>> arcs;

	bool prepare();
	double random(double from, double to);
	void strike(const CityCamera &camera, Vec2<int> size, const CityLightMap &map);
	void branch(Vec2<float> from, Vec2<float> way, int depth);
	void line(Vec2<float> from, Vec2<float> to, float width, float strength);
	void flush(Vec2<int> size, Vec3<float> color, bool add);
	void rain(Vec2<int> size, double time);
	void bolt(const CityCamera &camera, Vec2<int> size, float flash);
	bool shine(Vec2<int> size, float strength);
};
} // namespace OpenApoc

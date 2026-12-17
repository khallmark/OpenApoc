#pragma once

#include "game/ui/tileview/explorergl.h"
#include "library/sp.h"
#include <array>
#include <boost/property_tree/ptree.hpp>
#include <glm/mat4x4.hpp>
#include <string>
#include <vector>

namespace OpenApoc
{
struct CharacterImage
{
	int width = 0, height = 0;
	std::vector<Colour> pixels;
	explicit CharacterImage(const std::string &path);
};

struct CharacterView
{
	double yaw = 45, pitch = 30, zoom = 1, clock = 0;
	int mode = 0;
};

struct Character : private ExplorerGL
{
	std::string root;
	std::string reference;
	boost::property_tree::ptree catalog;
	std::vector<int> ids;
	Vec2<double> extent, spriteExtent;
	int cell = 0, frames = 0, duration = 0, nearest = 0;
	double scale = 0;
	bool portrait = false;
	double portraitYaw = 0;
	Vec2<double> artOffset{};
	explicit Character(std::string root);
	static std::string artwork(const std::string &key);
	void load(const std::string &key, const std::string &pose, const std::string &surface);
	void render(const CharacterView &view, Vec2<int> size, Colour *pixels);

  private:
	struct Study;
	sp<Study> study;
	bool articulated = false;
	void loadStudy(const std::string &key, double swing);
	void drawStudy(const CharacterView &view, Vec2<int> size, const glm::dmat4 &camera,
	               const glm::mat4 &projection, Colour *pixels);
	GLuint hull = 0, plate = 0, vao = 0, vertices = 0, indices = 0;
	int triangles = 0;
	bool sculpt = false;
	std::vector<Vec2<double>> offsets;
	std::vector<std::array<double, 81>> grid;
};
int roster(SDL_Window *window, const std::string &root, const std::string &key);
int characterFrames(const std::string &root);
} // namespace OpenApoc

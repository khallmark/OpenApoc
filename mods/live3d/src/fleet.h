#pragma once

#include "citylight.h"
#include "scene.h"
#include <GLES3/gl3.h>
#include <fstream>
#include <glm/mat4x4.hpp>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace OpenApoc
{
// The upward faces of the drawn city, to set wheels on. The ramps and bridges that the
// player sees are smoother than the blocks which the game drives on.
class Ground
{
  public:
	explicit Ground(const CityMesh &mesh);
	// The highest one within reach of a wheel at this height.
	std::optional<float> height(Vec3<double> point) const;

  private:
	const std::vector<City3D::Instance> &items;
	std::vector<std::vector<int>> cells; // instances over each tile
};

// Vehicles, their equipment and classic pictures, drawn into the live city. Models come
// from the pack written by tools/bake_live3d.py. Call draw() with the city's context.
class Fleet
{
  public:
	explicit Fleet(const std::string &pack);
	using Fire = std::map<const SceneMount *, const SceneFire *>;
	bool muzzle(const SceneObject &object, const SceneFire &fire, const Ground &ground,
	            float *tip) const;
	// The camera is the city's. Without a light, use the viewer's fixed one.
	bool draw(SceneFrame &frame, const CityCamera &camera, const CityLight *light,
	          const Ground &ground, const Fire &fire);
	bool empty() const { return models.empty(); }
	void drawCurtain(const SceneFrame &frame, const CityCamera &camera,
	                 const std::vector<City3D::Instance> &walls, const std::vector<int> &built);
	static bool isGate(const SceneObject &object);
	static bool isWreckPlume(const SceneObject &object);
	// Draw the gates that draw() found, over the finished picture of the city. Its colour and
	// depth are on the texture units of Air. See gates.cpp.
	bool drawGates(const SceneFrame &frame, const CityCamera &camera);

  private:
	struct Part
	{
		int level, first, count;
		bool textured;
		float color[3], metalRough[2], glow[3];
		bool works; // its glow follows the engine or weapon
		int move;   // one past its index, or zero
	};
	// A fan turns about its Z axis. A flame grows from its root on it, and a gun kicks
	// back along it.
	struct Move
	{
		enum Kind
		{
			Fan,
			Flame,
			Recoil,
			Rotor
		} kind;
		float root, radius;
		glm::mat4 place;
	};
	struct Slot
	{
		bool hidden;
		glm::mat4 place;
	};
	// How a weapon flashes, with one muzzle for each barrel.
	struct Weapon
	{
		bool launcher = false, beam = false;
		float size = 0;
		glm::vec3 color{};
		std::vector<glm::vec3> muzzles;
	};
	struct Halo
	{
		glm::vec3 center;
		float radius;
		glm::vec3 color;
	};
	struct Model
	{
		int64_t vertices = 0, indices = 0, pixels = 0;
		int vertexCount = 0, indexCount = 0, size = 0;
		std::vector<Part> parts;
		std::vector<float> errors; // of each simpler level, in model units
		std::map<int, Slot> slots;
		std::vector<Move> moves;
		Weapon weapon;
		std::vector<Halo> halos;
		std::string device; // what it shows outside the hull: lamps, sight or nothing
		glm::vec3 deviceColor{};
		glm::vec3 low{}, high{};
		std::vector<glm::vec3> ends; // the outermost points to port, starboard, up and ahead
		std::optional<glm::vec3> exhaust;
		GLuint mesh = 0;
		// Small pictures stay loaded. Full ones are only for close views.
		std::array<GLuint, 3> small{}, full{};
		float lowest = 0; // below the origin, in library units
		float opacity = 1;
		int lastClose = 0;
		bool broken = false;
	};
	struct Piece
	{
		Model *model;
		glm::mat4 place;
		int level;
		float thrust, burner, shot; // seconds since its shot
		const SceneFire *fire = nullptr;
	};
	// A piece of light, added to what is behind it.
	struct Glow
	{
		int shape;
		GLuint picture;
		glm::mat4 place;
		glm::vec3 color;
		float strength;
	};
	// Light that a craft's own fire throws on it.
	struct Lamp
	{
		glm::vec3 at;
		float reach;
		glm::vec3 color;
	};
	struct Craft
	{
		size_t end; // one past its last piece
		glm::vec3 floor;
		float opacity;
		std::vector<Lamp> lamps;
	};

	std::ifstream file;
	std::streamoff start = 0;
	std::unordered_map<std::string, Model> models;
	std::set<std::string> reported;
	std::unordered_map<uint64_t, std::pair<GLuint, int>> pictures; // texture and last frame
	// By the vehicle's name: the frame it was last drawn in, and the model and level on each mount.
	std::unordered_map<std::string, std::pair<int, std::map<int, std::pair<const Model *, int>>>>
	    levels;
	GLuint surface = 0, flat = 0, plain = 0;
	GLuint curtain = 0, sections = 0;
	// A dimension gate: its shapes in the order of GATE_PARTS, and what this frame shows of it.
	static constexpr const char *GATE_PARTS[] = {"bubble", "pyramid", "edges", "cool", "hot"};
	std::array<Model *, 5> gateParts{};
	std::vector<const SceneObject *> gates;
	GLuint glass = 0, bars = 0, bubble = 0, sparks = 0;
	bool findGate();
	GLuint plume = 0, spot = 0, net = 0;
	std::vector<Glow> glows;
	int frames = 0;
	double seconds = 0;

	bool prepare();
	bool load(const std::string &type, Model &model);
	bool loadPictures(Model &model, std::array<GLuint, 3> &to, int limit);
	Model *find(const std::string &type);
	// Tell once why a craft keeps its sprite.
	void report(const std::string &problem);
	void makePictures();
	// Uneven but the same for the same moment of the game.
	float flicker(int k) const;
	float breath() const;
	float charge(float shot) const;
	static glm::mat4 barrelPose(const glm::mat4 &place, const Model &model, const SceneFire *fire,
	                            float shot);
	// Where a part is now, or nothing if it does not show.
	std::optional<glm::mat4> placed(const Piece &piece, const Part &part) const;
	bool assemble(const SceneObject &object, double scale, const Ground &ground,
	              std::vector<Piece> &pieces, glm::vec3 &floor, const Fire &fire);
	// Add the light of a craft's engines, weapons and devices.
	void work(const SceneObject &object, const std::vector<Piece> &pieces, size_t first,
	          Craft &craft);
	void setLight(const SceneFrame &frame, const CityLight *light);
	void setLamps(const Craft &craft);
	void drawModel(const Piece &piece, double scale, float opacity);
	void drawGlows();
	void drawSprite(const SceneObject &object, const SceneFrame &frame);
	void drawPlume(const SceneObject &object, const SceneFrame &frame);
};
} // namespace OpenApoc

#pragma once

#include "battlescene.h"
#include "groundfx.h"
#include "groundgl.h"
#include <GLES3/gl3.h>
#include <array>
#include <fstream>
#include <functional>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace OpenApoc
{
// Add a sprite of ground/effects.js: its place, tint and kind. The ground viewer also cuts its
// blasts at the walls of their room. The game has already decided where these go, so the room
// is open on every side.
void addSprite(std::vector<float> &to, const GroundCamera &camera,
               const std::array<float, 11> &sprite);

glm::vec3 releasedPosition(const BattleFrame &frame, const Release &release, glm::vec3 point,
                           float distance);

// The people, aliens and items of a battle, drawn into the ground scene. Models come from the
// pack written by tools/bake_battle_models.py. Poses follow the game's own animation state and
// nothing else: no clock of its own, no staged moves.
class People
{
  public:
	explicit People(const std::string &pack);
	bool empty() const { return models.empty(); }
	// What the pack was baked from, see ground/stamps.mjs. Empty in older packs.
	std::string stamp;
	// Call from GroundCamera::actors. Marks what it drew and adds the contact shadows.
	// With `riders`, draw only the units on lifts again, over the beam.
	bool draw(BattleFrame &frame, const GroundCamera &camera, Vec2<int> size,
	          const GroundStage &stage, GroundFx &fx, bool riders = false);

  private:
	struct Track
	{
		int name, path, count;
		int64_t times, values;
		bool step;
	};
	struct Clip
	{
		float duration;
		std::vector<Track> tracks;
	};
	struct Node
	{
		int name, parent;
		glm::vec3 at, size;
		glm::quat turn;
	};
	struct Skin
	{
		std::vector<int> joints;
		int64_t inverse;
	};
	struct Part
	{
		std::string name;
		int level, node, skin, first, count;
		bool textured;
		float color[3], metalRough[2], glow[3], opacity;
	};
	struct Model
	{
		std::string id, kind, art;
		bool humanoid = false;
		bool alienFinale = false;
		int hands = 1;
		std::vector<Node> nodes;
		std::vector<Skin> skins;
		std::vector<Part> parts;
		std::vector<float> errors; // of each simpler level, in model units
		int level = -1;            // drawn now; one zoom serves the whole battle
		std::map<std::string, Clip> clips;
		int64_t vertices = 0, indices = 0, pictures = 0;
		int vertexCount = 0, indexCount = 0, size = 0;
		GLuint mesh = 0;
		std::array<GLuint, 3> textures{};
		bool broken = false;
	};
	struct Step
	{
		std::string clip;
		float time, weight; // time from 0 to 1 when `share`, else in seconds
		bool share = false;
	};
	using Pose = std::vector<glm::mat4>;
	// Who is drawn for a unit: its body and the suits on it, null where it wears none.
	struct Outfit
	{
		Model *body = nullptr;
		std::array<Model *, 5> worn{};
	};
	// The top of a lying body around its feet, one height for each square texel.
	using Relief = std::vector<float>;
	struct Lying
	{
		const SceneUnit *unit;
		const Relief *relief;
		glm::mat4 inverse; // from the map to the body
		float base, share; // height of the floor it lies on; how far it has fallen
	};
	// How high the bodies below a point of the model reach.
	using Under = std::function<float(const glm::vec3 &)>;

	std::ifstream file;
	int64_t base = 0;
	std::vector<float> floats; // the clips' data, read once
	std::unordered_map<int64_t, size_t> loaded;
	std::map<std::string, Clip> shared;
	std::map<std::string, Model> models;
	std::unordered_map<std::string, std::vector<Model *>> covers;
	std::vector<std::string> names;
	std::map<std::string, Relief> reliefs;
	std::vector<Lying> lying; // of the frame being drawn
	GLuint program = 0;
	std::unordered_map<std::string, GLint> places;

	GLint at(const char *name);
	size_t numbers(int64_t offset, size_t count);
	Model *find(const char *type, const char *look = nullptr);
	const Clip *clip(const Model &model, const std::string &name) const;
	bool load(Model &model);
	bool prepare();
	Pose pose(const Model &model, const std::vector<Step> &steps, float lean,
	          const glm::vec3 *support, const Under &under = nullptr, float stiff = 0) const;
	std::vector<Step> steps(const SceneUnit &unit, const Model &model, int hands,
	                        double seconds) const;
	Outfit outfit(const SceneUnit &unit);
	glm::mat4 placed(const Model &model, int node, const Pose &pose, const Model *wearer) const;
	const Relief &relief(const SceneUnit &unit, const Outfit &outfit);
	void render(Model &model, const Pose &pose, const glm::mat4 &place, float opacity,
	            const char *only = nullptr, const Model *wearer = nullptr);
	static std::vector<Step> finale(double seconds, bool left);
	bool person(SceneUnit &unit, const GroundCamera &camera, double seconds, GroundFx &fx,
	            bool leftWing);
	bool item(const char *type, const glm::mat4 &place, float opacity, SceneUnit *holder = nullptr);
};
} // namespace OpenApoc

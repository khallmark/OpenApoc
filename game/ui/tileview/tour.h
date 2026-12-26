#pragma once

#include "library/strings.h"
#include "library/vec.h"

namespace OpenApoc
{

class Event;
class GameState;

// The Demo tour: every city, the Alien Dimension and every battle map, then staged battles
// that use each weapon. One tour runs at a time. The city and battle views ask it for the
// camera right before they draw and tell it when the simulation has moved. Shots are timed in
// simulation ticks and every game starts from the same seed, so each run looks the same.
class Tour
{
  public:
	// A camera as both views store it: tiles, degrees and pixels per scene unit.
	struct Pose
	{
		Vec3<float> center;
		double yaw, pitch, scale;
	};

	static bool running();
	static bool paused();
	// Load the first shot over the current stage. Leaving the tour returns to that stage.
	static void start(const UString &shot = "");

	// `tile` is the size of a map tile in the units that `scale` counts pixels for.
	static Pose pose(Vec2<int> window, Vec3<int> map, Vec3<double> tile);
	// The highest floor of a battle map to draw.
	static int floor(int floors);
	static void update(GameState &state);
	// True if the event must not reach the view.
	static bool eventOccurred(Event *e);
	static void render();
};

} // namespace OpenApoc

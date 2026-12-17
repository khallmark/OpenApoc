#pragma once

#include "game/ui/tileview/citymesh.h"
#include <optional>
#include <random>

namespace OpenApoc
{
// Poses are in the viewer's voxel coordinates, angles in radians. The preview
// encounter is independent of GameState, including while manually piloting.
struct FlightView
{
	struct Pose
	{
		City3D::Point position;
		double angle, bank = 0, pitch = 0;
	};
	struct Pulse
	{
		City3D::Point from, to;
		int target, source, end;
	};
	std::array<Pose, 4> actors{};
	std::vector<Pulse> pulses;
	int rider = 0, ticks = 0, model = -1, offset = 0;
	double quality = 1;
	bool moving = false, compact = false;
	Vec2<int> window;
	CityCamera camera;
	void hangar(int index, double yaw, double pitch, double radius, double zoom, double top,
	            double bottom, double density);
};

class CityFlight
{
  public:
	using Point = City3D::Point;
	struct Leg
	{
		Point end;
		double yaw, omega, speed;
		int turns, move;
	};
	struct Actor : FlightView::Pose
	{
		double speed, range, radius, turn;
		int altitude = 6, mode = 1, target = -1, nextAction = 0, nextPulse = 0, retry = 0;
		const char *action = "Patrol";
		std::optional<Leg> goal;
		std::optional<Point> waypoint;
	};
	std::array<Actor, 4> actors{};
	std::vector<FlightView::Pulse> pulses;
	int ticks = 0, rider = 0;
	bool following = true, paused = false;
	double angle = City3D::pi / 2, tilt = .105;
	CityFlight(const std::vector<uint8_t> &height, Vec2<int> downtown,
	           uint32_t seed = std::random_device{}());
	void advance(double seconds, int forward, int turn, int up);
	FlightView view(Vec2<int> window) const;

  private:
	std::vector<uint8_t> roofs;
	Vec2<int> downtown;
	uint32_t seed;
	double remainder = 0;
	double random();
	bool clear(Point p, double radius) const;
	bool corridor(Point a, Point b, double radius) const;
	bool visible(const Actor &v) const;
	bool available(const Actor &v, Point p) const;
	std::optional<Point> route(const Actor &v, Point target) const;
	std::optional<Point> decide(Actor &v);
	void move(Actor &v);
};
} // namespace OpenApoc

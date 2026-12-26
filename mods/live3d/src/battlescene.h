#pragma once

// One picture of the battle for the renderer, worked out from the game's OAMapFrame by
// battlemodule.cpp. Whatever the current player may not see is missing here. Do not guess at it.
//
// Lengths are texels of the tactical map: a tile is 24 x 24 x 20, z points up.
#include "game/ui/tileview/mapframe_api.h"
#include "scene.h"

namespace OpenApoc
{
enum PartKind
{
	Ground_,
	LeftWall,
	RightWall,
	Feature
};

struct BattlePart
{
	uint16_t x, y, z;
	uint8_t kind, number;
};

struct MovingPart
{
	float position[3];
	int32_t kind, number;
	float open; // 0 closed to 1 open; always 0 for what falls
};

struct SceneUnit
{
	const char *type;          // AGENTTYPE_*
	const char *look;          // the picture set of its body, which tells variants apart
	const char *armour[5];     // body, helmet, left arm, right arm, legs: AEQUIPMENTTYPE_* or null
	const char *item;          // in its hands: AEQUIPMENTTYPE_* or null
	float position[3], facing; // the feet; radians clockwise from north
	int32_t body, nextBody, hand, nextHand; // OABody, OAHand
	float bodyDone, handDone;               // how far the change is, 0 to 1
	int32_t gait;                           // OAGait
	float stride;                           // place in the walking cycle, 0 to 1
	float aim;                              // radians above level
	float phase;                            // keeps idle units out of step
	float ground;                           // height of its shadow; negative for none
	int32_t large, cloaked, lift;           // lift: on a lift, whose beam must not hide it
	int32_t drawn;                          // written by the renderer: Drawn
	float muzzle[3];                        // written with the posed weapon, in map texels
	int32_t hasMuzzle;
};

struct Release
{
	int32_t firer; // one-based index in units, zero if not visible or weapon changed
	float launch[3], tip[3];
	int32_t tipKnown;
};

struct SceneItem
{
	const char *type; // AEQUIPMENTTYPE_*
	float position[3], facing;
	int32_t drawn; // written by the renderer: Drawn
	Release release;
};

enum CloudKind
{
	FireCloud,
	SmokeCloud,
	BlastCloud,
	ImpactCloud
};

struct Cloud
{
	int32_t kind; // CloudKind
	float position[3], radius, color[3], alpha;
	float age; // 0 to 1 of its life
	float seed;
};

struct SceneShot
{
	float from[3], to[3], color[3], width;
	Release release;
	float seconds;
	float tracer; // maximum length of a solid round's tracer; zero for energy trails
};

struct BattleFrame
{
	const char *tileset; // such as 01senate
	int32_t size[3];     // of the map in tiles
	const BattlePart *parts;
	int32_t partCount;
	uint64_t revision; // changes with the parts
	const MovingPart *moving;
	int32_t movingCount;
	SceneUnit *units;
	int32_t unitCount;
	SceneItem *items;
	int32_t itemCount;
	const Cloud *clouds;
	int32_t cloudCount;
	const SceneShot *shots;
	int32_t shotCount;
	const SceneLight *lights;
	int32_t lightCount;
	// Orthographic, in degrees. 45, 30 and sqrt(2) reproduce the classic projection. The
	// center is the point in the middle of the screen.
	double yaw, pitch, scale, center[3];
	int32_t level;       // draw the floors below this one
	int32_t solo, walls; // only the top one of them; draw walls
	int32_t width, height;
	double seconds;   // of the game's clock
	int32_t outdated; // written by the renderer: its packs were baked from other models
};
} // namespace OpenApoc

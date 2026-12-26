#pragma once

// One picture of the City for the renderer, worked out from the game's OAMapFrame by module.cpp.
//
// Lengths are voxels of the original map: a tile is 32 x 32 x 16 and (0,0,0) is the corner of game
// tile (20,20,1), inside the border that the extractor adds.
#include <cstdint>

namespace OpenApoc
{
struct CityTile
{
	uint8_t sprite[65 * 49], solid[32 * 32 * 16], general, building;
};

struct CityFrame
{
	// Original map coordinates: (0,0,0) is game tile (20,20,1). x is fastest.
	const CityTile *tiles; // 960 entries; zero is empty
	const int32_t *layout; // 100 x 100 x 10
	const int32_t *lots;   // half-open x0,y0,x1,y1 rectangles
	int32_t lotCount;
	const uint8_t *palette; // 256 RGBA entries
	int32_t dusk;
	int32_t width, height, originX, originY; // projected map origin in display pixels
};

struct SceneImage
{
	const uint8_t *rgba; // top down; valid until the next call on this instance
	int32_t width, height, x, y;
	uint64_t revision; // city image identity, independent of translation
};

struct SceneMount
{
	const char *type; // VEQUIPMENTTYPE_*
	int32_t slot;     // position in the vehicle type's equipment layout, -1 for inside
	float shot;       // seconds since this weapon fired; negative when long ago
};

struct ScenePicture
{
	const uint8_t *rgba; // straight alpha; null when there is no picture
	int32_t width, height;
	float x, y;   // top left from the projected position, in pixels at scale sqrt(2)
	uint64_t key; // equal keys have equal pixels for the life of the instance
};

enum Drawn
{
	NotDrawn,
	DrawnModel,
	DrawnSprite
};

struct SceneObject
{
	const char *id;   // the game's name for this vehicle; null for an effect
	const char *type; // VEHICLETYPE_*; null when only the sprite may be used
	const SceneMount *mounts;
	int32_t mountCount; // -1 when the player may not know the equipment
	float position[3];
	int32_t road;        // drives on the city's surface, which the renderer may follow
	float facing;        // radians clockwise from north
	float bank, pitch;   // radians; positive leans left and climbs
	float thrust;        // 0 to 1, for engines
	float burner;        // 0 to 1, how far the full flame of a fast craft has grown
	float health;        // 0 to 1
	float shield, hit;   // what is left of the shield and how recently it was struck,
	                     // 0 to 1; both zero when the player may not know of it
	int32_t aiming;      // has a target to attack; zero when the player may not know
	float shadow;        // height of the ground below, which carries the shadow and keeps
	                     // a model from sinking in; negative for none
	uint8_t tint[4];     // of the picture; its alpha also fades a model
	ScenePicture sprite; // the classic picture for this camera, for objects without a model
	int32_t drawn;       // written by the renderer: Drawn
	int32_t cell;        // where a falling part of the city stood, one more than its index in
	                     // the layout; zero for everything else. A part that still stands but
	                     // is about to fall has no sprite.
	int32_t crossing;    // of a dimension gate, whose type is DOODAD_6_DIMENSION_GATE: 1 when a
	                     // craft last came out of it, -1 when one went in, 0 for neither
	float crossed;       // seconds since then
};

struct SceneLight
{
	float position[3], tail[3]; // the tail runs from the position to the end of a beam
	float color[3], radius;
};

enum Weather
{
	Clear,
	Rain,
	Storm
};

struct SceneFade
{
	int32_t number; // where it stands, see SceneFrame::faded
	float opacity;
};

struct SceneFrame
{
	CityFrame city; // originX and originY are unused
	// Orthographic. 45, 30 and sqrt(2) reproduce the classic projection. The city keeps
	// its full height from every angle, whatever it hides.
	double yaw, pitch, scale, center[3];
	// 100 x 100 x 10 like the layout: which of these models each part belongs to, or zero.
	// Null when there are none. The farthest from the viewer comes first. Only their outer
	// surface shows, never the inside.
	const uint8_t *faded;
	const SceneFade *fades;
	int32_t fadeCount;
	SceneObject *objects;
	int32_t objectCount;
	// Light the city by the game's clock instead of by its fading palette. The weather
	// is only a look: the game has none.
	int32_t dynamic, weather; // Weather
	double hour;
	const uint8_t *dayPalette, *duskPalette; // 256 RGBA entries each
	const SceneLight *lights;
	int32_t lightCount;
	double seconds; // of the game's clock, for what turns and flickers
	// The city as it was before any damage, like city.layout, and whether it is that of the
	// Alien Dimension.
	const int32_t *untouched;
	int32_t dimension;
};

struct SceneFire
{
	const SceneMount *mount;
	float target[3]; // city voxels
	uint32_t barrel, rounds;
};
} // namespace OpenApoc

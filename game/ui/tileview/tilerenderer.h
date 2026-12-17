#pragma once

// Native mod boundary. Export openapoc_tile_renderer_v1; a different ABI needs
// a different symbol. No C++ ownership, game pointers or graphics handles cross it.
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

	typedef struct OACityTile
	{
		uint8_t sprite[65 * 49], solid[32 * 32 * 16], general, building;
	} OACityTile;

	typedef struct OACityFrame
	{
		// Original map coordinates: (0,0,0) is game tile (20,20,1). x is fastest.
		const OACityTile *tiles; // 960 entries; zero is empty
		const int32_t *layout;   // 100 x 100 x 10
		const int32_t *lots;     // half-open x0,y0,x1,y1 rectangles
		int32_t lotCount;
		const uint8_t *palette; // 256 RGBA entries
		int32_t dusk;
		int32_t width, height, originX, originY; // projected map origin in display pixels
	} OACityFrame;

	typedef struct OATileImage
	{
		const uint8_t *rgba; // top down; valid until the next call on this instance
		int32_t width, height, x, y;
		uint64_t revision; // city image identity, independent of translation
	} OATileImage;

	enum OAObjectKind
	{
		OA_GROUND,
		OA_LEFT_WALL,
		OA_RIGHT_WALL,
		OA_FEATURE,
		OA_UNIT,
		OA_VEHICLE
	};

	typedef struct OATileObject
	{
		int32_t kind, facing; // clockwise from north in 45 degree steps
		const char *id, *pose;
	} OATileObject;

	typedef struct OATileRendererV1
	{
		// One instance per view. Inputs are borrowed only during the call. Never
		// throw across this boundary. Return zero for classic fallback.
		void *(*create)(const char *modDirectory);
		void (*destroy)(void *instance);
		// City pixels use A=0 for empty and 1..10 for the game draw layer.
		// x,y position the image's top left in screen coordinates.
		int (*city)(void *instance, const OACityFrame *frame, OATileImage *image);
		// Static RGBA replacement cached per object descriptor in painter order.
		// x,y are relative to the object's projected draw centre.
		int (*object)(void *instance, const OATileObject *object, OATileImage *image);
	} OATileRendererV1;

	const OATileRendererV1 *openapoc_tile_renderer_v1(void);

#ifdef __cplusplus
}
#endif

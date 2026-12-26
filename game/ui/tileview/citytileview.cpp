#include "game/ui/tileview/citytileview.h"
#include "framework/data.h"
#include "framework/event.h"
#include "framework/framework.h"
#include "framework/image.h"
#include "framework/keycodes.h"
#include "framework/palette.h"
#include "framework/renderer.h"
#include "game/state/city/agentmission.h"
#include "game/state/city/base.h"
#include "game/state/city/building.h"
#include "game/state/city/city.h"
#include "game/state/city/scenery.h"
#include "game/state/city/vehicle.h"
#include "game/state/city/vehiclemission.h"
#include "game/state/gamestate.h"
#include "game/state/rules/city/citycommonimagelist.h"
#include "game/state/rules/city/scenerytiletype.h"
#include "game/state/rules/city/vehicletype.h"
#include "game/state/shared/agent.h"
#include "game/state/shared/doodad.h"
#include "game/state/shared/organisation.h"
#include "game/state/tilemap/collision.h"
#include "game/state/tilemap/tileobject_scenery.h"
#include "game/state/tilemap/tileobject_vehicle.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>

namespace OpenApoc
{
CityTileView::CityTileView(TileMap &map, Vec3<int> isoTileSize, Vec2<int> stratTileSize,
                           TileViewMode initialMode, Vec3<float> screenCenterTile,
                           GameState &gameState)
    : TileView(map, isoTileSize, stratTileSize, initialMode),
      day_palette(fw().data->loadPalette("xcom3/ufodata/pal_01.dat")),
      twilight_palette(fw().data->loadPalette("xcom3/ufodata/pal_02.dat")),
      night_palette(fw().data->loadPalette("xcom3/ufodata/pal_03.dat")), state(gameState)
{
	std::vector<sp<Palette>> newPal;
	newPal.resize(3);
	for (int j = 0; j <= 15; j++)
	{
		colorCurrent = j;
		newPal[0] = mksp<Palette>();
		newPal[1] = mksp<Palette>();
		newPal[2] = mksp<Palette>();

		for (int i = 0; i < 255 - 4; i++)
		{
			newPal[0]->setColour(i, day_palette->getColour(i));
			newPal[1]->setColour(i, twilight_palette->getColour(i));
			newPal[2]->setColour(i, night_palette->getColour(i));
		}
		for (int i = 0; i < 3; i++)
		{
			// Yellow color, for owned indicators, pulsates from (3/8r 3/8g 0b) to (8/8r 8/8g 0b)
			newPal[i]->setColour(255 - 3, Colour((colorCurrent * 16 * 5 + 255 * 3) / 8,
			                                     (colorCurrent * 16 * 5 + 255 * 3) / 8, 0));
			// Red color, for enemy indicators, pulsates from (3/8r 0g 0b) to (8/8r 0g 0b)
			newPal[i]->setColour(255 - 2, Colour((colorCurrent * 16 * 5 + 255 * 3) / 8, 0, 0));
			// Pink color, for neutral indicators, pulsates from (3/8r 0g 3/8b) to (8/8r 0g 8/8b)
			newPal[i]->setColour(255 - 1, Colour((colorCurrent * 16 * 5 + 255 * 3) / 8, 0,
			                                     (colorCurrent * 16 * 5 + 255 * 3) / 8));
			// Blue color, for misc. indicators, pulsates from (0r 3/8g 3/8b) to (0r 8/8g 8/8b)
			newPal[i]->setColour(255 - 0, Colour(0, (colorCurrent * 16 * 5 + 255 * 3) / 8,
			                                     (colorCurrent * 16 * 5 + 255 * 3) / 8));
		}

		mod_day_palette.push_back(newPal[0]);
		mod_twilight_palette.push_back(newPal[1]);
		mod_night_palette.push_back(newPal[2]);
		mod_interpolated_palette.push_back(mksp<Palette>());
		interpolated_palette_minute.push_back(0);
	}

	selectedTileImageBack = fw().data->loadImage("city/selected-citytile-back.png");
	selectedTileImageFront = fw().data->loadImage("city/selected-citytile-front.png");
	selectedTileImageOffset = {32, 16};
	pal = fw().data->loadPalette("xcom3/ufodata/pal_01.dat");
	alertImage = fw().data->loadImage("city/building-circle-red.png");
	cargoImage = fw().data->loadImage("city/building-circle-yellow.png");

	selectionBrackets.resize(4);
	for (int i = 72; i < 76; i++)
	{
		selectionBrackets[0].push_back(fw().data->loadImage(format(
		    "PCK:xcom3/ufodata/vs_icon.pck:xcom3/ufodata/vs_icon.tab:{0}:xcom3/ufodata/pal_01.dat",
		    i)));
	}
	for (int i = 76; i < 80; i++)
	{
		selectionBrackets[2].push_back(fw().data->loadImage(format(
		    "PCK:xcom3/ufodata/vs_icon.pck:xcom3/ufodata/vs_icon.tab:{0}:xcom3/ufodata/pal_01.dat",
		    i)));
	}
	for (int i = 80; i < 84; i++)
	{
		selectionBrackets[1].push_back(fw().data->loadImage(format(
		    "PCK:xcom3/ufodata/vs_icon.pck:xcom3/ufodata/vs_icon.tab:{0}:xcom3/ufodata/pal_01.dat",
		    i)));
	}
	for (int i = 1; i <= 4; i++)
	{
		selectionBrackets[3].push_back(
		    fw().data->loadImage(format("city/city-bracket-{0}.png", i)));
	}

	selectionImageFriendlySmall = fw().data->loadImage("battle/map-selection-small.png");
	selectionImageFriendlyLarge = fw().data->loadImage("battle/map-selection-large.png");
	selectionImageHostileSmall = fw().data->loadImage("city/map-selection-hostile-small.png");
	selectionImageHostileLarge = fw().data->loadImage("city/map-selection-hostile-large.png");

	targetTacticalThisLevel = fw().data->loadImage("city/target.png");

	setScreenCenterTile(screenCenterTile);
};

CityTileView::~CityTileView() = default;

// Q and E turn the 3D view, R and F tilt it, the wheel zooms, T restores the classic angle
// and G switches between the two views. L switches between dynamic and plain light, and K
// changes the weather.
bool CityTileView::sceneKey(int key, bool down)
{
	switch (key)
	{
		case SDLK_q:
			orbitKeys.x = down ? -1 : 0;
			return true;
		case SDLK_e:
			orbitKeys.x = down ? 1 : 0;
			return true;
		case SDLK_r:
			orbitKeys.y = down ? 1 : 0;
			return true;
		case SDLK_f:
			orbitKeys.y = down ? -1 : 0;
			return true;
		case SDLK_t:
			resetOrbit |= down;
			return true;
		case SDLK_g:
			if (down)
				want3d = !want3d;
			return true;
		case SDLK_l:
			if (down)
				dynamicLight = !dynamicLight;
			return true;
		case SDLK_k:
			if (down)
				weather = (weather + 1) % 3;
			return true;
	}
	return false;
}

std::optional<Vec3<float>> CityTileView::landAt(Vec2<float> screen, const Collision &seen) const
{
	const auto &outside = state.current_city->outside;
	if (!outside || (seen && (seen.obj->getType() != TileObject::Type::Scenery ||
	                          !tilePlugin->bare(Vec3<int>(seen.obj->getPosition())))))
		return {};
	// Some ruins are higher than the map.
	const auto local = screen - this->viewOffset();
	Vec3<float> at;
	const auto struck =
	    outside(this->screenToTileCoords(local, 50), this->screenToTileCoords(local, 1), 0, at);
	if (struck == City::Struck::Nothing || (seen && struck == City::Struck::Ground))
		return {};
	// Shots end at the top of the map, so aim lower at the same ruin.
	at.z = std::min(at.z, map.size.z - 0.5f);
	return at;
}

void CityTileView::applyOrbit()
{
	constexpr double DEGREES_PER_SECOND = 90;
	const auto now = std::chrono::steady_clock::now();
	const double dt = std::min(0.1, std::chrono::duration<double>(now - lastOrbit).count());
	lastOrbit = now;
	if (resetOrbit)
	{
		orbit.resetAngles();
		orbit.scale = CLASSIC_SCALE;
		resetOrbit = false;
	}
	orbit.orbit(orbitKeys.x * dt * DEGREES_PER_SECOND, orbitKeys.y * dt * DEGREES_PER_SECOND / 2);
	if (zoomBy == 1)
		return;
	// Keep what is under the pointer where it is.
	const auto local = [&]() { return Vec2<float>(zoomAt) - this->viewOffset(); };
	const auto before = this->screenToTileCoords(local(), centerPos.z);
	orbit.scale = clamp(orbit.scale * zoomBy, CLASSIC_SCALE / 4, 18.0);
	zoomBy = 1;
	this->setScreenCenterTile(centerPos + before - this->screenToTileCoords(local(), centerPos.z));
}

void CityTileView::eventOccurred(Event *e)
{
	if (e->type() == EVENT_KEY_DOWN)
	{
		if (debugHotkeyMode)
		{
			switch (e->keyboard().KeyCode)
			{
				case SDLK_w:
				{
					DEBUG_FORCE_ALIEN_DIMENSION = !DEBUG_FORCE_ALIEN_DIMENSION;
					return;
				}
				case SDLK_t:
				{
					DEBUG_SHOW_VEHICLE_TARGETS = !DEBUG_SHOW_VEHICLE_TARGETS;
					return;
				}
				case SDLK_F2:
				{
					DEBUG_SHOW_ROAD_PATHFINDING = !DEBUG_SHOW_ROAD_PATHFINDING;
					return;
				}
				case SDLK_PAGEUP:
					if (DEBUG_ISOLATED_LAYER == -1 || DEBUG_ISOLATED_LAYER >= map.size.z)
					{
						DEBUG_ISOLATED_LAYER = 0;
					}
					else
					{
						DEBUG_ISOLATED_LAYER++;
					}
					return;
				case SDLK_PAGEDOWN:
					if (DEBUG_ISOLATED_LAYER <= 0)
					{
						DEBUG_ISOLATED_LAYER = 0;
					}
					else
					{
						DEBUG_ISOLATED_LAYER--;
					}
					return;
				case SDLK_F3:
				{
					DEBUG_WALK_MODE_DISPLAY++;
					DEBUG_WALK_MODE_DISPLAY = DEBUG_WALK_MODE_DISPLAY % 6;
					if (DEBUG_WALK_MODE_DISPLAY)
					{
						DEBUG_SHOW_HILLS = false;
						DEBUG_SHOW_TUBES = false;
						DEBUG_SHOW_ROADS = false;
						DEBUG_SHOW_ALIEN_CREW = false;
						DEBUG_ISOLATED_LAYER = -1;
					}
					LogWarning("Debug walk type display set to {0}", DEBUG_WALK_MODE_DISPLAY);
					return;
				}
				case SDLK_F5:
				{
					DEBUG_SHOW_VEHICLE_PATH = !DEBUG_SHOW_VEHICLE_PATH;
					return;
				}
				case SDLK_F4:
				{
					DEBUG_SHOW_ALIEN_CREW = !DEBUG_SHOW_ALIEN_CREW;
					if (DEBUG_SHOW_ALIEN_CREW)
					{
						DEBUG_SHOW_ROADS = false;
						DEBUG_SHOW_HILLS = false;
						DEBUG_SHOW_TUBES = false;
						DEBUG_WALK_MODE_DISPLAY = 0;
						DEBUG_ISOLATED_LAYER = -1;
					}
					LogWarning("Debug Alien display set to {0}", DEBUG_SHOW_ALIEN_CREW);
					return;
				}
				case SDLK_F12:
				{
					DEBUG_SHOW_HILLS = !DEBUG_SHOW_HILLS;
					if (DEBUG_SHOW_HILLS)
					{
						DEBUG_SHOW_ALIEN_CREW = false;
						DEBUG_SHOW_TUBES = false;
						DEBUG_SHOW_ROADS = false;
						DEBUG_WALK_MODE_DISPLAY = 0;
						DEBUG_ISOLATED_LAYER = -1;
					}
					LogWarning("Debug slopes display set to {0}", DEBUG_SHOW_HILLS);
					return;
				}
				case SDLK_F11:
				{
					DEBUG_SHOW_ROADS = !DEBUG_SHOW_ROADS;
					if (DEBUG_SHOW_ROADS)
					{
						DEBUG_SHOW_ALIEN_CREW = false;
						DEBUG_SHOW_TUBES = false;
						DEBUG_SHOW_HILLS = false;
						DEBUG_WALK_MODE_DISPLAY = 0;
						DEBUG_ISOLATED_LAYER = -1;
					}
					LogWarning("Debug roads display set to {0}", DEBUG_SHOW_ROADS);
					return;
				}
				case SDLK_F10:
				{
					DEBUG_SHOW_TUBES = !DEBUG_SHOW_TUBES;
					if (DEBUG_SHOW_TUBES)
					{
						DEBUG_SHOW_ROADS = false;
						DEBUG_SHOW_HILLS = false;
						DEBUG_SHOW_ALIEN_CREW = false;
						DEBUG_WALK_MODE_DISPLAY = 0;
						DEBUG_ISOLATED_LAYER = -1;
					}
					LogWarning("Debug tube display set to {0}", DEBUG_SHOW_TUBES);
					return;
				}
				case SDLK_KP_0:
					DEBUG_CONNECTION_FILTER = -1;
					return;
				case SDLK_KP_5:
					DEBUG_STRICT_TILE_FILTER = !DEBUG_STRICT_TILE_FILTER;
					return;
				case SDLK_KP_9:
					DEBUG_CONNECTION_FILTER = 0;
					return;
				case SDLK_KP_3:
					DEBUG_CONNECTION_FILTER = 1;
					return;
				case SDLK_KP_1:
					DEBUG_CONNECTION_FILTER = 2;
					return;
				case SDLK_KP_7:
					DEBUG_CONNECTION_FILTER = 3;
					return;
				case SDLK_KP_8:
					DEBUG_CONNECTION_FILTER = 4;
					return;
				case SDLK_KP_2:
					DEBUG_CONNECTION_FILTER = 5;
					return;
				case SDLK_F6:
				{
					LogWarning("Writing voxel view LOF to tileviewvoxels.png");
					auto imageOffset = -this->getScreenOffset();
					auto img = std::dynamic_pointer_cast<RGBImage>(this->map.dumpVoxelView(
					    {imageOffset, imageOffset + dpySize}, *this, 12.99f));
					fw().data->writeImage("tileviewvoxels.png", img);
					return;
				}
				case SDLK_F7:
				{
					LogWarning("Writing voxel view LOF (fast) to tileviewvoxels.png");
					auto imageOffset = -this->getScreenOffset();
					auto img = std::dynamic_pointer_cast<RGBImage>(this->map.dumpVoxelView(
					    {imageOffset, imageOffset + dpySize}, *this, 12.99f, true));
					fw().data->writeImage("tileviewvoxels.png", img);
					return;
				}
				case SDLK_F8:
				{
					LogWarning("Writing voxel view LOS to tileviewvoxels.png");
					auto imageOffset = -this->getScreenOffset();
					auto img = std::dynamic_pointer_cast<RGBImage>(this->map.dumpVoxelView(
					    {imageOffset, imageOffset + dpySize}, *this, 12.99f, false, true));
					fw().data->writeImage("tileviewvoxels.png", img);
					return;
				}
				case SDLK_F9:
				{
					LogWarning("Writing voxel view LOS (fast) to tileviewvoxels.png");
					auto imageOffset = -this->getScreenOffset();
					auto img = std::dynamic_pointer_cast<RGBImage>(this->map.dumpVoxelView(
					    {imageOffset, imageOffset + dpySize}, *this, 11.0f, true, true));
					fw().data->writeImage("tileviewvoxels.png", img);
					return;
				}
			}
		}
	}
	if (tilePlugin && tilePlugin->hasScene() && viewMode == TileViewMode::Isometric)
	{
		if (e->type() == EVENT_MOUSE_SCROLL)
		{
			zoomBy *= std::exp(clamp(.2 * e->mouse().WheelVertical, -.65, .65));
			zoomAt = {e->mouse().X, e->mouse().Y};
			return;
		}
		if ((e->type() == EVENT_KEY_DOWN || e->type() == EVENT_KEY_UP) && !debugHotkeyMode &&
		    sceneKey(e->keyboard().KeyCode, e->type() == EVENT_KEY_DOWN))
			return;
	}
	if (e->type() == EVENT_WINDOW_DEACTIVATE)
		orbitKeys = {0, 0};
	TileView::eventOccurred(e);
}

void CityTileView::render()
{
	// Follow the window and move the camera on every drawn frame: drawing happens while the
	// window is being resized and under open dialogs, when update() does not run.
	refreshDisplaySize();
	const auto before = centerPos;
	if (scene3d)
		applyOrbit();
	else
		zoomBy = 1;
	applyScrolling();
	// The land goes on around the city in 3D, but scrolling and zooming stop near its edge.
	// Following or jumping to something may still lead further out, and back from there.
	if (scene3d && state.current_city.id == "CITYMAP_HUMAN")
		for (int axis : {0, 1})
			centerPos[axis] = clamp(centerPos[axis], std::min(before[axis], 20.0f),
			                        std::max(before[axis], map.size[axis] - 20.0f));
	Renderer &r = *fw().renderer;
	r.clear();

	// How far the clock has got from the last simulation step to the next. Moving things are
	// drawn that far along, so they glide at the display's rate instead of jumping once a step.
	{
		const double period = fw().simStepPeriodSeconds();
		float fraction = 1.0f;
		if (period > 0.0 && map.lastSimStep != std::chrono::steady_clock::time_point{})
		{
			fraction = static_cast<float>(
			    std::chrono::duration<double>(std::chrono::steady_clock::now() - map.lastSimStep)
			        .count() /
			    period);
		}
		map.stepFraction = std::clamp(fraction, 0.0f, 1.0f);
	}

	// The vehicle glides between two simulation steps, so the 3D view follows what is drawn.
	if (scene3d && followed && followed->tileObject)
		centerPos = followed->tileObject->getDrawCenter();
	followTour();

	int vehiclesDrawn = 0;

	// Rotate Icons, at the speed they were written for whatever the frame rate.
	{
		const int steps = uiAnimationSteps();
		selectionFrameTicksAccumulated += steps;
		selectionFrameTicksAccumulated %= 2 * SELECTION_FRAME_ANIMATION_DELAY;
		portalImageTicksAccumulated += steps;
		portalImageTicksAccumulated %=
		    state.city_common_image_list->portalStrategic.size() * PORTAL_FRAME_ANIMATION_DELAY;
	}

	// screenOffset.x/screenOffset.y is the 'amount added to the tile coords' - so we want
	// the inverse to tell which tiles are at the screen bounds
	auto topLeft = offsetScreenToTileCoords(Vec2<int>{-isoTileSize.x, -isoTileSize.y}, 0);
	auto topRight = offsetScreenToTileCoords(Vec2<int>{dpySize.x, -isoTileSize.y}, 0);
	auto bottomLeft = offsetScreenToTileCoords(Vec2<int>{-isoTileSize.x, dpySize.y}, map.size.z);
	auto bottomRight = offsetScreenToTileCoords(Vec2<int>{dpySize.x, dpySize.y}, map.size.z);

	int minX = std::max(0, topLeft.x);
	int maxX = std::min(map.size.x, bottomRight.x);

	int minY = std::max(0, topRight.y);
	int maxY = std::min(map.size.y, bottomLeft.y);

	switch (this->viewMode)
	{
		case TileViewMode::Isometric:
		{
			r.setPalette(this->pal);
			scene3d = tilePlugin && tilePlugin->hasScene() && want3d && !DEBUG_WALK_MODE_DISPLAY &&
			          DEBUG_ISOLATED_LAYER < 0 && !DEBUG_SHOW_HILLS && !DEBUG_SHOW_ROADS &&
			          !DEBUG_SHOW_TUBES && maxZDraw == map.size.z;
			if (scene3d)
			{
				auto camera = this->sceneCamera(centerPos.z);
				camera.center -= Vec3<double>{20, 20, 1} * Vec3<double>(map.voxelMapSize);
				Vec3<float> place;
				if (subject && subject->tileObject)
					place = subject->tileObject->getDrawCenter();
				scene3d = tilePlugin->scene(r, state, dpySize, camera, *pal,
				                            {dynamicLight, weather, *day_palette, *twilight_palette,
				                             subject && subject->tileObject ? &place : nullptr},
				                            sceneCount);
				vehiclesDrawn = scene3d ? sceneCount.vehicles : 0;
			}
			// Shots meet the ruins only where they are to be seen.
			if (!scene3d)
				state.current_city->outside = nullptr;
			else if (state.current_city.id == "CITYMAP_HUMAN")
				state.current_city->outside =
				    [this](Vec3<float> from, Vec3<float> to, int power, Vec3<float> &at)
				{ return tilePlugin->strike(from, to, power, at); };
			bool modeled = tilePlugin && !DEBUG_WALK_MODE_DISPLAY && DEBUG_ISOLATED_LAYER < 0 &&
			               !DEBUG_SHOW_HILLS && !DEBUG_SHOW_ROADS && !DEBUG_SHOW_TUBES &&
			               maxZDraw == map.size.z &&
			               tilePlugin->city(state, dpySize,
			                                tileToOffsetScreenCoords(Vec3<int>{20, 20, 1}), *pal);

			// List of vehicles that require drawing of brackets
			std::set<sp<Vehicle>> vehiclesToDrawBrackets;
			std::map<sp<Vehicle>, int> vehiclesBracketsIndex;
			const auto &selected = state.current_city->cityViewSelectedOwnedVehicles;
			auto addSelected = [&](const sp<Vehicle> &v)
			{
				auto found = std::find(selected.begin(), selected.end(), v);
				if (found == selected.end())
					return;
				bool first = found == selected.begin();
				if (first && v->owner != state.getPlayer())
					return;
				vehiclesToDrawBrackets.insert(v);
				vehiclesBracketsIndex[v] = first ? 0 : 1;
			};
			if (scene3d)
				for (const auto &[id, v] : state.vehicles)
					if (v->tileObject && v->city == state.current_city)
						addSelected(v);
			// Go through every selected vehicle and add target to list of bracket draws
			for (auto &vehicle : state.current_city->cityViewSelectedOwnedVehicles)
			{
				if (vehicle->owner != state.getPlayer())
				{
					continue;
				}
				for (auto &m : vehicle->missions)
				{
					if (m.type == VehicleMission::MissionType::AttackVehicle ||
					    m.type == VehicleMission::MissionType::RecoverVehicle)
					{
						if (m.targetVehicle)
						{
							vehiclesToDrawBrackets.insert(m.targetVehicle);
							vehiclesBracketsIndex[m.targetVehicle] = 2;
						}
					}
					else if (m.type == VehicleMission::MissionType::FollowVehicle)
					{
						if (m.targetVehicle)
						{
							vehiclesToDrawBrackets.insert(m.targetVehicle);
							vehiclesBracketsIndex[m.targetVehicle] = 3;
						}
					}
				}
			}

			// minX/maxX/minY/maxY box the visible diamond across every z level, so well
			// over a third of the tiles they cover project off screen. Without this they
			// still reach the renderer as draw calls.
			const float cullMargin = 256.0f;
			const float cullMinX = -cullMargin;
			const float cullMaxX = (float)dpySize.x + cullMargin;
			const float cullMinY = -cullMargin;
			const float cullMaxY = (float)dpySize.y + cullMargin;
			// Extra room for the tile-level cull, beyond any object's offset from its tile.
			const float tileCullSlack = 128.0f;

			for (int z = 0; !scene3d && z < maxZDraw; z++)
			{
				if (modeled)
					tilePlugin->drawLayer(r, z);
				for (unsigned int layer = 0; layer < map.getLayerCount(); layer++)
				{
					for (int y = minY; y < maxY; y++)
					{
						for (int x = minX; x < maxX; x++)
						{
							auto tile = map.getTile(x, y, z);
							auto object_count = tile->drawnObjects[layer].size();
							if (object_count == 0)
							{
								continue;
							}
							// Cull the whole tile first. An object is drawn within about a tile
							// of its tile's centre, so a tile this far off screen holds nothing
							// the per-object test below would keep -- and that test costs a
							// weak_ptr lock per scenery part per frame for every part in the
							// view box, most of which are culled.
							const Vec2<float> tilePos =
							    tileToOffsetScreenCoords(Vec3<float>{x + 0.5f, y + 0.5f, z + 0.5f});
							if (tilePos.x < cullMinX - tileCullSlack ||
							    tilePos.x > cullMaxX + tileCullSlack ||
							    tilePos.y < cullMinY - tileCullSlack ||
							    tilePos.y > cullMaxY + tileCullSlack)
							{
								continue;
							}
							for (size_t obj_id = 0; obj_id < object_count; obj_id++)
							{
								auto &obj = tile->drawnObjects[layer][obj_id];
								Vec2<float> pos = tileToOffsetScreenCoords(obj->getDrawCenter());
								if (pos.x < cullMinX || pos.x > cullMaxX || pos.y < cullMinY ||
								    pos.y > cullMaxY)
								{
									continue;
								}
								bool visible = true;

								switch (obj->getType())
								{
									case TileObject::Type::Vehicle:
									{
										addSelected(std::static_pointer_cast<TileObjectVehicle>(obj)
										                ->getVehicle());
									}
									break;
									case TileObject::Type::Scenery:
									{
										auto s = std::static_pointer_cast<TileObjectScenery>(obj)
										             ->getOwner();
										const auto &p = s->currentPosition;
										if (modeled && p.x >= 20 && p.x < 120 && p.y >= 20 &&
										    p.y < 120 && p.z >= 1 && p.z < 11)
											continue;
										if (DEBUG_WALK_MODE_DISPLAY)
										{
											switch (DEBUG_WALK_MODE_DISPLAY)
											{
												case 5:
													visible = s->type->basement;
													break;
												case 4:
													visible = s->willCollapse() || s->falling;
													break;
												case 3:
												case 2:
												case 1:
												case 0:
													visible = (int)s->type->walk_mode ==
													          DEBUG_WALK_MODE_DISPLAY - 1;
													break;
												default:
													LogError("Unhandled DEBUG_SHOW_WALK_TYPE {0}",
													         DEBUG_WALK_MODE_DISPLAY);
													DEBUG_WALK_MODE_DISPLAY = 0;
													break;
											}
										}
										if (DEBUG_ISOLATED_LAYER >= 0)
										{
											visible = s->initialPosition.z == DEBUG_ISOLATED_LAYER;
										}
										if (DEBUG_SHOW_HILLS)
										{
											if (DEBUG_CONNECTION_FILTER == -1)
											{
												visible = s->type->hill[0] || s->type->hill[1] ||
												          s->type->hill[2] || s->type->hill[3];
											}
											else
											{
												visible = s->type->hill[DEBUG_CONNECTION_FILTER];
											}
											visible =
											    visible && (!DEBUG_STRICT_TILE_FILTER ||
											                s->type->tile_type ==
											                    SceneryTileType::TileType::Road);
										}
										if (DEBUG_SHOW_ROADS)
										{
											if (DEBUG_CONNECTION_FILTER == -1)
											{
												visible = s->type->connection[0] ||
												          s->type->connection[1] ||
												          s->type->connection[2] ||
												          s->type->connection[3];
											}
											else
											{
												visible =
												    s->type->connection[DEBUG_CONNECTION_FILTER];
											}
											visible =
											    visible && (!DEBUG_STRICT_TILE_FILTER ||
											                s->type->tile_type ==
											                    SceneryTileType::TileType::Road);
										}
										if (DEBUG_SHOW_TUBES)
										{
											if (DEBUG_CONNECTION_FILTER == -1)
											{
												visible = s->type->tube[0] || s->type->tube[1] ||
												          s->type->tube[2] || s->type->tube[3] ||
												          s->type->tube[4] || s->type->tube[5];
											}
											else
											{
												visible = s->type->tube[DEBUG_CONNECTION_FILTER];
											}
											visible = visible ||
											          (!DEBUG_STRICT_TILE_FILTER && s->building);
										}
									}
									default:
										break;
								}

								drawIsometric(r, *obj, pos, visible);
								vehiclesDrawn +=
								    obj->getType() == TileObject::Type::Vehicle ? 1 : 0;
							}
							if (tile->pathfindingDebugFlag)
								r.draw(selectedTileImageFront,
								       tileToOffsetScreenCoords(Vec3<int>{x, y, z}) -
								           selectedTileImageOffset);
						}
					}
				}
			}

			// Draw agents
			for (auto &a : state.agents)
			{
				if (a.second->owner != state.getPlayer() || a.second->city != state.current_city ||
				    a.second->currentVehicle || a.second->isDead())
				{
					continue;
				}
				r.draw(state.city_common_image_list->agentIsometric,
				       (Vec2<int>)tileToOffsetScreenCoords(a.second->position) -
				           ((Vec2<int>)state.city_common_image_list->agentIsometric->size) / 2);
			}

			// Draw brackets
			for (auto &obj : vehiclesToDrawBrackets)
			{
				Vec3<float> size = obj->type->size.at(obj->type->getVoxelMapFacing(obj->facing));
				size /= 2;
				const auto at =
				    scene3d ? obj->getDrawPosition(map.stepFraction) : obj->getPosition();
				// Around the box from any angle.
				Vec2<float> low{INFINITY, INFINITY}, high = -low;
				for (int i = 0; i < 8; i++)
				{
					const auto corner = tileToOffsetScreenCoords(
					    at + size * Vec3<float>{i & 1 ? 1 : -1, i & 2 ? 1 : -1, i & 4 ? 1 : -1});
					low = glm::min(low, corner);
					high = glm::max(high, corner);
				}

				int idx = vehiclesBracketsIndex[obj];
				r.draw(selectionBrackets[idx][0], low - 2.0f);
				r.draw(selectionBrackets[idx][1], {high.x - 2.0f, low.y - 2.0f});
				r.draw(selectionBrackets[idx][2], {low.x - 2.0f, high.y - 2.0f});
				r.draw(selectionBrackets[idx][3], high - 2.0f);
			}
		}
		break;
		case TileViewMode::Strategy:
		{
			r.setPalette(mod_day_palette[colorCurrent]);

			// Params are: friendly, hostile, selected (0 = not, 1 = small, 2 = large)
			std::list<std::tuple<sp<Vehicle>, bool, bool, int>> vehiclesToDraw;
			std::set<sp<Vehicle>> vehiclesUnderAttack;
			std::set<sp<Building>> buildingsSelected;
			// Lines to draw between unit and destination, bool is whether target x is drawn
			std::list<std::tuple<Vec3<float>, Vec3<float>, bool, bool>> targetLocationsToDraw;

			for (int z = 0; z < maxZDraw; z++)
			{
				for (unsigned int layer = 0; layer < map.getLayerCount(); layer++)
				{
					for (int y = minY; y < maxY; y++)
					{
						for (int x = minX; x < maxX; x++)
						{
							auto tile = map.getTile(x, y, z);
							auto object_count = tile->drawnObjects[layer].size();
							for (size_t obj_id = 0; obj_id < object_count; obj_id++)
							{
								bool friendly = false;
								bool hostile = false;
								auto &obj = tile->drawnObjects[layer][obj_id];
								Vec2<float> pos = tileToOffsetScreenCoords(obj->getDrawCenter());

								switch (obj->getType())
								{
									case TileObject::Type::Vehicle:
									{
										auto v = std::static_pointer_cast<TileObjectVehicle>(obj)
										             ->getVehicle();
										friendly = v->owner == state.getPlayer();
										hostile = state.getPlayer()->isRelatedTo(v->owner) ==
										          Organisation::Relation::Hostile;
										bool selected =
										    std::find(state.current_city
										                  ->cityViewSelectedOwnedVehicles.begin(),
										              state.current_city
										                  ->cityViewSelectedOwnedVehicles.end(),
										              v) !=
										    state.current_city->cityViewSelectedOwnedVehicles.end();

										if (friendly)
										{
										}
										vehiclesToDraw.emplace_back(
										    v, friendly, hostile,
										    selected
										        ? (v->type->mapIconType ==
										                   VehicleType::MapIconType::LargeCircle
										               ? 2
										               : 1)
										        : 0);
										// Do not draw vehicle yet
										continue;
									}
									break;
									default:
										break;
								}

								obj->draw(r, *this, pos, this->viewMode, true, 0, friendly,
								          hostile);
							}
						}
					}
				}
			}

			// Bases
			static const Colour PLAYER_BASE_OWNED{188, 212, 88};
			for (auto &b : state.player_bases)
			{
				auto building = b.second->building;
				if (building->city != state.current_city)
				{
					continue;
				}

				Vec3<float> posA = {building->bounds.p0.x, building->bounds.p0.y, 0};
				Vec2<float> screenPosA = this->tileToOffsetScreenCoords(posA);
				Vec3<float> posB = {building->bounds.p1.x, building->bounds.p1.y, 0};
				Vec2<float> screenPosB = this->tileToOffsetScreenCoords(posB);

				// Apply offset to borders every half-second
				if (counter >= COUNTER_MAX / 2)
				{
					screenPosA -= Vec2<float>{2.0f, 2.0f};
					screenPosB += Vec2<float>{2.0f, 2.0f};
				}
				fw().renderer->drawRect(screenPosA, screenPosB - screenPosA, PLAYER_BASE_OWNED,
				                        1.0f);
			}

			// Owned buildings
			if (state.current_city->cityViewSelectedOrganisation)
			{
				static const Colour HOSTILE{223, 0, 0};
				static const Colour NEUTRAL{223, 0, 223};
				static const Colour FRIENDLY{223, 223, 0};

				Colour color;
				switch (state.getPlayer()->isRelatedTo(
				    state.current_city->cityViewSelectedOrganisation))
				{
					case Organisation::Relation::Hostile:
						color = HOSTILE;
						break;
					case Organisation::Relation::Unfriendly:
					case Organisation::Relation::Neutral:
						color = NEUTRAL;
						break;
					case Organisation::Relation::Friendly:
					case Organisation::Relation::Allied:
						color = FRIENDLY;
						break;
				}

				for (auto &b : state.current_city->buildings)
				{
					if (b->owner != state.current_city->cityViewSelectedOrganisation)
					{
						continue;
					}
					Vec3<float> posA = {b->bounds.p0.x, b->bounds.p0.y, 0};
					Vec2<float> screenPosA = this->tileToOffsetScreenCoords(posA);
					Vec3<float> posB = {b->bounds.p1.x, b->bounds.p1.y, 0};
					Vec2<float> screenPosB = this->tileToOffsetScreenCoords(posB);

					// Apply offset to borders every half-second
					if (counter >= COUNTER_MAX / 2)
					{
						screenPosA -= Vec2<float>{2.0f, 2.0f};
						screenPosB += Vec2<float>{2.0f, 2.0f};
					}

					fw().renderer->drawRect(screenPosA, screenPosB - screenPosA, color, 2.0f);
				}
			}

			// Compile list of agent destinations
			for (auto &a : state.agents)
			{
				if (a.second->owner != state.getPlayer() || a.second->city != state.current_city ||
				    a.second->currentVehicle || a.second->isDead())
				{
					continue;
				}
				for (auto &m : a.second->missions)
				{
					if (m.type == AgentMission::MissionType::GotoBuilding)
					{
						targetLocationsToDraw.emplace_back(m.targetBuilding->crewQuarters,
						                                   a.second->position, true, false);
						break;
					}
				}
			}
			// Compile list of vehicle destinations and add to draw for those that are in buildings
			for (auto &v : state.vehicles)
			{
				if (v.second->owner != state.getPlayer() || v.second->city != state.current_city)
				{
					continue;
				}
				bool selected =
				    std::find(state.current_city->cityViewSelectedOwnedVehicles.begin(),
				              state.current_city->cityViewSelectedOwnedVehicles.end(),
				              v.second) != state.current_city->cityViewSelectedOwnedVehicles.end();

				// Draw those in buildings
				if (v.second->currentBuilding)
				{
					vehiclesToDraw.emplace_back(
					    v.second, true, false,
					    selected
					        ? (v.second->type->mapIconType == VehicleType::MapIconType::LargeCircle
					               ? 2
					               : 1)
					        : 0);
				}

				// Destinations
				for (auto &m : v.second->missions)
				{
					switch (m.type)
					{
						case VehicleMission::MissionType::AttackVehicle:
						case VehicleMission::MissionType::RecoverVehicle:
						{
							if (!m.targetVehicle)
								break;
							vehiclesUnderAttack.insert(m.targetVehicle);
							targetLocationsToDraw.emplace_back(m.targetVehicle->position,
							                                   v.second->position, false, true);
							break;
						}
						case VehicleMission::MissionType::FollowVehicle:
						{
							if (!m.targetVehicle)
								break;
							targetLocationsToDraw.emplace_back(m.targetVehicle->position,
							                                   v.second->position, false, false);
							break;
						}
						case VehicleMission::MissionType::AttackBuilding:
						case VehicleMission::MissionType::GotoBuilding:
						case VehicleMission::MissionType::Land:
						case VehicleMission::MissionType::OfferService:
						case VehicleMission::MissionType::InvestigateBuilding:
							if (m.targetBuilding)
							{
								buildingsSelected.insert(m.targetBuilding);
							}
							[[fallthrough]];
						case VehicleMission::MissionType::Crash:
						{
							if (!m.currentPlannedPath.empty())
							{
								targetLocationsToDraw.emplace_back(
								    (Vec3<float>)m.currentPlannedPath.back() +
								        Vec3<float>{0.5f, 0.5f, 0.0f},
								    v.second->position, true, false);
							}
							break;
						}
						case VehicleMission::MissionType::GotoLocation:
						case VehicleMission::MissionType::InfiltrateSubvert:
						case VehicleMission::MissionType::Patrol:
						case VehicleMission::MissionType::GotoPortal:
						case VehicleMission::MissionType::Teleport:
						case VehicleMission::MissionType::DepartToSpace:
						{
							targetLocationsToDraw.emplace_back((Vec3<float>)m.targetLocation +
							                                       Vec3<float>{0.5f, 0.5f, 0.0f},
							                                   v.second->position, true, false);
							break;
						}
						case VehicleMission::MissionType::Snooze:
						case VehicleMission::MissionType::RestartNextMission:
						case VehicleMission::MissionType::TakeOff:
						case VehicleMission::MissionType::SelfDestruct:
						case VehicleMission::MissionType::ArriveFromDimensionGate:
						{
							// These have no destination to draw
							break;
						}
					}
				}
			}

			// Draw lines to target
			for (auto &obj : targetLocationsToDraw)
			{
				static const auto offsetStrat = Vec2<float>{-4.0f, -4.0f};
				static const auto lineColorFriend = Colour(150, 250, 20, 255);
				static const auto lineColorEnemy = Colour(255, 0, 0, 255);

				bool targetDrawn = std::get<2>(obj);
				// Draw line from unit to target tile
				r.drawLine(tileToOffsetScreenCoords(std::get<0>(obj)),
				           tileToOffsetScreenCoords(std::get<1>(obj)),
				           std::get<3>(obj) ? lineColorEnemy : lineColorFriend);
				// Draw location image at target tile
				if (targetDrawn && selectionFrameTicksAccumulated / SELECTION_FRAME_ANIMATION_DELAY)
				{
					r.draw(targetTacticalThisLevel,
					       tileToOffsetScreenCoords(std::get<0>(obj)) + offsetStrat);
				}
			}
			// Draw agent icons
			for (auto &a : state.agents)
			{
				if (a.second->owner != state.getPlayer() || a.second->city != state.current_city ||
				    a.second->currentVehicle || a.second->isDead())
				{
					continue;
				}
				r.draw(state.city_common_image_list->agentStrategic,
				       tileToOffsetScreenCoords(a.second->position) -
				           (Vec2<float>)state.city_common_image_list->agentStrategic->size / 2.0f);
				// Draw unit selection brackets
				if (selectionFrameTicksAccumulated / SELECTION_FRAME_ANIMATION_DELAY)
				{
					bool selected =
					    !state.current_city->cityViewSelectedSoldiers.empty() &&
					    std::find(state.current_city->cityViewSelectedSoldiers.begin(),
					              state.current_city->cityViewSelectedSoldiers.end(),
					              a.second) != state.current_city->cityViewSelectedSoldiers.end();
					if (selected)
					{
						r.draw(selectionImageFriendlySmall,
						       tileToOffsetScreenCoords(a.second->position) -
						           Vec2<float>(selectionImageFriendlySmall->size / (unsigned)2));
					}
				}
			}
			// Draw portals
			for (auto &p : state.current_city->portals)
			{
				auto portalImage =
				    state.city_common_image_list->portalStrategic[portalImageTicksAccumulated /
				                                                  PORTAL_FRAME_ANIMATION_DELAY];
				r.draw(portalImage, tileToOffsetScreenCoords(p->position) -
				                        (Vec2<float>)portalImage->size / 2.0f);
			}
			// Draw vehicle icons
			for (auto &obj : vehiclesToDraw)
			{
				auto vehicle = std::get<0>(obj);
				Vec2<float> pos =
				    tileToOffsetScreenCoords(vehicle->getDrawPosition(map.stepFraction));
				if (vehicle->tileObject)
				{
					vehiclesDrawn++;
					vehicle->tileObject->draw(r, *this, pos, this->viewMode, true, 0,
					                          std::get<1>(obj), std::get<2>(obj));
				}
				else
				{
					TileObjectVehicle::drawStatic(r, vehicle, *this, pos, viewMode, true, 0,
					                              std::get<1>(obj), std::get<2>(obj));
				}
				// Draw unit selection brackets
				if (selectionFrameTicksAccumulated / SELECTION_FRAME_ANIMATION_DELAY)
				{
					auto selected = std::get<3>(obj);
					if (selected)
					{
						auto drawn = selected == 1 ? selectionImageFriendlySmall
						                           : selectionImageFriendlyLarge;
						r.draw(drawn, pos - Vec2<float>(drawn->size / (unsigned)2));
					}
					else
					{
						if (vehiclesUnderAttack.find(vehicle) != vehiclesUnderAttack.end())
						{
							auto drawn =
							    vehicle->type->mapIconType == VehicleType::MapIconType::LargeCircle
							        ? selectionImageHostileLarge
							        : selectionImageHostileSmall;
							r.draw(drawn, pos - Vec2<float>(drawn->size / (unsigned)2));
						}
					}
				}
			}
			// Alien debug display
			if (DEBUG_SHOW_ALIEN_CREW)
			{
				for (auto &b : state.current_city->buildings)
				{
					Vec2<float> pos =
					    tileToOffsetScreenCoords(Vec3<int>{b->bounds.p0.x, b->bounds.p0.y, 2});
					for (auto &a : b->current_crew)
					{
						for (int i = 0; i < a.second; i++)
						{
							auto icon = a.first->portraits.at(*a.first->possible_genders.begin())
							                .at(0)
							                .icon;
							r.draw(icon, pos);
							pos.x += icon->size.x / 2;
						}
					}
				}
			}

			// Building selection circles
			for (auto &b : state.current_city->buildings)
			{
				// Detection of aliens
				if (b->detected)
				{
					float initialRadius = std::max(alertImage->size.x, alertImage->size.y);
					// Eventually scale to 1/2 the size, but start with some bonus time of full
					// size,
					// so that it doesn't become distorted immediately, that's why we add extra 0.05
					float radius =
					    std::min(initialRadius, initialRadius * (float)b->ticksDetectionTimeOut /
					                                    (float)TICKS_DETECTION_TIMEOUT / 2.0f +
					                                0.55f);
					Vec2<float> pos = tileToOffsetScreenCoords(
					    Vec3<int>{(b->bounds.p0.x + b->bounds.p1.x) / 2,
					              (b->bounds.p0.y + b->bounds.p1.y) / 2, 2});
					pos -= Vec2<float>{radius / 2.0f, radius / 2.0f};

					if (radius == initialRadius)
					{
						r.draw(alertImage, pos);
					}
					else
					{
						r.drawScaled(alertImage, pos, {radius, radius});
					}
				}
				// Cargo for player
				bool hasCargo = false;
				uint64_t nearestExpiry = UINT64_MAX;
				for (auto &c : b->cargo)
				{
					if (c.count > 0 && c.destination->owner == state.getPlayer())
					{
						hasCargo = true;
						nearestExpiry = std::min(nearestExpiry, c.expirationDate);
					}
				}
				if (hasCargo)
				{
					nearestExpiry -= state.gameTime.getTicks();
					float initialRadius = std::max(cargoImage->size.x, cargoImage->size.y);
					// Eventually scale to 1/2 the size, but start with some bonus time of full
					// size,
					// so that it doesn't become distorted immediately, that's why we add extra 0.05
					float radius = std::min(initialRadius, initialRadius * (float)nearestExpiry /
					                                               (float)TICKS_CARGO_TTL / 2.0f +
					                                           0.55f);
					Vec2<float> pos = tileToOffsetScreenCoords(
					    Vec3<int>{(b->bounds.p0.x + b->bounds.p1.x) / 2,
					              (b->bounds.p0.y + b->bounds.p1.y) / 2, 2});
					pos -= Vec2<float>{radius / 2.0f, radius / 2.0f};

					if (radius == initialRadius)
					{
						r.draw(cargoImage, pos);
					}
					else
					{
						r.drawScaled(cargoImage, pos, {radius, radius});
					}
				}
			}

			// Building selection brackets
			if (selectionFrameTicksAccumulated / SELECTION_FRAME_ANIMATION_DELAY)
			{
				for (auto &b : buildingsSelected)
				{
					std::vector<Vec3<int>> points = {
					    {b->bounds.p0.x, b->bounds.p0.y, 0}, {b->bounds.p0.x, b->bounds.p1.y, 0},
					    {b->bounds.p1.x, b->bounds.p1.y, 0}, {b->bounds.p1.x, b->bounds.p0.y, 0},
					    {b->bounds.p0.x, b->bounds.p0.y, 0},
					};
					static const auto lineColorBuilding = Colour(150, 210, 240, 255);
					for (int i = 0; i < points.size() - 1; i++)
					{
						r.drawLine(tileToOffsetScreenCoords(points[i]),
						           tileToOffsetScreenCoords(points[i + 1]), lineColorBuilding);
					}
				}
			}

			renderStrategyOverlay(r);
		}
		break;
	}
	vehiclesDrawnLastFrame = vehiclesDrawn;
}

void CityTileView::update()
{
	TileView::update();
	counter = (counter + 1) % COUNTER_MAX;

	// Pulsate palette colors
	colorCurrent += colorForward;
	if (colorCurrent <= 0 || colorCurrent >= 15)
	{
		colorCurrent = clamp(colorCurrent, 0, 15);
		colorForward = -colorForward;
	}

	// The palette fades from pal_03 at 3am to pal_02 at 6am then pal_01 at 9am
	// The reverse for 3pm, 6pm & 9pm

	auto hour = state.gameTime.getHours();
	// Always noon in alien dimension
	if (state.current_city.id == "CITYMAP_ALIEN")
	{
		hour = 12;
	}

	if (hour < 3 || hour >= 21)
	{
		this->pal = this->mod_night_palette[colorCurrent];
	}
	else if (hour >= 9 && hour < 15)
	{
		this->pal = this->mod_day_palette[colorCurrent];
	}
	else
	{
		this->pal = this->mod_interpolated_palette[colorCurrent];

		int minute = hour * 60 + state.gameTime.getMinutes();
		if (std::abs(minute - interpolated_palette_minute[colorCurrent]) < 2)
		{
			return;
		}

		// recalc interpolated_palette every 2 minute
		interpolated_palette_minute[colorCurrent] = minute;
		mod_interpolated_palette[colorCurrent]->rendererPrivateData = nullptr;

		sp<Palette> palette1;
		sp<Palette> palette2;
		float factor = 0;
		// TODO: use integer calculation instead
		float hours_float = (float)minute / 60.0f;

		if (hour >= 3 && hour < 6)
		{
			palette1 = this->mod_night_palette[colorCurrent];
			palette2 = this->mod_twilight_palette[colorCurrent];
			factor = clamp((hours_float - 3.0f) / 3.0f, 0.0f, 1.0f);
		}
		else if (hour >= 6 && hour < 9)
		{
			palette1 = this->mod_twilight_palette[colorCurrent];
			palette2 = this->mod_day_palette[colorCurrent];
			factor = clamp((hours_float - 6.0f) / 3.0f, 0.0f, 1.0f);
		}
		else if (hour >= 15 && hour < 18)
		{
			palette1 = this->mod_day_palette[colorCurrent];
			palette2 = this->mod_twilight_palette[colorCurrent];
			factor = clamp((hours_float - 15.0f) / 3.0f, 0.0f, 1.0f);
		}
		else if (hour >= 18 && hour < 21)
		{
			palette1 = this->mod_twilight_palette[colorCurrent];
			palette2 = this->mod_night_palette[colorCurrent];
			factor = clamp((hours_float - 18.0f) / 3.0f, 0.0f, 1.0f);
		}
		else
		{
			LogError("Unhandled hoursClamped {0}", hour);
		}

		for (int i = 0; i < 256; i++)
		{
			auto &colour1 = palette1->getColour(i);
			auto &colour2 = palette2->getColour(i);
			Colour interpolated_colour;

			interpolated_colour.r = (int)mix((float)colour1.r, (float)colour2.r, factor);
			interpolated_colour.g = (int)mix((float)colour1.g, (float)colour2.g, factor);
			interpolated_colour.b = (int)mix((float)colour1.b, (float)colour2.b, factor);
			interpolated_colour.a = (int)mix((float)colour1.a, (float)colour2.a, factor);
			mod_interpolated_palette[colorCurrent]->setColour(i, interpolated_colour);
		}
	}
}
} // namespace OpenApoc

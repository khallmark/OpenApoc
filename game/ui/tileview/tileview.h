#pragma once

#include "framework/logger.h"
#include "framework/stage.h"
#include "game/state/tilemap/tilemap.h"
#include "game/ui/tileview/citymesh.h"
#include "library/colour.h"
#include "library/sp.h"
#include "library/vec.h"
#include <chrono>

#define STRAT_TILE_X 8
#define STRAT_TILE_Y 8

namespace OpenApoc
{

class TileMap;
class Image;
class Palette;
class TilePlugin;

class TileView : public Stage, public TileTransform
{
  protected:
	// Formula: FPS / DESIRED_ANIMATIONS_PER_SECOND

	static const int SELECTION_FRAME_ANIMATION_DELAY = 60 / 5;
	static const int PORTAL_FRAME_ANIMATION_DELAY = 60 / 15;
	// How many pixels from edge trigger scroll
	static const int MOUSE_SCROLL_MARGIN = 1;

  protected:
	TileMap &map;
	Vec3<int> isoTileSize;
	Vec2<int> stratTileSize;
	TileViewMode viewMode;

	bool scrollUpKB = false;
	bool scrollDownKB = false;
	bool scrollLeftKB = false;
	bool scrollRightKB = false;

	bool scrollUpM = false;
	bool scrollDownM = false;
	bool scrollLeftM = false;
	bool scrollRightM = false;

	bool autoScroll = false;
	// When applyScrolling last ran, and how fast the view is moving, in screen pixels per second.
	// Scrolling is paced by wall-clock time and eased in and out, on every drawn frame.
	std::chrono::steady_clock::time_point lastScrollTime{};
	Vec2<float> scrollVelocity{0.0f, 0.0f};
	// Icon animations are written in frames at 60 a second ("60 / 4" is a quarter second). This
	// counts real time in those units, so they keep that speed at any frame rate; it returns the
	// whole 60ths passed since the last call.
	int uiAnimationSteps();
	std::chrono::steady_clock::time_point lastUiAnimation{};
	double uiAnimationCarry = 0.0;

	Vec2<int> dpySize;

	Colour strategyViewBoxColour;
	float strategyViewBoxThickness;

	Vec3<int> selectedTilePosition;

	bool debugHotkeyMode = false;
	up<TilePlugin> tilePlugin;
	// The city's optional 3D view. Its angle and zoom replace the isometric projection
	// below, so scrolling, clicks and overlays all follow it. Its center stays zero:
	// centerPos is the one position both views share. Changed only while drawing, so a
	// click always uses the projection on the screen.
	bool scene3d = false;
	CityCamera orbit{45, 30, {0, 0, 0}, CLASSIC_SCALE};
	// The size of a tile in that projection. A battle has taller floors than its voxels say.
	Vec3<double> sceneTile;
	static constexpr double CLASSIC_SCALE = 1.4142135623730951;
	// The segment under a screen position, from the top of the map to the bottom, and
	// clipped to it: at a low angle the ends lie far outside.
	std::pair<Vec3<float>, Vec3<float>> clickRay(Vec2<float> screen) const;
	// Whether the part of the map at this place has faded, so that a click goes through it.
	bool faded(Vec3<double> place) const;
	// The first of these things on a line, but no scenery that has faded.
	Collision findClicked(Vec3<float> from, Vec3<float> to,
	                      const std::set<TileObject::Type> &types) const;
	// The next stretch of this line, from 0 to 1, without the models that have faded.
	std::pair<float, float> solid(Vec3<double> start, Vec3<double> way, double from,
	                              double to) const;
	// Put the camera where the Demo tour wants it. Call it right before drawing.
	void followTour();
	// The camera in voxels, centered on the middle of the screen at this height.
	CityCamera sceneCamera(float z) const;
	void drawIsometric(Renderer &renderer, TileObject &object, Vec2<float> position, bool visible,
	                   int level = 0, bool friendly = false, bool hostile = false);

  public:
	int maxZDraw;
	Vec3<float> centerPos;

	sp<Palette> pal;
	bool debugVisible = false;

	TileView(TileMap &map, Vec3<int> isoTileSize, Vec2<int> stratTileSize,
	         TileViewMode initialMode);
	~TileView() override;

	Vec2<int> getScreenOffset() const;
	// The same without rounding in the 3D view, which moves by less than a pixel.
	Vec2<float> viewOffset() const;
	virtual void setScreenCenterTile(Vec2<float> center);
	virtual void setScreenCenterTile(Vec3<float> center);
	virtual void setScreenCenterTile(Vec2<int> center)
	{
		this->setScreenCenterTile(Vec2<float>{center.x, center.y});
	}
	virtual void setScreenCenterTile(Vec3<int> center)
	{

		this->setScreenCenterTile(Vec3<float>{center.x, center.y, center.z});
	}

	Vec3<int> getSelectedTilePosition();
	virtual void setSelectedTilePosition(Vec3<int> newPosition);

	template <typename T> Vec2<T> tileToScreenCoords(Vec3<T> c, TileViewMode v) const
	{
		switch (v)
		{
			case TileViewMode::Isometric:
			{
				if (scene3d)
					return Vec2<T>(orbit.project(Vec3<double>(c) * sceneTile));
				T x = (c.x * isoTileSize.x / 2) - (c.y * isoTileSize.x / 2);
				T y = (c.x * isoTileSize.y / 2) + (c.y * isoTileSize.y / 2) - (c.z * isoTileSize.z);
				return Vec2<T>{x, y};
			}
			case TileViewMode::Strategy:
			{
				return Vec2<T>{c.x * stratTileSize.x, c.y * stratTileSize.y};
			}
		}
		LogError("Invalid view mode");
		return {0, 0};
	}
	template <typename T> Vec2<T> tileToScreenCoords(Vec3<T> c) const
	{
		return this->tileToScreenCoords(c, this->viewMode);
	}

	Vec2<float> tileToScreenCoords(Vec3<float> coords) const override
	{
		return this->tileToScreenCoords(coords, this->viewMode);
	}

	template <typename T> Vec2<T> tileToOffsetScreenCoords(Vec3<T> c, TileViewMode v) const
	{
		return this->tileToScreenCoords(c, v) + Vec2<T>{this->viewOffset()};
	}
	template <typename T> Vec2<T> tileToOffsetScreenCoords(Vec3<T> c) const
	{
		return this->tileToScreenCoords(c, this->viewMode) + Vec2<T>{this->viewOffset()};
	}

	template <typename T> Vec3<T> screenToTileCoords(Vec2<T> screenPos, T z, TileViewMode v) const
	{
		switch (v)
		{
			case TileViewMode::Isometric:
			{
				if (scene3d)
					return Vec3<T>(orbit.plane(Vec2<double>(screenPos), z * sceneTile.z) /
					               sceneTile);
				screenPos.y += (z * isoTileSize.z);
				T y =
				    ((screenPos.y / (isoTileSize.y / 2)) - (screenPos.x / (isoTileSize.x / 2))) / 2;
				T x =
				    ((screenPos.y / (isoTileSize.y / 2)) + (screenPos.x / (isoTileSize.x / 2))) / 2;
				return Vec3<T>{x, y, z};
			}
			case TileViewMode::Strategy:
			{
				return Vec3<T>{screenPos.x / stratTileSize.x, screenPos.y / stratTileSize.y, z};
			}
		}
		LogError("Invalid view mode");
		return {0, 0, z};
	}
	template <typename T> Vec3<T> screenToTileCoords(Vec2<T> screenPos, T z) const
	{
		return this->screenToTileCoords(screenPos, z, this->viewMode);
	}

	Vec3<float> screenToTileCoords(Vec2<float> screenPos, float z) const override
	{
		return this->screenToTileCoords(screenPos, z, this->viewMode);
	}

	template <typename T>
	Vec3<T> offsetScreenToTileCoords(Vec2<T> screenPos, T z, TileViewMode v) const
	{
		return this->screenToTileCoords(screenPos - Vec2<T>{this->viewOffset()}, z, v);
	}
	template <typename T> Vec3<T> offsetScreenToTileCoords(Vec2<T> screenPos, T z) const
	{
		return this->screenToTileCoords(screenPos - Vec2<T>{this->viewOffset()}, z, this->viewMode);
	}

	// Stage control
	void begin() override;
	void pause() override;
	void resume() override;
	void finish() override;
	void update() override;
	void eventOccurred(Event *e) override;
	bool isTransition() override;

	virtual void setViewMode(TileViewMode newMode);
	virtual TileViewMode getViewMode() const;

	void applyScrolling();
	void refreshDisplaySize();
	void renderStrategyOverlay(Renderer &r);
};
}; // namespace OpenApoc

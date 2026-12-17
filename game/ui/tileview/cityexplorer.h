#pragma once

#include "framework/stage.h"
#include "game/ui/tileview/citygl.h"
#include "game/ui/tileview/citymesh.h"
#include <chrono>
#include <future>

namespace OpenApoc
{
class GameState;
class Palette;
class RGBImage;

class CityExplorer : public Stage
{
	CityMesh mesh;
#ifdef CITY_GLES
	up<CityGL> gpu = mkup<CityGL>();
#endif
	CityCamera camera;
	sp<Palette> day, twilight;
	using Style = CityMesh::Style;
	Style style = Style::Upscaled;
	sp<RGBImage> frame, mini, coordinates;
	std::map<UString, sp<RGBImage>> labels;
	std::vector<std::pair<Rect<int>, int>> controls;
	Rect<int> mapArea;
	Vec2<int> dragStart{}, lastTap{}, viewport{};
	std::map<int64_t, Vec2<int>> fingers;
	std::chrono::steady_clock::time_point settle, tapped, touch;
	enum class Drag
	{
		None,
		Pan,
		Orbit,
		Navigate
	} drag = Drag::None;
	bool orbit = false, fit = false, menu = false, shift = false;
	bool lighting = true, dusk = false, pending = false;
	// Destroy the future before the snapshot and GL context it borrows.
	std::future<sp<RGBImage>> full;
	sp<RGBImage> drawScene(CityCamera projection, Vec2<int> size, CityMesh::Settings settings);
	void jump(int index);
	void navigate(Vec2<int> pos);
	void press(Vec2<int> pos, bool alternate);
	void move(Vec2<int> pos);
	void action(int key);
	void drawControls();
	void updateMap();
	void zoom(double factor, Vec2<double> cursor);

  public:
	CityExplorer(const GameState &state, sp<Palette> day, sp<Palette> twilight);
	void begin() override;
	void pause() override {}
	void resume() override {}
	void finish() override {}
	void eventOccurred(Event *event) override;
	void update() override {}
	void render() override;
	bool isTransition() override { return false; }
};
} // namespace OpenApoc

#include "game/ui/tileview/cityexplorer.h"
#include "forms/ui.h"
#include "framework/event.h"
#include "framework/font.h"
#include "framework/framework.h"
#include "framework/image.h"
#include "framework/keycodes.h"
#include "framework/palette.h"
#include "framework/renderer.h"
#include "game/state/city/building.h"
#include "game/state/city/city.h"
#include "game/state/city/scenery.h"
#include "game/state/gamestate.h"
#include "game/state/rules/city/scenerytiletype.h"
#include "game/ui/tileview/cityinput.h"
#include "library/strings_format.h"
#include "library/voxel.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <glm/geometric.hpp>
#include <map>

namespace OpenApoc
{
namespace
{
void stamp(OACityTile &tile, sp<Image> image)
{
	if (auto lazy = std::dynamic_pointer_cast<LazyImage>(image))
		image = lazy->getRealImage();
	auto sprite = std::dynamic_pointer_cast<PaletteImage>(image);
	if (!sprite)
		return;
	PaletteImageLock lock(sprite, ImageLockUse::Read);
	for (unsigned y = 0; y < std::min(49u, sprite->size.y); y++)
	{
		for (unsigned x = 0; x < std::min(65u, sprite->size.x); x++)
		{
			if (auto index = lock.get({x, y}))
				tile.sprite[y * 65 + x] = index;
		}
	}
}

struct Landmark
{
	const char *name;
	int lot;
	City3D::Point target{};
	double yaw = 30, pitch = 31, width = 0, height = 0;
};
constexpr Landmark places[] = {{"Downtown", -1, {1920, 1824, 54}, 33, 31},
                               {"Twin stacks", -1, {2612, 460, 42}, 45, 30, 272, 226},
                               {"Road ramp", -1, {1680, 1872, 24}, 23, 25, 120, 90},
                               {"Sculpture garden", -1, {2192, 1024, 23}, 45, 30, 190, 150},
                               {"People tubes", -1, {1984, 569.6, 40}, 32, 33, 282, 188},
                               {"Transfer tower", -1, {2448, 1008, 42}, 43, 31, 143, 106},
                               {"Tube lift", -1, {1276.8, 2201.6, 48}, 58, 31, 163, 121},
                               {"Wall vent", -1, {2576, 2800, 51}, 45, 31, 148, 112},
                               {"Cross tower", 20},
                               {"Raised homes", -1, {2288, 2720, 66}, 45, 31, 485, 360},
                               {"Golden dome", 37},
                               {"Blue roofs", 2},
                               {"Glass tower", 9},
                               {"Pyramid", 1},
                               {"Spaceport", 44},
                               {"Twin galleries", 30},
                               {"Gold spire", 35},
                               {"Outer blocks", 4}};

int tileId(UStringView name)
{
	constexpr UStringView prefix = "CITYTILE_CITYMAP_";
	if (name.substr(0, prefix.size()) != prefix)
		return 0;
	int id = 0;
	auto end = name.data() + name.size();
	auto result = std::from_chars(name.data() + prefix.size(), end, id);
	return result.ptr == end && id > 0 && id < 960 ? id : 0;
}
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
} // namespace

bool CityInput::update(const GameState &state)
{
	const auto &city = *state.current_city;
	bool supported = true;
	layout.assign(100000, 0);
	for (auto &part : city.scenery)
	{
		auto p = Vec3<int>(part->currentPosition) - Vec3<int>{20, 20, 1};
		if (part->destroyed || p.x < 0 || p.y < 0 || p.z < 0 || p.x >= 100 || p.y >= 100 ||
		    p.z >= 10)
			continue;
		int id = tileId(part->type.id);
		if (!id || part->falling)
			supported = false;
		layout[p.x + p.y * 100 + p.z * 10000] = id;
	}
	if (!tiles.empty())
		return supported;
	// Read the entire catalogue: reconstructed facades also sample tiles that
	// may have disappeared from this particular city.
	tiles.resize(960);
	for (auto &[name, type] : state.scenery_tile_types)
	{
		int id = tileId(name);
		if (!id || !type || !type->voxelMap)
			continue;
		auto &tile = tiles[id];
		tile.general = type->tile_type == SceneryTileType::TileType::General;
		tile.building = tile.general && type->value;
		stamp(tile, type->sprite);
		stamp(tile, type->overlaySprite);
		for (int i = 0; i < 16384; i++)
			tile.solid[i] = type->voxelMap->getBit({i % 32, i / 32 % 32, i / 1024});
	}
	for (auto &building : city.buildings)
	{
		auto bounds = building->bounds;
		lots.insert(lots.end(),
		            {bounds.p0.x - 20, bounds.p0.y - 20, bounds.p1.x - 20, bounds.p1.y - 20});
	}
	return supported;
}

CityExplorer::CityExplorer(const GameState &state, sp<Palette> day, sp<Palette> twilight)
    : day(day), twilight(twilight)
{
	CityInput input;
	input.update(state);
	loadCityTiles(mesh, input.tiles.data(), input.lots.data(), input.lots.size() / 4);
	mesh.layout = std::move(input.layout);
	mesh.build();
}

void CityExplorer::begin()
{
	viewport = {fw().displayGetWidth(), fw().displayGetHeight()};
	jump(0);
}

void CityExplorer::jump(int index)
{
	auto &place = places[index];
	double w = viewport.x, h = viewport.y;
	fit = false;
	camera.yaw = place.yaw;
	camera.pitch = place.pitch;
	if (place.lot < 0)
	{
		camera.center = place.target;
		camera.scale = index == 0 ? std::min(std::max(w / 1050, h / 1080), h / 620)
		                          : std::min(w / place.width, h / place.height);
		return;
	}
	if (place.lot >= int(mesh.lots.size()))
		return;
	auto lot = mesh.lots[place.lot];
	if (!Rect<int>(0, 0, 100, 100).within(lot))
		return;
	int top = 16;
	for (int y = lot.p0.y * 32; y < lot.p1.y * 32; y++)
		for (int x = lot.p0.x * 32; x < lot.p1.x * 32; x++)
			top = std::max<int>(top, mesh.scene.height[y * 3200 + x]);
	camera.center = {(lot.p0 + lot.p1) * 16, top * .5 + 10};
	int span = 23 * (lot.getWidth() + lot.getHeight());
	camera.scale = std::min(w / (span * 1.24), h / (span * .6 + top * 1.22));
}

void CityExplorer::zoom(double factor, Vec2<double> cursor)
{
	fit = false;
	camera.zoom(factor, cursor, mesh.pickHeight(camera, cursor, style),
	            camera.fitScale(viewport) * .8);
}

void CityExplorer::navigate(Vec2<int> pos)
{
	auto p = Vec2<double>(pos - mapArea.p0) * (3200. / mapArea.getWidth());
	camera.center = {clamp(p.x, 0., 3200.), clamp(p.y, 0., 3200.), 45};
	if (fit)
		camera.scale = std::min(viewport.x / 780., viewport.y / 480.);
	fit = false;
}

void CityExplorer::press(Vec2<int> pos, bool alternate)
{
	drag = Drag::None;
	for (auto it = controls.rbegin(); it != controls.rend(); it++)
		if (it->first.within(pos))
		{
			if (it->second < 0)
			{
				menu = false;
				jump(-it->second - 1);
			}
			else
				action(it->second);
			return;
		}
	if (menu)
	{
		menu = false;
		return;
	}
	if (mapArea.within(pos))
	{
		drag = Drag::Navigate;
		navigate(pos);
		return;
	}
	dragStart = pos;
	drag = orbit != alternate ? Drag::Orbit : Drag::Pan;
	auto now = Clock::now();
	if (!alternate && now - tapped < 330ms && length(Vec2<double>(lastTap - pos)) < 20)
	{
		auto cursor = pos - viewport / 2;
		camera.center = camera.plane(cursor, mesh.pickHeight(camera, cursor, style));
		camera.pan({0, 0});
		camera.scale = std::min(18., camera.scale * 2.5);
		fit = false;
		tapped = {};
	}
	else
	{
		tapped = alternate ? Clock::time_point{} : now;
		lastTap = pos;
	}
}

void CityExplorer::move(Vec2<int> pos)
{
	auto delta = pos - dragStart;
	dragStart = pos;
	if (drag == Drag::Navigate)
		navigate(pos);
	if (drag == Drag::Orbit)
		camera.orbit(delta.x * .36, delta.y * .27);
	if (drag == Drag::Pan)
	{
		fit = false;
		camera.pan(delta);
	}
}

void CityExplorer::action(int key)
{
	if (key == SDLK_j)
	{
		menu = !menu;
		return;
	}
	if (key == SDLK_ESCAPE && menu)
	{
		menu = false;
		return;
	}
	menu = false;
	switch (key)
	{
		case SDLK_ESCAPE:
			fw().stageQueueCommand({StageCmd::Command::POP});
			break;
		case SDLK_HOME:
			camera.fit(viewport);
			fit = true;
			break;
		case SDLK_r:
			camera.resetAngles();
			break;
		case SDLK_f:
			style = style == Style::Upscaled ? Style::Filled : Style::Upscaled;
			break;
		case SDLK_p:
			style = style == Style::Projection ? Style::Upscaled : Style::Projection;
			break;
		case SDLK_1:
		case SDLK_2:
		case SDLK_3:
		case SDLK_4:
		case SDLK_5:
			style = Style(key - SDLK_1);
			break;
		case SDLK_d:
			dusk = !dusk;
			break;
		case SDLK_l:
			if (style <= Style::Filled)
				lighting = !lighting;
			break;
		case SDLK_o:
			orbit = true;
			break;
		case SDLK_a:
			orbit = false;
			break;
		case SDLK_LEFT:
		case SDLK_RIGHT:
		case SDLK_UP:
		case SDLK_DOWN:
			fit = false;
			camera.pan({45 * ((key == SDLK_LEFT) - (key == SDLK_RIGHT)),
			            45 * ((key == SDLK_UP) - (key == SDLK_DOWN))});
			break;
		case SDLK_q:
			camera.orbit(-6, 0);
			break;
		case SDLK_e:
			camera.orbit(6, 0);
			break;
		case SDLK_LEFTBRACKET:
			camera.orbit(-30, 0);
			break;
		case SDLK_RIGHTBRACKET:
			camera.orbit(30, 0);
			break;
		case SDLK_w:
			camera.orbit(0, 4);
			break;
		case SDLK_s:
			camera.orbit(0, -4);
			break;
		case SDLK_PLUS:
		case SDLK_EQUALS:
			zoom(1.45, {0, 0});
			break;
		case SDLK_MINUS:
			zoom(1 / 1.45, {0, 0});
			break;
	}
}

void CityExplorer::eventOccurred(Event *event)
{
	auto now = Clock::now();
	auto before = camera;
	auto previousStyle = style;
	bool previousDusk = dusk, lit = lighting;
	switch (event->type())
	{
		case EVENT_FINGER_DOWN:
		case EVENT_FINGER_UP:
		case EVENT_FINGER_MOVE:
		{
			const auto &f = event->finger();
			Vec2<int> pos{f.X, f.Y};
			touch = now;
			if (event->type() == EVENT_FINGER_UP)
			{
				fingers.erase(f.Id);
				if (fingers.empty())
				{
					settle = now;
					drag = Drag::None;
				}
				else
					dragStart = fingers.begin()->second;
				return;
			}
			if (event->type() == EVENT_FINGER_DOWN)
			{
				fingers[f.Id] = pos;
				if (fingers.size() == 1)
					press(pos, false);
				else
					tapped = {};
			}
			else if (fingers.count(f.Id))
			{
				auto prev = fingers[f.Id];
				fingers[f.Id] = pos;
				if (fingers.size() == 2)
				{
					auto other = fingers.begin();
					if (other->first == f.Id)
						++other;
					auto anchor = other->second;
					zoom(length(Vec2<double>(pos - anchor)) /
					         std::max(1., length(Vec2<double>(prev - anchor))),
					     Vec2<double>(prev + anchor - viewport) * .5);
					camera.pan(Vec2<double>(pos - prev) * .5);
				}
				else if (fingers.size() == 1)
					move(pos);
			}
			break;
		}
		case EVENT_MOUSE_DOWN:
		case EVENT_MOUSE_UP:
		case EVENT_MOUSE_MOVE:
		{
			if (!fingers.empty() || now - touch < 100ms)
				return;
			auto &mouse = event->mouse();
			Vec2<int> pos{mouse.X, mouse.Y};
			if (event->type() == EVENT_MOUSE_UP)
			{
				settle = now;
				drag = Drag::None;
				return;
			}
			if (event->type() == EVENT_MOUSE_DOWN)
				press(pos, shift || !Event::isPressed(mouse.Button, Event::MouseButton::Left));
			else if (drag != Drag::None && mouse.Button)
				move(pos);
			else
				return;
			break;
		}
		case EVENT_MOUSE_SCROLL:
		{
			auto &mouse = event->mouse();
			zoom(std::exp(clamp(.2 * mouse.WheelVertical, -.65, .65)),
			     Vec2<int>{mouse.X, mouse.Y} - viewport / 2);
			break;
		}
		case EVENT_KEY_DOWN:
		case EVENT_KEY_UP:
		{
			auto &key = event->keyboard();
			shift = key.Modifiers & KMOD_SHIFT;
			if (event->type() == EVENT_KEY_UP ||
			    (key.Modifiers & (KMOD_ALT | KMOD_CTRL | KMOD_GUI)))
				return;
			action(key.KeyCode);
			break;
		}
		case EVENT_WINDOW_DEACTIVATE:
			drag = Drag::None;
			fingers.clear();
			shift = false;
			return;
		default:
			return;
	}
	// Opening the menu or pressing down before a drag must not stall input by
	// rendering an unchanged city. Surface comparisons go straight to full size.
	if (style != previousStyle || dusk != previousDusk || lighting != lit)
		settle = now;
	else if (camera.center != before.center || camera.scale != before.scale ||
	         camera.yaw != before.yaw || camera.pitch != before.pitch)
		settle = now + 55ms;
	else
		return;
	frame.reset();
}

void CityExplorer::updateMap()
{
	mini = mksp<RGBImage>(Vec2<unsigned>{400, 400});
	RGBImageLock lock(mini);
	CityCamera reference;
	reference.fit(viewport);
	auto font = ui().getFont("smallset");
	coordinates =
	    font->getString(
	            format("{0:02}, {1:02}    {2:.1f}x", std::min(99, int(camera.center.x) / 32),
	                   std::min(99, int(camera.center.y) / 32), camera.scale / reference.scale))
	        ->toRGBImage(font->getPalette());
	auto x = camera.project({8, 0, 16}) - camera.project({0, 0, 16});
	auto y = camera.project({0, 8, 16}) - camera.project({0, 0, 16});
	auto origin = camera.project({4, 4, 16});
	for (int j = 0; j < 400; j++)
		for (int i = 0; i < 400; i++)
		{
			int z = mesh.scene.height[(8 * j + 4) * 3200 + i * 8 + 4],
			    ground = mesh.layout[j / 4 * 100 + i / 4];
			Colour color =
			    z > 30 ? Colour{uint8_t(74 + z), uint8_t(102 + z), uint8_t(std::min(255, 116 + z))}
			    : z > 16                         ? Colour{126, 165, 177}
			    : ground >= 169 && ground <= 174 ? Colour{30, 49, 61}
			                                     : Colour{47, 91, 96};
			auto screen = origin + double(i) * x + double(j) * y;
			double edge = std::min((viewport.x * .5 - std::abs(screen.x)) / std::hypot(x.x, y.x),
			                       (viewport.y * .5 - std::abs(screen.y)) / std::hypot(x.y, y.y));
			if (std::abs(edge) < 2.5 ||
			    std::hypot(camera.center.x - 8 * i, camera.center.y - 8 * j) < 48)
				color = {255, 218, 141};
			else if (edge > 0)
				color = {uint8_t(mix(color.r, 132, .19)), uint8_t(mix(color.g, 217, .19)),
				         uint8_t(mix(color.b, 255, .19))};
			lock.set({i, j}, color);
		}
}

void CityExplorer::drawControls()
{
	auto &r = *fw().renderer;
	auto font = ui().getFont("smalfont");
	controls.clear();
	int w = viewport.x, h = viewport.y, bar = clamp(h / 20, 24, 40), pad = bar / 3;
	const Colour panel{10, 24, 40, 245}, border{59, 102, 120}, active{23, 88, 105},
	    accent{127, 225, 226};
	auto button = [&](int x, int y, int width, const UString &text, int key, bool selected = false)
	{
		Rect<int> box{x, y, x + width, y + bar};
		if (key)
			controls.emplace_back(box, key);
		r.drawFilledRect(box.p0, box.size(), selected ? active : panel);
		r.drawRect(box.p0, box.size(), selected ? accent : border);
		if (text.empty())
			return;
		auto &label = labels[text];
		if (!label)
			label = font->getString(tr(text))->toRGBImage(font->getPalette());
		float scale = std::min({float(width - 6) / label->size.x, float(bar - 6) / label->size.y,
		                        h >= 900 ? 2.f : 1.f});
		auto size = Vec2<int>(Vec2<float>(label->size) * scale);
		r.drawScaled(label, box.p0 + (box.size() - size) / 2, size);
	};
	int unit = std::min((w - pad * 2) / 7, bar * 5 / 2), left = std::min(unit * 3, w - 2 * pad);
	button(pad, pad, unit, "Return", SDLK_ESCAPE);
	button(pad + unit, pad, unit, "Jump to...", SDLK_j, menu);
	button(pad + 2 * unit, pad, unit, "Full city", SDLK_HOME, fit);
	int row = w < left + unit * 7 + pad * 3 ? pad + bar + 4 : pad;
	int start = w - pad - unit * 7;
	button(start, row, unit, "Lighting", SDLK_l, lighting && style <= Style::Filled);
	button(start + unit, row, unit, "Dusk", SDLK_d, dusk);
	const char *modes[] = {"Upscaled", "Filled", "Projection", "Voxels", "Mesh"};
	for (int i = 0; i < 5; i++)
		button(start + (2 + i) * unit, row, unit, modes[i], SDLK_1 + i, int(style) == i);
	int side = clamp(h / 5, 80, 180);
	mapArea = {pad, h - pad - side - 20, pad + side, h - pad - 20};
	r.drawFilledRect(mapArea.p0 - 2, mapArea.size() + Vec2<int>{4, 24}, panel);
	r.drawScaled(mini, mapArea.p0, mapArea.size(), Renderer::Scaler::Linear);
	r.draw(coordinates, {pad + (side - int(coordinates->size.x)) / 2, h - pad - 16});
	int control = std::min((w - 3 * pad - side) / 7, bar * 2), bottom = h - pad - bar;
	start = w - pad - control * 7;
	button(start, bottom, control, "Pan", SDLK_a, !orbit);
	button(start + control, bottom, control, "Orbit", SDLK_o, orbit);
	button(start + 2 * control, bottom, control, "", SDLK_r);
	Vec2<float> compass{start + control * 2.5f, bottom + bar * .5f};
	double angle = (45 - camera.yaw) * City3D::pi / 180;
	auto tip = Vec2<float>(sin(angle), -cos(angle)) * (bar * .28f);
	Vec2<float> wing{-tip.y * .62f, tip.x * .62f};
	for (auto side : {wing, -wing})
	{
		r.drawLine(compass + tip, compass - tip + side, accent, 2);
		r.drawLine(compass - tip + side, compass - tip * .45f, accent, 2);
	}
	button(start + 3 * control, bottom, control, "<", SDLK_LEFTBRACKET);
	button(start + 4 * control, bottom, control, ">", SDLK_RIGHTBRACKET);
	button(start + 5 * control, bottom, control, "+", SDLK_PLUS);
	button(start + 6 * control, bottom, control, "-", SDLK_MINUS);
	if (start - side > 540)
		button(side + pad * 3, bottom, start - side - 4 * pad,
		       orbit ? "Drag: orbit    Right drag: pan    Double-click: focus    F: compare"
		             : "Drag: pan    Right drag: orbit    Double-click: focus    F: compare",
		       0);
	if (menu)
	{
		int width = std::min((w - pad * 2) / 2, bar * 5);
		int top = row + bar + 4;
		for (int i = 0; i < int(std::size(places)); i++)
			button(pad + width * (i / 9), top + bar * (i % 9), width, places[i].name, -i - 1);
	}
}

sp<RGBImage> CityExplorer::drawScene(CityCamera projection, Vec2<int> size,
                                     CityMesh::Settings settings)
{
	double budget = settings.motion ? 102400 : 3600000;
	double ratio = std::min(1., std::sqrt(budget / size.x / size.y));
	Vec2<unsigned> target{std::round(size.x * ratio), std::round(size.y * ratio)};
	auto image = mksp<RGBImage>(target);
	RGBImageLock lock(image);
	projection.scale *= ratio;
	auto pixels = static_cast<Colour *>(lock.getData());
	const auto &palette = (settings.dusk ? twilight : day)->colours;
#ifdef CITY_GLES
	if (!settings.motion && gpu)
	{
		if (!gpu->render(mesh, projection, target, palette, pixels,
		                 {settings.style, settings.lighting, settings.dusk}))
		{
			LogWarning("City GLES3 pass unavailable, switching to software rendering");
			gpu.reset();
		}
		else
		{
			for (unsigned y = 0; y < target.y; y++)
				for (unsigned x = 0; x < target.x; x++)
				{
					auto &pixel = pixels[y * target.x + x];
					if (!pixel.a)
						pixel = CityMesh::background(target, x, y);
				}
			return image;
		}
	}
#endif
	mesh.render(projection, target, palette, pixels, settings);
	return image;
}

void CityExplorer::render()
{
	Vec2<int> size{fw().displayGetWidth(), fw().displayGetHeight()};
	if (size.x <= 0 || size.y <= 0)
		return;
	if (!frame || viewport != size)
	{
		viewport = size;
		if (fit)
			camera.scale = camera.fitScale(size);
		frame = drawScene(camera, size, {style, lighting, dusk, true});
		pending = true;
		updateMap();
	}
	if (full.valid() && full.wait_for(0ms) == std::future_status::ready)
	{
		auto result = full.get();
		if (!pending)
			frame = std::move(result);
	}
	if (pending && !full.valid() && Clock::now() >= settle)
	{
		pending = false;
		full = std::async(std::launch::async, &CityExplorer::drawScene, this, camera, size,
		                  CityMesh::Settings{style, lighting, dusk});
	}
	fw().renderer->drawScaled(frame, {0, 0}, size);
	drawControls();
}
} // namespace OpenApoc

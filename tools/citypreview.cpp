#include "cityhud.h"
#ifdef CHARACTER_VIEWER
#include "character.h"
#endif
#include "game/ui/tileview/cityflight.h"
#include "game/ui/tileview/citygl.h"
#ifdef GROUND_FX
#include "game/ui/tileview/groundfx.h"
#endif
#include "game/ui/tileview/groundgl.h"
#include <SDL.h>
#include <algorithm>
#include <boost/property_tree/json_parser.hpp>
#include <filesystem>
#include <fstream>
#include <future>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <tuple>
#include <zlib.h>

using namespace OpenApoc;
namespace
{
using Style = CityMesh::Style;
constexpr double pi = City3D::pi;
const Vec2<int> downtown[] = {{60, 57}, {28, 34}, {34, 23}, {60, 57}, {65, 37}};
struct Portrait
{
	double yaw, pitch, radius;
	const char *equipment;
};
#include "citycontrols.h"

std::vector<uint8_t> unpack(const std::string &path)
{
	std::unique_ptr<gzFile_s, decltype(&gzclose)> file(gzopen(path.c_str(), "rb"), gzclose);
	if (!file)
		throw std::runtime_error("Cannot open " + path);
	std::vector<uint8_t> data;
	std::array<uint8_t, 65536> chunk;
	while (int n = gzread(file.get(), chunk.data(), chunk.size()))
	{
		if (n < 0 || data.size() + n > 96 * 1024 * 1024)
			throw std::runtime_error("Invalid scene: " + path);
		data.insert(data.end(), chunk.begin(), chunk.begin() + n);
	}
	return data;
}

#ifdef GROUND_FX
void loadArmour(GroundMesh &map, const std::filesystem::path &scene)
{
	std::ifstream input(scene.parent_path() / "armour.bin", std::ios::binary);
	if (!input)
		return;
	map.suits.resize(3);
	for (auto &mesh : map.suits)
	{
		uint32_t count;
		// Three vertices per triangle: position, normal and RGBA paint.
		if (!input.read(reinterpret_cast<char *>(&count), sizeof(count)) || !count || count % 30 ||
		    count > 4000000)
			throw std::runtime_error("Invalid Ground armour mesh");
		mesh.resize(count);
		if (!input.read(reinterpret_cast<char *>(mesh.data()), count * sizeof(float)))
			throw std::runtime_error("Incomplete Ground armour mesh");
	}
}
#endif

struct GroundLayer
{
	GroundGL gpu;
	GroundMesh map;
	std::vector<Colour> model, sprites;
	std::tuple<Vec2<int>, double, Vec2<double>, int, bool, bool> comparison;

	// The WebGL canvas sits over a dotted radial gradient. Composite after
	// resolving the four samples, so partially covered edges stay smooth.
	void composite(Vec2<int> size, std::vector<Colour> &pixels) const
	{
		for (int y = 0; y < size.y; y++)
			for (int x = 0; x < size.x; x++)
			{
				auto &p = pixels[y * size.x + x];
				if (p.a < 255)
				{
					double u = x + .5 - size.x * .5, v = y + .5 - size.y * .5;
					double r = hypot(u / size.x, v / size.y) * sqrt(2.);
					Vec3<double> mid{16, 30, 45};
					auto bg = r < .65 ? mid + Vec3<double>{21, 30, 35} * (1 - r / .65)
					                  : mid - Vec3<double>{4, 8, 11} * ((r - .65) / .35);
					double d = hypot(remainder(u, 24.), remainder(v, 24.));
					bg += (Vec3<double>{112, 151, 178} - bg) *
					      (.2 * std::clamp((1.3 - d) / .3, 0., 1.));
					bg *= 1 - p.a / 255.;
					// Additive flashes can be brighter than their coverage.
					auto channel = [](double value)
					{ return uint8_t(std::min(255., round(value))); };
					p = {channel(p.r + bg.x), channel(p.g + bg.y), channel(p.b + bg.z)};
				}
			}
	}

	void draw(GroundCamera view, Vec2<int> size, double density, std::vector<Colour> &pixels,
	          bool draft)
	{
		double split = view.spriteFraction;
		view.zoom *= density;
		view.pan *= density;
		if (draft)
		{
			map.drawMotion(view, size, pixels.data());
			composite(size, pixels);
			return;
		}
		auto render = [&](std::vector<Colour> &out)
		{
			out.resize(pixels.size());
			if (!gpu.render(map, view, size, out.data()))
				throw std::runtime_error("GLES3 Ground preview failed");
			composite(size, out);
		};
		if (split == 0 || split == 1)
		{
			render(pixels);
			return;
		}
		// The divider only changes which columns are visible. Reuse both fully
		// resolved images until the camera, layout or cutaway changes.
		// Compare locks the angles to isometric and uses the painted model.
		auto key = std::make_tuple(size, view.zoom, view.pan, view.level, view.solo, view.walls);
		if (view.effects)
			render(pixels);
		else if (model.empty() || comparison != key)
		{
			view.spriteFraction = 1;
			render(sprites);
			model.clear();
			comparison = key;
		}
		if (!view.effects && (model.empty() || view.milliseconds >= 0))
		{
			view.spriteFraction = 0;
			render(model);
		}
		int divider = std::round(split * size.x);
		for (int y = 0; y < size.y; y++)
		{
			int row = y * size.x;
			if (!view.effects)
			{
				std::copy_n(sprites.data() + row, divider, pixels.data() + row);
				std::copy_n(model.data() + row + divider, size.x - divider,
				            pixels.data() + row + divider);
			}
			for (int x = divider; x < std::min(size.x, divider + 2); x++)
			{
				auto &p = pixels[row + x];
				p = {uint8_t((p.r + 4 * 236) / 5), uint8_t((p.g + 4 * 254) / 5),
				     uint8_t((p.b + 4 * 255) / 5)};
			}
		}
	}
};

#ifdef GROUND_FX
struct Playback
{
	sp<const GroundFx::Timeline> scene;
	uint32_t seed = 7;
	double time = 0, end = 0;
	Uint32 last = 0;
	bool playing = false;
	bool unavailable = false;
	SDL_Rect slider{};
	void tick()
	{
		auto now = SDL_GetTicks();
		if (playing)
			time = std::min(end, time + (now - last) / 1000.);
		last = now;
		if (time >= end)
			playing = false;
	}
	void seek(int x)
	{
		playing = false;
		time = end * std::clamp(double(x - slider.x) / slider.w, 0., 1.);
	}
	void key(int k, const GroundMesh &map, int level)
	{
		if (k == SDLK_LEFTBRACKET || k == SDLK_RIGHTBRACKET || k == SDLK_HOME)
		{
			if (k != SDLK_HOME)
				seed = k == SDLK_LEFTBRACKET ? std::max(1u, seed - 1) : std::min(9999u, seed + 1);
			*this = Playback{nullptr, seed};
			return;
		}
		if (k != SDLK_f && k != SDLK_b)
			return;
		if (!scene)
		{
			scene = GroundFx::stage(map, level, seed);
			end = GroundFx::duration(*scene);
			unavailable = !end;
			if (unavailable)
			{
				scene.reset();
				return;
			}
		}
		tick();
		if (k == SDLK_b || time >= end)
			time = 0;
		playing = k == SDLK_b || !playing;
	}
};
#endif

struct Ground
{
	struct Set
	{
		std::string title, path, source, number;
		std::string choice() const { return number + " · " + title; }
	};
	std::vector<Set> sets;
	size_t selected = 0, layout = 0;
	std::vector<uint8_t> bytes;
	sp<GroundLayer> layer;
	GroundCamera camera{};
#ifdef GROUND_FX
	Playback playback;
#endif
	double fitZoom = 1, split = .5;
	bool sliding = false;
	bool comparing() const { return camera.spriteFraction > 0 && camera.spriteFraction < 1; }
	// Ground's canvas excludes the header and footer, unlike the city canvas.
	static SDL_Rect viewport(Vec2<int> size)
	{
		int header = size.x <= 770 && size.y > 500 ? 113 : size.x <= 1040 ? 65 : 75;
		int footer = size.y <= 500 ? 0 : size.x <= 770 ? 29 : 35;
		return {0, header, size.x, size.y - header - footer};
	}
	void fit(Vec2<int> size, bool top = false)
	{
		auto s = layer->map.size;
		double w = top ? s.x * 24 * sqrt(2.) : (s.x + s.y) * 24.;
		double h = top ? s.y * 24 * sqrt(2.) : (s.x + s.y) * 12. + s.z * 40.;
		bool narrow = size.x <= 770 && size.y > 500;
		fitZoom = std::max(.02, std::min((size.x - (narrow ? 24 : 160)) / w,
		                                 (viewport(size).h - (narrow ? 200 : 124)) / h));
		camera.zoom = fitZoom;
		camera.pan = {0, -22};
		camera.yaw = top ? pi / 2 : pi / 4;
		camera.pitch = top ? pi / 2 : pi / 6;
	}

	void show(size_t next, Vec2<int> size)
	{
		layout = next;
		layer = mksp<GroundLayer>();
		layer->map = GroundMesh::decode(bytes, next);
#ifdef GROUND_FX
		loadArmour(layer->map, sets[selected].path);
		playback = Playback{nullptr, playback.seed};
#endif
		camera.solo = false;
		camera.level = layer->map.level;
		camera.walls = true;
		fit(size);
	}

	void load(size_t index, Vec2<int> size)
	{
		selected = index;
		bytes = unpack(sets[index].path);
		show(0, size);
	}

	void orbit(double delta, double pitch)
	{
		auto &c = camera;
		double focus = std::clamp(c.zoom / fitZoom - 1, 0., 1.);
		double h = (c.level - .5 - layer->map.size.z * .5) * 20 * 2.30940108 * c.zoom * focus;
		double depth = (c.pan.y + 22 - h * cos(c.pitch)) / sin(c.pitch);
		c.pan = {c.pan.x * cos(delta) + depth * sin(delta),
		         (depth * cos(delta) - c.pan.x * sin(delta)) * sin(pitch) + h * cos(pitch) - 22};
		c.yaw += delta;
		c.pitch = pitch;
	}

	void key(int k, Vec2<int> size)
	{
		auto &c = camera;
		if (k == SDLK_LEFT || k == SDLK_RIGHT)
			return load((selected + (k == SDLK_LEFT ? sets.size() - 1 : 1)) % sets.size(), size);
		auto &map = layer->map;
		if (k == SDLK_TAB)
			return show((layout + 1) % map.layouts, size);
#ifdef GROUND_FX
		playback.key(k, map, c.level);
		if (k == SDLK_f && playback.scene && c.spriteFraction == 1)
			c.spriteFraction = 0;
		if (k == SDLK_UP || k == SDLK_DOWN)
			playback.unavailable = false;
#endif
		if (!c.spriteFraction && (k == SDLK_q || k == SDLK_e))
			orbit(k == SDLK_q ? -pi / 4 : pi / 4, c.pitch);
		if (k == SDLK_r || (k == SDLK_t && !c.spriteFraction))
			fit(size, k == SDLK_t);
		if (k == SDLK_w)
			c.walls = !c.walls;
		if (k == SDLK_i)
			c.solo = !c.solo;
		if (k == SDLK_UP || k == SDLK_DOWN)
		{
			int step = k == SDLK_UP ? 1 : -1;
			for (int z = c.level + step; z > 0 && z <= map.size.z; z += step)
				if (std::any_of(map.batches.begin(), map.batches.end(),
				                [z](const auto &b) { return b.floor + 1 == z; }))
				{
					c.level = z;
					break;
				}
		}
		if (k >= SDLK_1 && k <= (map.sprites.empty() ? SDLK_2 : SDLK_4))
		{
			c.mesh = k == SDLK_2;
			c.spriteFraction = k == SDLK_3 ? 1 : k == SDLK_4 ? split : 0;
			if (c.spriteFraction)
				orbit(pi / 4 - c.yaw, pi / 6);
		}
	}
};

struct CityLayer
{
	BakedCity data;
	CityGL full;
	std::string spritePath;
	std::vector<uint8_t> sprites;
};

enum class Picture
{
	Hidden,
	Sprites,
	Compare
};

struct Frame
{
	Vec2<int> size;
	std::vector<Colour> pixels;
	Uint32 duration;
	std::vector<Colour> sprites;
	bool animate = false;
};

// Each job owns its camera and keeps its scene alive across layout or city changes.
struct Shot
{
	Vec2<int> size;
	sp<CityLayer> city;
	CityCamera camera;
	Style style;
	bool lighting, dusk;
	sp<GroundLayer> layer;
	GroundCamera ground;
	std::optional<FlightView> flight;
	Picture picture = Picture::Hidden;
#ifdef GROUND_FX
	Playback playback{};
#endif
	enum class Pass
	{
		Motion,
		Preview,
		Full
	};
	Frame render(Pass pass) const;
};

struct Preview
{
	CityHUD hud;
	enum Command
	{
		District = 1000,
		Landmark,
		Tileset,
		Layout,
		Altitude,
		Stance,
		Pan,
		Orbit,
		Upscale,
		Filled,
		Mesh,
		Sprites,
		Compare,
		Floor = 2000,
		Choice = 10000
	};
	std::vector<int> destinations;
	std::string root;
	bool hasRoster = false;
	int number;
	sp<CityLayer> city;
	CityCamera camera;
	bool lighting = true, dusk = false, turn = false, navigating = false;
	std::optional<CityFlight> flight;
	int model = -1, carrier = 0;
	double yaw = 0, pitch = 0, magnification = 1, quality = 1;
	int frames = 0, frameTime = 0;
	Uint32 last = 0;
	std::set<int> keys;
	Style style = Style::Upscaled;
	Picture picture = Picture::Hidden;
	Vec2<double> freeAngle{};
	double split = .5;
	bool sliding = false, sliderFocus = false;
	Uint32 spriteError = 0;
	bool fit = false;
	bool slow = false;
	size_t landmark = 0;
	up<Ground> ground;
	Vec2<int> size{1280, 720};
	bool locked() const { return picture != Picture::Hidden; }
	void lockAngle()
	{
		freeAngle = {camera.yaw, camera.pitch};
		camera.resetAngles();
		turn = false;
	}
	void mode(int id)
	{
		spriteError = 0;
		sliding = sliderFocus = false;
		if (id == Sprites || id == Compare)
		{
			if (city->spritePath.empty())
				return;
			if (city->sprites.empty())
			{
				try
				{
					auto data = unpack(city->spritePath);
					if (data.size() != BakedCity::spriteBytes)
						throw std::runtime_error("Incomplete city sprites");
					city->sprites = std::move(data);
				}
				catch (const std::runtime_error &e)
				{
					std::cerr << e.what() << '\n';
					spriteError = SDL_GetTicks() + 4500;
					return;
				}
			}
			if (!locked())
				lockAngle();
			picture = id == Sprites ? Picture::Sprites : Picture::Compare;
		}
		else if (locked())
		{
			camera.yaw = freeAngle.x;
			camera.pitch = freeAngle.y;
			picture = Picture::Hidden;
		}
		style = id == Mesh ? Style::Mesh : id == Filled ? Style::Filled : Style::Upscaled;
	}
	void center()
	{
		camera = {33,
		          31,
		          {downtown[number - 1] * 32, 54},
		          std::min(std::max(size.x / 1050., size.y / 1080.), size.y / 620.)};
		if (locked())
			lockAngle();
		fit = false;
	}
	void load(int next)
	{
		auto data = unpack(root + "/city-" + std::to_string(next) + ".bin");
		std::istringstream input(std::string(data.begin(), data.end()));
		auto previous = picture;
		picture = Picture::Hidden;
		city = mksp<CityLayer>();
		city->data = BakedCity::decode(input);
		auto path = root + "/sprites-" + std::to_string(next) + ".bin";
		if (std::ifstream(path, std::ios::binary))
			city->spritePath = path;
		number = next;
		landmark = 0;
		center();
		if (previous != Picture::Hidden)
			mode(previous == Picture::Compare ? Compare : Sprites);
		hud.mini.clear();
		destinations = {0};
		for (int i = 1; i < int(std::size(places)); i++)
			for (auto &v : city->data.views)
				if (v.key == places[i].first)
					destinations.push_back(i);
	}

	void jump(const BakedCity::View &view)
	{
		fit = false;
		camera = {view.yaw, view.pitch, view.center,
		          std::min(size.x / view.width, size.y / view.height)};
		if (locked())
			lockAngle();
	}

	void enterGround(int set = 0)
	{
		if (!set)
			set = fit ? 2 : city->data.groundSet(number, camera.center);
		boost::property_tree::ptree catalog;
		boost::property_tree::read_json(root + "/ground/catalog.json", catalog);
		ground = mkup<Ground>();
		size_t index = 0;
		for (auto &item : catalog.get_child("sets"))
		{
			auto &row = item.second;
			auto id = row.get<std::string>("id");
			auto count = row.get<int>("count");
			ground->sets.push_back(
			    {row.get<std::string>("title"), root + "/ground/" + row.get<std::string>("file"),
			     row.get<std::string>("group") + " · " + id + " · " + std::to_string(count) +
			         (count == 1 ? " sector" : " sectors"),
			     id.substr(0, 2)});
			if (std::stoi(id.substr(0, 2)) == set)
				index = ground->sets.size();
		}
		if (!index)
			throw std::runtime_error("Missing ground tileset");
		ground->load(index - 1, size);
	}
	std::string title() const
	{
		if (!ground)
			return flight ? (model >= 0 ? "Hangar" : "Flight") : "Mega-Primus";
		auto &g = *ground;
		auto &set = g.sets[g.selected];
		return set.title + " · ground/#" + set.number + "/" + g.layer->map.keys[g.layout] + "/" +
		       std::to_string(g.camera.level);
	}
	void open(const std::string &place)
	{
		if (place == "center")
			return center();
		if (place == "fly" || place == "all")
			return key(place == "fly" ? SDLK_v : SDLK_HOME);
		if (place.rfind("ground/#", 0) == 0)
		{
			std::istringstream path(place.substr(8));
			std::string set, layout;
			std::getline(path, set, '/');
			enterGround(std::stoi(set));
			if (std::getline(path, layout, '/'))
			{
				auto &choices = ground->layer->map.keys;
				auto match = std::find(choices.begin(), choices.end(), layout);
				if (match == choices.end())
					throw std::runtime_error("Unknown Ground layout");
				if (match != choices.begin())
					ground->show(match - choices.begin(), size);
				int level;
				auto &batches = ground->layer->map.batches;
				if (path >> level && std::any_of(batches.begin(), batches.end(), [&](const auto &b)
				                                 { return b.floor + 1 == level; }))
					ground->camera.level = level;
			}
			return;
		}
		for (auto &v : city->data.views)
			if (v.key == place)
				return jump(v);
		throw std::runtime_error("Unknown landmark");
	}

	bool live() const { return flight && model < 0 && (!flight->paused || !keys.empty()); }
	// The UI is drawn independently from the scene. Don't put a cockpit over
	// the hangar (or a cutaway slider over the city) while the next frame loads.
	auto sceneKey() const
	{
		return std::make_tuple(number, ground ? ground->selected + 1 : 0,
		                       ground ? ground->layout : 0, bool(flight), model, picture);
	}
	void follow(bool on)
	{
		flight->following = on;
		if (on)
			keys.clear();
	}
	void pilotKey(int k)
	{
		auto &f = *flight;
		if (model >= 0)
		{
			if (k == SDLK_ESCAPE || k == SDLK_h)
			{
				model = -1;
				last = SDL_GetTicks();
				return;
			}
			if (k >= SDLK_1 && k <= SDLK_4)
			{
				model = k - SDLK_1;
				k = SDLK_r;
			}
			if (k == SDLK_r || k == SDLK_t || k == SDLK_b)
			{
				yaw = k == SDLK_r ? portraits[model].yaw : k == SDLK_t ? -90 : 90;
				pitch = k == SDLK_r ? portraits[model].pitch : -yaw;
				magnification = 1;
			}
			yaw += 10 * ((k == SDLK_RIGHT) - (k == SDLK_LEFT));
			pitch = std::clamp(pitch + 10 * ((k == SDLK_UP) - (k == SDLK_DOWN)), -90., 90.);
			if (k == SDLK_PLUS || k == SDLK_EQUALS || k == SDLK_MINUS)
				zoom(k == SDLK_MINUS ? .8 : 1.25, {});
			return;
		}
		if (!live())
			last = SDL_GetTicks();
		switch (k)
		{
			case SDLK_ESCAPE:
				keys.clear();
				flight.reset();
				break;
			case SDLK_h:
				keys.clear();
				model = f.rider;
				pilotKey(SDLK_r);
				break;
			case SDLK_1:
			case SDLK_2:
				f.rider = carrier = k - SDLK_1;
				follow(true);
				break;
			case SDLK_f:
				follow(!f.following);
				break;
			case SDLK_p:
				f.paused = !f.paused;
				break;
			case SDLK_w:
			case SDLK_a:
			case SDLK_s:
			case SDLK_d:
			case SDLK_q:
			case SDLK_e:
				keys.insert(k);
				follow(false);
				break;
		}
	}
	void key(int k)
	{
		if (flight)
			return pilotKey(k);
		if (k == SDLK_EQUALS || k == SDLK_PLUS || k == SDLK_MINUS)
		{
			double step = ground ? 1.4 : 1.45;
			zoom(k == SDLK_MINUS ? 1 / step : step, {0, 0});
			return;
		}
		if (ground)
		{
			if (k == SDLK_ESCAPE || k == SDLK_g)
				ground.reset();
			else
				ground->key(k, size);
			return;
		}
		if (locked() && (k == SDLK_q || k == SDLK_e || k == SDLK_w || k == SDLK_s ||
		                 k == SDLK_LEFTBRACKET || k == SDLK_RIGHTBRACKET || k == SDLK_r))
			return;
		switch (k)
		{
			case SDLK_q:
			case SDLK_e:
				camera.orbit(k == SDLK_q ? -6 : 6, 0);
				break;
			case SDLK_w:
			case SDLK_s:
				camera.orbit(0, k == SDLK_w ? 4 : -4);
				break;
			case SDLK_LEFT:
			case SDLK_RIGHT:
			case SDLK_UP:
			case SDLK_DOWN:
				fit = false;
				camera.pan({45 * ((k == SDLK_LEFT) - (k == SDLK_RIGHT)),
				            45 * ((k == SDLK_UP) - (k == SDLK_DOWN))});
				break;
			case SDLK_g:
				enterGround();
				break;
			case SDLK_TAB:
				jump(city->data.views[landmark++ % city->data.views.size()]);
				break;
			case SDLK_v:
				flight.emplace(city->data.mesh.scene.height, downtown[number - 1]);
				flight->rider = carrier;
				frames = frameTime = 0;
				last = SDL_GetTicks();
				break;
			case SDLK_c:
				center();
				break;
			case SDLK_LEFTBRACKET:
			case SDLK_RIGHTBRACKET:
				camera.orbit(k == SDLK_LEFTBRACKET ? -30 : 30, 0);
				break;
			case SDLK_HOME:
				camera.fit(size);
				if (locked())
					lockAngle();
				fit = true;
				break;
			case SDLK_r:
				camera.resetAngles();
				break;
			case SDLK_l:
				if (picture != Picture::Sprites && style != Style::Mesh)
					lighting = !lighting;
				break;
			case SDLK_d:
				dusk = !dusk;
				break;
			case SDLK_f:
				mode(!locked() && style == Style::Upscaled ? Filled : Upscale);
				break;
			case SDLK_m:
				mode(style == Style::Mesh ? Upscale : Mesh);
				break;
			case SDLK_1:
			case SDLK_2:
			case SDLK_3:
			case SDLK_4:
			case SDLK_5:
				mode(Upscale + k - SDLK_1);
				break;
		}
	}

	void navigate(int x, int y)
	{
		auto r = hud.map;
		camera.center = {std::clamp((x - r.x) * 3200. / r.w, 0., 3200.),
		                 std::clamp((y - r.y) * 3200. / r.h, 0., 3200.), 45};
		if (fit)
			camera.scale = std::min(size.x / 780., size.y / 480.);
		fit = false;
	}
	void action(int id)
	{
		if (id >= Choice && id < Choice + 1000)
		{
			int i = id - Choice;
			switch (hud.menu)
			{
				case District:
					load(i + 1);
					break;
				case Landmark:
					open(places[destinations[i]].first);
					break;
				case Tileset:
					ground->load(i, size);
					break;
				case Layout:
					ground->show(i, size);
					break;
				case Altitude:
					flight->actors[carrier].altitude = (i + 1) * 3;
					follow(true);
					break;
				case Stance:
					flight->actors[carrier].mode = i;
					follow(true);
					break;
			}
			hud.menu = 0;
			return;
		}
		if (id >= Floor && id < Floor + 1000)
		{
			ground->camera.level = id - Floor;
			return;
		}
		switch (id)
		{
			case District:
			case Landmark:
			case Tileset:
			case Layout:
			case Altitude:
			case Stance:
				hud.menu = id;
				break;
			case Pan:
			case Orbit:
				turn = id == Orbit;
				break;
			case Upscale:
			case Filled:
			case Mesh:
			case Sprites:
			case Compare:
				mode(id);
				break;
			default:
				key(id);
				if (flight && keys.count(id))
					hud.held = id;
				break;
		}
	}
	void press(const SDL_MouseButtonEvent &mouse)
	{
		SDL_Point p{mouse.x, mouse.y};
		navigating = !flight && !ground && SDL_PointInRect(&p, &hud.map);
		if (navigating)
			return navigate(p.x, p.y);
		if (flight)
			return;
		if (ground)
		{
			ground->sliding = ground->comparing() && mouse.button == SDL_BUTTON_LEFT &&
			                  std::abs(mouse.x - ground->split * size.x) < 12;
		}
		else if (mouse.button == SDL_BUTTON_LEFT && mouse.clicks == 2)
		{
			Vec2<double> cursor{mouse.x - size.x * .5, mouse.y - size.y * .5};
			fit = false;
			camera.center = camera.plane(cursor, city->data.mesh.pickHeight(camera, cursor, style));
			camera.zoom(2.5, {0, 0}, camera.center.z);
		}
	}

	void drag(const SDL_MouseMotionEvent &mouse)
	{
		if (navigating)
			return navigate(mouse.x, mouse.y);
		bool alternate = mouse.state != SDL_BUTTON_LMASK || (SDL_GetModState() & KMOD_SHIFT);
		if (flight)
		{
			if (model >= 0)
			{
				yaw += mouse.xrel * .6;
				pitch = std::clamp(pitch + mouse.yrel * .5, -90., 90.);
			}
			else
			{
				follow(false);
				flight->angle += mouse.xrel * .005;
				flight->tilt = std::clamp(flight->tilt + mouse.yrel * .004, -1.2, 1.45);
			}
			return;
		}
		if (ground)
		{
			auto &c = ground->camera;
			if (ground->sliding && ground->comparing())
				c.spriteFraction = ground->split = std::clamp(double(mouse.x) / size.x, .08, .92);
			else if (alternate || c.spriteFraction)
				c.pan += Vec2<double>{mouse.xrel, mouse.yrel};
			else
				ground->orbit(mouse.xrel * .008,
				              std::clamp(c.pitch + mouse.yrel * .006, .05, pi / 2));
		}
		else if (!locked() && alternate != turn)
			camera.orbit(mouse.xrel * .36, mouse.yrel * .27);
		else
		{
			fit = false;
			camera.pan({mouse.xrel, mouse.yrel});
		}
	}

	SDL_Rect viewport() const
	{
		return ground ? Ground::viewport(size) : SDL_Rect{0, 0, size.x, size.y};
	}
	Vec2<double> cursorOffset(Vec2<double> p) const
	{
		auto r = viewport();
		return p - Vec2<double>{r.w * .5, r.y + r.h * .5};
	}
	void zoom(double factor, Vec2<double> cursor)
	{
		if (flight)
		{
			if (model >= 0)
				magnification = std::clamp(magnification * factor, .5, 3.);
			return;
		}
		if (ground)
		{
			auto &c = ground->camera;
			auto target = std::clamp(c.zoom * factor, ground->fitZoom * .4, 10.);
			c.pan = cursor + (c.pan - cursor) * (target / c.zoom);
			c.zoom = target;
			return;
		}
		fit = false;
		camera.zoom(factor, cursor, city->data.mesh.pickHeight(camera, cursor, style),
		            camera.fitScale(size) * .8);
	}

	void cityPanel();
	void groundPanel();
	void flightPanel();
	Shot shot()
	{
		if (fit)
			camera.scale = camera.fitScale(size);
		Shot result{size, city, camera, style, lighting, dusk, {}, {}, {}};
		if (!ground && !flight)
			result.picture = picture;
		if (ground)
		{
			result.size.y = viewport().h;
			result.layer = ground->layer;
			result.ground = ground->camera;
#ifdef GROUND_FX
			ground->playback.tick();
			result.playback = ground->playback;
#endif
		}
		if (flight)
		{
			auto now = SDL_GetTicks(), elapsed = now - last;
			last = now;
			if (!flight->paused && model < 0 && elapsed && elapsed < 1000)
			{
				frameTime += elapsed;
				if (++frames == 8 || (frames >= 3 && frameTime > 350))
				{
					double ms = double(frameTime) / frames;
					if (ms > 38)
						quality = std::max(.5, quality * (ms > 120 ? .5 : ms > 70 ? .7 : .88));
					else if (ms < 24)
						quality = std::min(1., quality + .08);
					frames = frameTime = 0;
				}
			}
			auto axis = [&](int a, int b) { return int(keys.count(a)) - int(keys.count(b)); };
			if (model < 0)
				flight->advance(live() ? std::min(.5, elapsed / 1000.) : 0, axis(SDLK_w, SDLK_s),
				                axis(SDLK_d, SDLK_a), axis(SDLK_e, SDLK_q));
			auto &v = result.flight.emplace(flight->view(size));
			v.quality = quality;
			v.moving = live();
			v.compact = !flight->paused && quality < .8;
			if (model >= 0)
			{
				// Match the fleet bar and fittings line boxes in explore.template.
				double bar = size.x <= 700 ? 48 : 46;
				double top = (size.y <= 490 ? 6 : 12) + bar;
				double bottom = size.y - bar - (size.y <= 490 ? 29.1875 : 71.359375);
				v.hangar(model, yaw, pitch, portraits[model].radius, magnification, top, bottom,
				         std::min(1., sqrt(3600000. / size.x / size.y)));
			}
			result.camera = v.camera;
			if (locked() || style == Style::Mesh)
				result.style = Style::Filled;
		}
		return result;
	}
};

Frame Shot::render(Pass pass) const
{
	auto start = SDL_GetTicks();
	bool draft = pass != Pass::Full;
	// Only shrink the drawing buffer. Picking, zoom and fit always use window pixels.
	double budget = pass == Pass::Motion ? 102400 : flight && flight->moving ? 860000 : 3600000;
	double density = std::min(1., sqrt(budget / size.x / size.y));
	if (flight && flight->moving)
		density *= flight->quality;
	Vec2<int> frame{std::max(1, int(round(size.x * density))),
	                std::max(1, int(round(size.y * density)))};
	std::vector<Colour> pixels(frame.x * frame.y), sprites;
	if (picture != Picture::Hidden)
	{
		sprites.resize(pixels.size());
		BakedCity::drawSprites(city->sprites, camera, size, frame, dusk, sprites.data());
		for (int y = 0; y < frame.y; y++)
			for (int x = 0; x < frame.x; x++)
			{
				auto &p = sprites[y * frame.x + x];
				if (!p.a)
					p = CityMesh::background(frame, x, y);
			}
		if (picture == Picture::Sprites)
			return {frame, std::move(sprites), SDL_GetTicks() - start, {}};
	}
	if (layer)
	{
		auto c = ground;
		c.lit = c.spriteFraction < 1;
		bool animate = !draft && (layer->map.visibleEffect(c, size, true) ||
		                          layer->map.visibleEffect(c, size, false));
		if (animate)
			c.milliseconds = start;
#ifdef GROUND_FX
		GroundFx fx;
		if (!draft && playback.scene)
		{
			fx = GroundFx::sample(*playback.scene, playback.time, c);
			c.pan += fx.shake;
			c.milliseconds = playback.time * 1000;
			c.effects = &fx;
			animate = playback.playing;
		}
#endif
		layer->draw(c, frame, density, pixels, draft);
		return {frame, std::move(pixels), SDL_GetTicks() - start, {}, animate};
	}
	else
	{
		auto view = camera;
		if (!flight)
			view.scale *= density;
		auto &mesh = city->data.mesh;
		if (draft)
		{
			mesh.render(view, frame, {}, pixels.data(), {style, lighting, dusk, true});
			return {frame, std::move(pixels), SDL_GetTicks() - start, std::move(sprites)};
		}
		if (!city->full.render(mesh, view, frame, {}, pixels.data(),
		                       {style, lighting, dusk, flight ? &*flight : nullptr}))
			throw std::runtime_error("GLES3 city preview failed");
		double horizon = round(size.y * .5 - camera.scale * tan(camera.pitch * pi / 180));
		for (int y = 0; y < frame.y; y++)
			for (int x = 0; x < frame.x; x++)
			{
				auto &p = pixels[y * frame.x + x];
				if (p.a)
					continue;
				if (!flight)
				{
					p = CityMesh::background(frame, x, y);
					continue;
				}
				double u = (x + .5) / density - size.x * .5, v = (y + .5) / density - size.y * .5;
				Vec3<double> rgb;
				if (flight->model >= 0)
				{
					double t = std::min(1., hypot(u / size.x, v / size.y) * sqrt(2.) / .75);
					rgb = Vec3<double>{33, 81, 109} - Vec3<double>{21, 49, 56} * t;
					if (int(floor(u)) % 32 == -16 || int(floor(u)) % 32 == 16 ||
					    std::abs(int(floor(v)) % 32) == 16)
						rgb += (Vec3<double>{143, 216, 255} - rgb) * (12. / 255);
				}
				else
				{
					double t =
					    std::clamp((horizon - (y + .5) / density) / (.65 * camera.scale), 0., 1.);
					rgb = dusk ? Vec3<double>{252, 168, 125} + Vec3<double>{-200, -127, -38} * t
					           : Vec3<double>{196, 227, 245} + Vec3<double>{-156, -109, -67} * t;
				}
				p = {uint8_t(round(rgb.x)), uint8_t(round(rgb.y)), uint8_t(round(rgb.z))};
			}
	}
	return {frame, std::move(pixels), SDL_GetTicks() - start, std::move(sprites)};
}

void Preview::cityPanel()
{
	int w = size.x, h = size.y;
	if (picture == Picture::Compare)
	{
		int mid = round(split * w);
		hud.box(mid - 1, 0, 2, h, CityHUD::white, 0);
		if (mid >= 78)
		{
			hud.box(mid - 72, h / 2 - 53, 64, 24);
			hud.label(mid - 72, h / 2 - 41, 64, "Sprites", CityHUD::white, 12);
		}
		if (w - mid >= 50)
		{
			hud.box(mid + 8, h / 2 - 53, 38, 24);
			hud.label(mid + 8, h / 2 - 41, 38, "3D", CityHUD::white, 12);
		}
		hud.box(mid - 20, h / 2 - 20, 40, 40, sliderFocus ? CityHUD::gold : CityHUD::white, 20);
		hud.label(mid - 20, h / 2, 40, "‹ ›", CityHUD::ink, 20);
	}
	if (spriteError)
	{
		hud.box(w / 2 - 194, h / 2 - 20, 388, 40);
		hud.label(w / 2 - 194, h / 2, 388, "Could not load sprites. Select the mode to retry.");
	}
	static const std::vector<std::string> districts = {"Novice", "Easy", "Medium", "Hard",
	                                                   "Superhuman"};
	hud.box(18, 18, 516, 46);
	for (int i = 0; i < 3; i++)
	{
		int height = i == 1 ? 22 : 12;
		hud.box(31 + i * 8, 51 - height, 6, height, CityHUD::ice, 1);
	}
	hud.label(59, 41, 119, "Mega-Primus", CityHUD::white, 17);
	hud.select(186, 23, 114, districts[number - 1], District);
	hud.select(305, 23, 134, "Jump to…", Landmark);
	hud.button(444, 23, 84, "Full city", SDLK_HOME, fit);
	int extra = city->spritePath.empty() ? 0 : 166;
	int y = w >= 959 + extra ? 23 : 76, x = w - extra;
	bool lit = style != Style::Mesh && picture != Picture::Sprites;
	hud.box(x - 408, y - 5, 390 + extra, 46);
	hud.button(x - 403, y, 86, "Lighting", lit ? SDLK_l : 0, lighting && lit);
	hud.button(x - 315, y, 64, "Dusk", SDLK_d, dusk);
	hud.button(x - 245, y, 86, "Upscaled", Upscale, !locked() && style == Style::Upscaled);
	hud.button(x - 157, y, 67, "Filled", Filled, style == Style::Filled);
	hud.button(x - 88, y, 65, "Mesh", Mesh, style == Style::Mesh);
	if (extra)
	{
		hud.button(x - 21, y, 76, "Sprites", Sprites, picture == Picture::Sprites);
		hud.button(x + 57, y, 86, "Compare", Compare, picture == Picture::Compare);
	}
	hud.minimap(city->data, camera, size);
	if (hasRoster && w >= 735)
	{
		hud.box(w - 476, h - 64, 88, 46);
		hud.button(w - 471, h - 59, 78, "Roster", SDLK_c);
	}
	hud.box(w - 380, h - 64, 306, 46);
	hud.button(w - 375, h - 59, 65, "Pan", Pan, !turn);
	hud.button(w - 308, h - 59, 70, "Orbit", locked() ? 0 : Orbit, turn);
	hud.button(w - 236, h - 59, 67, "Fly", SDLK_v);
	hud.button(w - 167, h - 59, 88, "Ground", SDLK_g);
	hud.box(w - 66, h - 216, 48, 198);
	hud.button(w - 61, h - 211, 38, "", locked() ? 0 : SDLK_r);
	cairo_save(hud.cr);
	cairo_translate(hud.cr, w - 42, h - 193);
	cairo_rotate(hud.cr, (45 - camera.yaw) * pi / 180);
	cairo_move_to(hud.cr, 0, -11);
	cairo_line_to(hud.cr, 8, 9);
	cairo_line_to(hud.cr, 0, 5);
	cairo_line_to(hud.cr, -8, 9);
	cairo_close_path(hud.cr);
	hud.color(CityHUD::ice);
	cairo_stroke(hud.cr);
	cairo_restore(hud.cr);
	hud.button(w - 61, h - 173, 38, "↶", locked() ? 0 : SDLK_LEFTBRACKET);
	hud.button(w - 61, h - 135, 38, "↷", locked() ? 0 : SDLK_RIGHTBRACKET);
	hud.button(w - 61, h - 97, 38, "+", SDLK_EQUALS);
	hud.button(w - 61, h - 59, 38, "−", SDLK_MINUS);
	if (w > 1320)
	{
		hud.box(w / 2 - 226, h - 58, 452, 36);
		hud.label(
		    w / 2 - 226, h - 40, 452,
		    locked() ? "Drag to pan     Scroll to zoom     Double-click to focus"
		    : turn
		        ? "Drag to orbit     Right-drag to pan     Scroll to zoom     Double-click to focus"
		        : "Drag to pan     Right-drag to orbit     Scroll to zoom     Double-click to "
		          "focus",
		    CityHUD::white, 12);
	}
	if (hud.menu == District)
		hud.choices(186, 74, 136, w, h, districts, number - 1);
	if (hud.menu == Landmark)
	{
		std::vector<std::string> names;
		for (int i : destinations)
			names.push_back(places[i].second);
		hud.choices(305, 74, 166, w, h, names);
	}
}

void Preview::groundPanel()
{
	int w = size.x, h = size.y;
	auto &g = *ground;
	auto &c = g.camera;
	auto &map = g.layer->map;
	bool locked = c.spriteFraction > 0;
	auto canvas = viewport();
	int bottom = canvas.y + canvas.h, middle = canvas.y + canvas.h / 2;
	if (bottom < h)
	{
		int y = (bottom + h) / 2;
		hud.label(w <= 770 ? 0 : 14, y, w <= 770 ? w : 320,
		          locked ? "Drag to pan · Scroll to zoom"
		                 : "Drag to rotate · Shift + drag to pan · Scroll to zoom",
		          0xa0b5c8, 12);
		if (w > 770)
			hud.label(w - 350, y, 350, g.sets[g.selected].source, CityHUD::ice, 12);
	}
	bool narrow = canvas.y == 113;
	int row = narrow ? 64 : (canvas.y - 36) / 2;
	int left = w < 1010 ? 8 : 24, span = w < 1010 ? (w - 392) / 2 : 210;
	if (narrow)
		span = (w - 196) / 2;
	hud.button(left, row, 90, "‹   City", SDLK_ESCAPE);
	hud.button(left + 90, 14, 32, "‹", SDLK_LEFT);
	hud.select(left + 122, 14, span, g.sets[g.selected].choice(), Tileset);
	hud.button(left + 122 + span, 14, 32, "›", SDLK_RIGHT);
	hud.select(left + 156 + span, 14, span, map.titles[g.layout], Layout);
	int bw = w < 1010 ? 51 : 78;
	if (hasRoster && (narrow || w >= 1040))
		hud.button(w - left - 4 * bw - 85, row, 80, "Roster", SDLK_c);
	const char *modes[] = {"3D", "Mesh", "Sprites", "Compare"};
	for (int i = 0; i < (map.sprites.empty() ? 2 : 4); i++)
		hud.button(w - left - (4 - i) * bw, row, bw - 2, modes[i], SDLK_1 + i,
		           i == (locked ? (g.comparing() ? 3 : 2) : int(c.mesh)));
	auto s = map.size;
	std::string dims =
	    std::to_string(s.x) + " × " + std::to_string(s.y) + " × " + std::to_string(s.z) + " tiles";
	hud.box(18, canvas.y + 12, 236, 56);
	hud.label(18, canvas.y + 29, 236, g.sets[g.selected].title, CityHUD::white, 19);
	hud.label(18, canvas.y + 52, 236, map.label + " · " + dims, CityHUD::ice, 12);
#ifdef GROUND_FX
	auto &play = g.playback;
	int bar = canvas.y + 82, length = std::min(178, w - 506);
	hud.box(18, bar, 394 + length, 44);
	hud.button(23, bar + 4, 72,
	           play.playing                            ? "Pause"
	           : play.time > 0 && play.time < play.end ? "Resume"
	                                                   : "Fire",
	           SDLK_f, play.playing);
	hud.button(95, bar + 4, 64, "Replay", play.end ? SDLK_b : 0);
	hud.button(159, bar + 4, 60, "Reset", play.end ? SDLK_HOME : 0);
	play.slider = {230, bar + 4, length, 36};
	hud.box(230, bar + 19, length, 6, 0x415568, 3);
	if (play.end)
	{
		int pos = round(length * play.time / play.end);
		if (pos >= 6)
			hud.box(230, bar + 19, pos, 6, CityHUD::gold, 3);
		hud.box(223 + pos, bar + 15, 14, 14, CityHUD::gold, 7);
	}
	std::ostringstream clock;
	clock << std::fixed << std::setprecision(1) << play.time << " s";
	hud.label(235 + length, bar + 22, 54, play.unavailable ? "No scene" : clock.str(), CityHUD::ice,
	          12);
	hud.button(290 + length, bar + 4, 26, "‹", SDLK_LEFTBRACKET);
	hud.label(316 + length, bar + 22, 64, "Seed " + std::to_string(play.seed), CityHUD::white, 12);
	hud.button(380 + length, bar + 4, 26, "›", SDLK_RIGHTBRACKET);
#endif
	int n = map.size.z, step = std::min(38, (canvas.h - 56) / (n + 2)),
	    top = middle - (n + 2) * step / 2 + 10;
	hud.box(w - 84, top - 27, 66, (n + 2) * step + 33);
	hud.label(w - 84, top - 13, 66, "Floor", CityHUD::ice, 12);
	for (int z = n; z > 0; z--)
	{
		bool used = std::any_of(map.batches.begin(), map.batches.end(),
		                        [&](const auto &b) { return b.floor == z - 1; });
		hud.button(w - 79, top + (n - z) * step, 56, std::to_string(z), used ? Floor + z : 0,
		           z == c.level, step - 2);
	}
	hud.button(w - 79, top + n * step, 56, "Solo", SDLK_i, c.solo, step - 2);
	hud.button(w - 79, top + (n + 1) * step, 56, "Walls", SDLK_w, c.walls, step - 2);
	int x = w / 2 - 176, y = bottom - (h <= 500 ? 45 : 59);
	hud.box(x - 5, y - 5, 362, 46);
	hud.button(x, y, 44, "↶", locked ? 0 : SDLK_q);
	hud.button(x + 44, y, 44, "↷", locked ? 0 : SDLK_e);
	hud.button(x + 88, y, 52, "Top", locked ? 0 : SDLK_t);
	hud.button(x + 140, y, 54, "Fit", SDLK_r);
	hud.button(x + 194, y, 44, "−", SDLK_MINUS);
	hud.label(x + 238, y + 18, 70, std::to_string(int(round(100 * c.zoom / g.fitZoom))) + "%");
	hud.button(x + 308, y, 44, "+", SDLK_PLUS);
	if (g.comparing())
	{
		int mid = round(g.split * w);
		int tags = mid < 332 ? bottom - 104 : canvas.y + 10;
		hud.box(mid - 70, tags, 60, 24);
		hud.label(mid - 70, tags + 12, 60, "Sprites", CityHUD::white, 12);
		hud.box(mid + 10, tags, 36, 24);
		hud.label(mid + 10, tags + 12, 36, "3D", CityHUD::white, 12);
		hud.box(mid - 18, middle - 18, 36, 36, CityHUD::white, 18);
		hud.label(mid - 18, middle, 36, "‹ ›", CityHUD::ink, 18);
	}
	if (hud.menu == Tileset)
	{
		std::vector<std::string> names;
		for (auto &set : g.sets)
			names.push_back(set.choice());
		hud.choices(left + 122, 64, 188, w, h, names, g.selected);
	}
	if (hud.menu == Layout)
		hud.choices(left + 156 + span, 64, 198, w, h, map.titles, g.layout);
}

void Preview::flightPanel()
{
	int w = size.x, h = size.y;
	const char *names[] = {"Hoverbike", "Valkyrie", "Hawk", "Scout"};
	if (model >= 0)
	{
		int x = w / 2 - 258, y = h <= 490 ? 11 : 17;
		hud.box(x - 5, y - 5, 384, 46);
		for (int i = 0; i < 4; i++)
			hud.button(x + 94 * i, y, 92, names[i], SDLK_1 + i, i == model);
		hud.box(x + 389, y - 5, 132, 46);
		hud.button(x + 394, y, 122, "Back to flight", SDLK_ESCAPE);
		y = h - (h <= 490 ? 47 : 88);
		x = w / 2 - 174;
		hud.label(8, y - 23, w - 16, portraits[model].equipment, 0xd3eff7, 14);
		hud.box(x - 5, y - 5, 358, 46);
		hud.button(x, y, 90, "3D view", SDLK_r);
		hud.button(x + 92, y, 62, "Top", SDLK_t);
		hud.button(x + 156, y, 100, "Underside", SDLK_b);
		hud.button(x + 258, y, 44, "−", SDLK_MINUS);
		hud.button(x + 304, y, 44, "+", SDLK_EQUALS);
		if (h > 490)
			hud.label(0, h - 25, w,
			          "Drag or use arrow keys to rotate   ·   Scroll to zoom   ·   Esc to return",
			          0xa4c5d7, 12);
		return;
	}
	auto &f = *flight;
	auto &r = f.actors[f.rider];
	hud.cockpit(cockpitSVG, size, carrier);
	hud.box(16, 14, 208, 46);
	for (int i = 0; i < 2; i++)
		hud.button(21 + i * 100, 19, 98, names[i], SDLK_1 + i, carrier == i);
	hud.box(w - 246, 14, 230, 46);
	hud.button(w - 241, 19, 78, "Follow", SDLK_f, f.following);
	hud.button(w - 161, 19, 78, f.paused ? "Resume" : "Pause", SDLK_p);
	hud.button(w - 81, 19, 60, "Exit", SDLK_ESCAPE);
	int x = w / 2 - 172, y = w <= 920 ? 71 : 19;
	if (w <= 920)
		x = w - 364;
	hud.box(x - 5, y - 4, 354, 44);
	hud.label(x, y + 18, 142, "Simulated battle", CityHUD::gold);
	hud.label(x + 142, y + 18, 110,
	          !f.following                        ? "Manual"
	          : std::string(r.action) == "Manual" ? "Resuming"
	                                              : r.action);
	hud.button(x + 252, y, 91, "Hangar", SDLK_h);
	static const std::vector<std::string> levels = {"3 · Low", "6 · Standard", "9 · High",
	                                                "12 · Highest"},
	                                      modes = {"Aggressive", "Standard", "Defensive",
	                                               "Evasive"};
	hud.box(16, 67, 248, 68);
	hud.label(22, 81, 116, "Flight level", CityHUD::ice, 11);
	hud.label(142, 81, 116, "Attack mode", CityHUD::ice, 11);
	hud.select(22, 93, 116, levels[r.altitude / 3 - 1], Altitude);
	hud.select(142, 93, 116, modes[r.mode], Stance);
	char gauges[64];
	int bearing = int(floor(f.angle * 180 / pi - 90 + .5)) % 360;
	snprintf(gauges, sizeof(gauges), "%s     %03d°     LVL %d", f.following ? "AUTO" : "FREE",
	         (bearing + 360) % 360, 1 + int(r.position.z / 16));
	hud.box(w / 2 - 116, h - 75, 232, 36);
	hud.label(w / 2 - 116, h - 57, 232, gauges, CityHUD::ice, 14);
	if (w > 920)
	{
		hud.box(w / 2 - 306, h - 34, 612, 30);
		hud.label(0, h - 19, w,
		          "Drag to steer   ·   W/S move   ·   A/D turn   ·   Q/E altitude   ·   F follow   "
		          "·   Esc exit",
		          CityHUD::white, 12);
	}
	if (w <= 920 || SDL_GetNumTouchDevices())
	{
		for (int i : {0, 1})
		{
			int a = i ? w - 90 : 18;
			hud.box(a, h - 140, 72, 96);
			hud.button(a + 4, h - 136, 64, i ? "Up" : "Go", i ? SDLK_e : SDLK_w, false, 44);
			hud.button(a + 4, h - 92, 64, i ? "Down" : "Back", i ? SDLK_q : SDLK_s, false, 44);
		}
	}
	if (hud.menu == Altitude)
		hud.choices(22, 143, 134, w, h, levels, r.altitude / 3 - 1);
	if (hud.menu == Stance)
		hud.choices(142, 143, 134, w, h, modes, r.mode);
}

void present(SDL_Window *window, Frame &result, Preview &app)
{
	auto surface = SDL_GetWindowSurface(window);
	if (!surface)
		throw std::runtime_error(SDL_GetError());
	auto frame = result.size;
	auto blit = [&](std::vector<Colour> &pixels)
	{
		std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> image(
		    SDL_CreateRGBSurfaceWithFormatFrom(pixels.data(), frame.x, frame.y, 32, frame.x * 4,
		                                       SDL_PIXELFORMAT_RGBA32),
		    SDL_FreeSurface);
		auto dst = app.viewport();
		if (!image || SDL_SetSurfaceBlendMode(image.get(), SDL_BLENDMODE_NONE) ||
		    SDL_BlitScaled(image.get(), nullptr, surface, &dst))
			throw std::runtime_error(SDL_GetError());
	};
	if (app.ground)
		SDL_FillRect(surface, nullptr, SDL_MapRGB(surface->format, 10, 18, 29));
	blit(result.pixels);
	if (!result.sprites.empty())
	{
		SDL_Rect left{0, 0, int(round(app.split * surface->w)), surface->h};
		SDL_SetClipRect(surface, &left);
		blit(result.sprites);
		SDL_SetClipRect(surface, nullptr);
	}
	app.hud.begin(surface);
	if (app.hud.visible)
	{
		if (app.ground)
			app.groundPanel();
		else if (app.flight)
			app.flightPanel();
		else
			app.cityPanel();
	}
	app.hud.finish();
	if (SDL_UpdateWindowSurface(window))
		throw std::runtime_error(SDL_GetError());
}
} // namespace

int main(int argc, char **argv)
try
{
#ifdef GROUND_FX
	if (argc == 3 &&
	    (std::string(argv[1]) == "--ground-timeline" || std::string(argv[1]) == "--ground-fx"))
	{
		int layout, level, width, height;
		uint32_t seed;
		GroundCamera view{};
		if (!(std::cin >> layout >> level >> seed >> width >> height >> view.yaw >> view.pitch >>
		      view.zoom >> view.pan.x >> view.pan.y >> view.solo >> view.walls >> view.spill) ||
		    width < 1 || height < 1 || width > 4096 || height > 4096)
			return EXIT_FAILURE;
		auto map = GroundMesh::decode(unpack(argv[2]), layout);
		loadArmour(map, argv[2]);
		view.lit = true;
		view.level = level;
		auto scene = GroundFx::stage(map, level, seed);
		GroundGL gpu(GroundGL::Quality::Touch);
		std::vector<Colour> pixels(width * height);
		double t;
		while (std::cin >> t >> view.level >> view.milliseconds)
		{
			auto fx = GroundFx::sample(*scene, t, view);
			if (std::string(argv[1]) == "--ground-timeline")
			{
				std::cout << GroundFx::duration(*scene) << ' ' << fx.sprites.size() / 11 << ' '
				          << fx.beams.size() / 12 << ' ' << fx.debrisCount << ' '
				          << fx.lights.size() / 4 << ' ' << fx.scorch.size() / 4;
				for (auto id : fx.removed)
					std::cout << ' ' << id;
				std::cout << '\n';
			}
			else
			{
				view.effects = &fx;
				if (!gpu.render(map, view, {width, height}, pixels.data()))
					return EXIT_FAILURE;
				std::cout.write(reinterpret_cast<const char *>(pixels.data()), pixels.size() * 4);
			}
		}
		return !std::cout;
	}
#endif
	if (argc == 4 && std::string(argv[1]) == "--ground-sheet")
	{
		Vec2<int> size{std::stoi(argv[2]), std::stoi(argv[3])};
		if (size.x < 1 || size.y < 1 || size.x > 4096 || size.y > 4096)
			return EXIT_FAILURE;
		auto map = GroundMesh::decode({std::istreambuf_iterator<char>(std::cin), {}}, 0);
		std::vector<Colour> pixels(size.x * size.y);
		GroundCamera camera{pi / 4, pi / 6, 1, {0, 0}, 1, false, true, false, 0};
		if (!GroundGL().render(map, camera, size, pixels.data()))
			return EXIT_FAILURE;
		std::cout.write(reinterpret_cast<const char *>(pixels.data()), pixels.size() * 4);
		return !std::cout;
	}
	if (argc == 2 && std::string(argv[1]) == "--fleet-sheet")
	{
		CityGL renderer;
		std::vector<Colour> pixels(128 * 128);
		int model, facing;
		double bank, pitch;
		while (std::cin >> model >> facing >> bank >> pitch)
		{
			if (!renderer.renderCraft(model, facing, bank, pitch, {128, 128}, pixels.data()))
				return EXIT_FAILURE;
			std::cout.write(reinterpret_cast<const char *>(pixels.data()), pixels.size() * 4);
		}
		return !std::cin.eof() || !std::cout;
	}
#ifdef CHARACTER_VIEWER
	if (argc == 3 && std::string(argv[1]) == "--character-frames")
		return characterFrames(argv[2]);
#endif
	if (argc < 2 || argc > 4)
		throw std::runtime_error(
		    "Usage: OpenApoc_Explorer SITE [1-5 [landmark|fly|all|ground/#set/layout/floor]]");
	Preview app;
	app.root = argv[1];
	app.number = argc >= 3 ? std::stoi(argv[2]) : 1;
	if (app.number < 1 || app.number > 5)
		throw std::runtime_error("Expected city 1 through 5");
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
	if (SDL_Init(SDL_INIT_VIDEO))
		throw std::runtime_error(SDL_GetError());
	std::atexit(SDL_Quit);
	SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
	std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
	    SDL_CreateWindow("Loading Mega-Primus", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
	                     app.size.x, app.size.y, SDL_WINDOW_RESIZABLE),
	    SDL_DestroyWindow);
	if (!window)
		throw std::runtime_error(SDL_GetError());
	SDL_SetWindowMinimumSize(window.get(), 640, 360);
#ifdef CHARACTER_VIEWER
	app.hasRoster = bool(std::ifstream(app.root + "/characters/catalog.json"));
	if (argc == 4 && std::string(argv[3]).rfind("characters/#", 0) == 0)
	{
		roster(window.get(), app.root + "/characters", std::string(argv[3]).substr(12));
		return 0;
	}
#endif
	app.load(app.number);
	if (argc == 4)
		app.open(argv[3]);
	Frame screen = app.shot().render(Shot::Pass::Full);
	app.slow = screen.duration > 80;
	auto displayed = app.sceneKey();
	auto refresh = [&]
	{
		if (displayed == app.sceneKey())
			present(window.get(), screen, app);
		else
		{
			app.hud.buttons.clear();
			app.hud.map = {};
		}
	};
	auto show = [&](Frame next)
	{
		screen = std::move(next);
		displayed = app.sceneKey();
		refresh();
	};
	refresh();
	SDL_SetWindowTitle(window.get(), app.title().c_str());
	// A single full-quality draw may be in flight. Never queue historical
	// poses, and never let a result from an older view replace a newer one.
	std::future<Frame> full, preview;
	unsigned revision = 0, submitted = 0, previewRevision = 0;
	SDL_Event event;
	bool pending = false, sharpen = false;
	Uint32 settle = SDL_GetTicks();
	std::map<SDL_FingerID, Vec2<double>> fingers;
	Vec2<double> tap{};
	Uint32 tapped = 0;
	auto &hud = app.hud;
	for (;;)
	{
		int pulse = screen.animate ? std::max(0, 33 - int(SDL_GetTicks() - settle)) : -1;
		int timeout = full.valid() || preview.valid() ? 4
		              : app.live() ? std::max(0, 16 - int(SDL_GetTicks() - app.last))
		              : pending    ? std::max(0, int(settle - SDL_GetTicks()))
		                           : pulse;
		bool dirty = false, moving = false;
		bool released = false, overlay = false;
		if (app.spriteError)
		{
			int delay = int(app.spriteError - SDL_GetTicks());
			if (delay <= 0)
			{
				app.spriteError = 0;
				refresh();
			}
			else if (timeout < 0 || delay < timeout)
				timeout = delay;
		}
		if (SDL_WaitEventTimeout(&event, timeout))
			do
			{
				if (event.type == SDL_QUIT)
					return 0;
				if (event.type == SDL_FINGERDOWN || event.type == SDL_FINGERMOTION ||
				    event.type == SDL_FINGERUP)
				{
					auto e = event.tfinger;
					Vec2<double> p{e.x * app.size.x, e.y * app.size.y};
					if (event.type == SDL_FINGERDOWN)
					{
						fingers[e.fingerId] = p;
						if (fingers.size() > 1)
						{
							tapped = 0;
							continue;
						}
						bool twice =
						    tapped && e.timestamp - tapped < 330 && glm::length(p - tap) < 20;
						tap = p;
						tapped = twice ? 0 : e.timestamp;
						event.button = {};
						event.type = SDL_MOUSEBUTTONDOWN;
						event.button.button = SDL_BUTTON_LEFT;
						event.button.x = p.x;
						event.button.y = p.y;
						event.button.clicks = twice ? 2 : 1;
					}
					else if (event.type == SDL_FINGERUP)
					{
						fingers.erase(e.fingerId);
						if (!fingers.empty())
							continue;
						event.type = SDL_MOUSEBUTTONUP;
					}
					else
					{
						auto prev = fingers[e.fingerId];
						fingers[e.fingerId] = p;
						if (fingers.size() == 2 && !app.flight)
						{
							auto other = fingers.begin()->first == e.fingerId
							                 ? fingers.rbegin()->second
							                 : fingers.begin()->second;
							app.zoom(glm::length(p - other) /
							             std::max(1., glm::length(prev - other)),
							         app.cursorOffset((other + prev) * .5));
							if (app.ground)
								app.ground->camera.pan += (p - prev) * .5;
							else
								app.camera.pan((p - prev) * .5);
							dirty = moving = true;
							continue;
						}
						event.motion = {};
						event.type = SDL_MOUSEMOTION;
						event.motion.state = SDL_BUTTON_LMASK;
						event.motion.x = p.x;
						event.motion.y = p.y;
						event.motion.xrel = int(p.x) - int(prev.x);
						event.motion.yrel = int(p.y) - int(prev.y);
					}
				}
				if (event.type == SDL_MOUSEBUTTONUP)
				{
					if (app.ground)
						app.ground->sliding = false;
					app.sliding = app.navigating = hud.captured = false;
					if (hud.held)
					{
						app.keys.erase(hud.held);
						hud.held = 0;
						dirty = true;
					}
					released = true;
					continue;
				}
#ifdef GROUND_FX
				if (app.ground && app.ground->playback.end && hud.visible && !hud.menu &&
				    event.type == SDL_MOUSEBUTTONDOWN)
				{
					SDL_Point p{event.button.x, event.button.y};
					if (SDL_PointInRect(&p, &app.ground->playback.slider))
					{
						app.ground->playback.seek(p.x);
						app.sliding = dirty = overlay = true;
						continue;
					}
				}
				if (app.ground && app.sliding && event.type == SDL_MOUSEMOTION &&
				    event.motion.state)
				{
					app.ground->playback.seek(event.motion.x);
					dirty = overlay = true;
					continue;
				}
#endif
				if (event.type == SDL_KEYUP)
				{
					released = true;
					if (app.keys.erase(event.key.keysym.sym))
						dirty = true;
					continue;
				}
				if (event.type == SDL_WINDOWEVENT &&
				    event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
				{
					app.keys.clear();
					fingers.clear();
					hud.held = 0;
					app.sliding = app.sliderFocus = hud.captured = app.navigating = false;
					if (app.ground)
						app.ground->sliding = false;
					released = true;
					dirty = true;
					continue;
				}
#ifdef CHARACTER_VIEWER
				if (app.hasRoster && !app.flight && !hud.menu &&
				    ((event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_c) ||
				     (event.type == SDL_MOUSEBUTTONDOWN &&
				      hud.hit(event.button.x, event.button.y) == SDLK_c)))
				{
					app.keys.clear();
					app.navigating = hud.captured = false;
					hud.hover = 0;
					if (roster(window.get(), app.root + "/characters", "xcom2"))
						return 0;
					SDL_GetWindowSize(window.get(), &app.size.x, &app.size.y);
					SDL_SetWindowTitle(window.get(), app.title().c_str());
					refresh();
					dirty = true;
					continue;
				}
#endif
				if (event.type == SDL_KEYDOWN)
				{
					auto k = event.key.keysym.sym;
					if (app.sliderFocus && !app.ground && !app.flight)
					{
						int step =
						    (k == SDLK_RIGHT || k == SDLK_UP) - (k == SDLK_LEFT || k == SDLK_DOWN);
						if (step || k == SDLK_HOME || k == SDLK_END)
						{
							app.split = std::clamp(k == SDLK_HOME  ? 0.
							                       : k == SDLK_END ? 1.
							                                       : app.split + step * .02,
							                       .08, .92);
							overlay = true;
							continue;
						}
					}
					if (hud.menu)
					{
						hud.menu = 0;
						refresh();
						if (k == SDLK_ESCAPE)
							continue;
					}
					if (k == SDLK_F1)
					{
						hud.visible = !hud.visible;
						refresh();
						continue;
					}
					if (!app.ground && !app.flight && k == SDLK_ESCAPE)
						return 0;
					if (event.key.repeat && app.flight && app.model < 0)
						continue;
					if (k == SDLK_LSHIFT || k == SDLK_RSHIFT)
						continue;
					moving = k == SDLK_EQUALS || k == SDLK_PLUS || k == SDLK_MINUS || k == SDLK_q ||
					         k == SDLK_e ||
					         (!app.ground && (k == SDLK_w || k == SDLK_s || k == SDLK_LEFT ||
					                          k == SDLK_RIGHT || k == SDLK_UP || k == SDLK_DOWN));
					app.key(k);
					if (!moving)
						refresh();
				}
				else if (event.type == SDL_MOUSEBUTTONDOWN)
				{
					int id = hud.hit(event.button.x, event.button.y);
					app.sliding = app.sliderFocus =
					    !app.ground && !app.flight && !id && !hud.menu &&
					    app.picture == Picture::Compare && event.button.button == SDL_BUTTON_LEFT &&
					    std::abs(event.button.x - app.split * app.size.x) <= 22;
					if (app.sliding)
					{
						overlay = true;
						continue;
					}
					if (id || hud.menu)
					{
						hud.captured = true;
						if (id)
							app.action(id);
						else
							hud.menu = 0;
						refresh();
						if (id && !hud.menu)
							dirty = true;
						continue;
					}
					app.press(event.button);
					if (!app.navigating && (app.ground || event.button.clicks != 2))
						continue;
				}
				else if (event.type == SDL_MOUSEMOTION && event.motion.state)
				{
					if (hud.captured)
						continue;
					if (app.sliding)
					{
						app.split = std::clamp(double(event.motion.x) / app.size.x, .08, .92);
						overlay = true;
						continue;
					}
					app.drag(event.motion);
					moving = !(app.ground && app.ground->sliding);
				}
				else if (event.type == SDL_MOUSEMOTION)
				{
					int id = hud.hit(event.motion.x, event.motion.y);
					if (id != hud.hover)
					{
						hud.hover = id;
						overlay = true;
					}
					continue;
				}
				else if (event.type == SDL_MOUSEWHEEL)
				{
					moving = true;
					Vec2<int> pos;
					SDL_GetMouseState(&pos.x, &pos.y);
					double limit = app.flight ? .4 : app.ground ? .3 : .65;
					app.zoom(exp(std::clamp(event.wheel.y * .2, -limit, limit)),
					         app.cursorOffset(pos));
				}
				else if (event.type != SDL_WINDOWEVENT ||
				         (event.window.event != SDL_WINDOWEVENT_SIZE_CHANGED &&
				          event.window.event != SDL_WINDOWEVENT_EXPOSED))
					continue;
				else if (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
				{
					SDL_GetWindowSize(window.get(), &app.size.x, &app.size.y);
					if (app.ground)
						app.ground->fit(app.size);
				}
				else
				{
					overlay = true;
					continue;
				}
				dirty = true;
			} while (SDL_PollEvent(&event));
		if (overlay)
			refresh();
		if (dirty)
		{
			bool switching = displayed != app.sceneKey();
			bool draft = !app.flight && (switching || (moving && (app.ground || app.slow)));
			// A fast renderer can present consecutive camera poses directly. Only
			// invalidate an earlier pose once superseded on screen or changing mode.
			if (!moving || draft || switching)
				revision++;
			pending = true;
			sharpen = draft && moving && app.slow;
			settle = SDL_GetTicks();
			if (draft)
			{
				show(app.shot().render(Shot::Pass::Motion));
				if (moving)
					settle = SDL_GetTicks() + 55;
			}
		}
		if (released)
			settle = SDL_GetTicks();
		// With software GLES, a prior view can still be in the driver when the
		// drag ends. Resolve the new pose at window resolution without waiting
		// for it. Never replace an already finished shaded frame.
		if (preview.valid() &&
		    preview.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
		{
			auto result = preview.get();
			if (previewRevision == revision && (pending || full.valid()))
				show(std::move(result));
		}
		if (sharpen && !preview.valid() && SDL_TICKS_PASSED(SDL_GetTicks(), settle))
		{
			sharpen = false;
			previewRevision = revision;
			preview = std::async(std::launch::async,
			                     [shot = app.shot()] { return shot.render(Shot::Pass::Preview); });
		}
		if (full.valid() && full.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
		{
			auto result = full.get();
			if (revision == submitted)
			{
				sharpen = false;
				if (!app.flight && !result.animate &&
				    (app.ground || app.picture != Picture::Sprites))
					app.slow = result.duration > 80;
				show(std::move(result));
				SDL_SetWindowTitle(window.get(), app.title().c_str());
			}
		}
		if (!full.valid() &&
		    ((pending && SDL_TICKS_PASSED(SDL_GetTicks(), settle)) ||
		     (!pending && screen.animate && SDL_TICKS_PASSED(SDL_GetTicks(), settle + 33)) ||
		     (app.live() && SDL_GetTicks() - app.last >= 16)))
		{
			pending = false;
			settle = SDL_GetTicks();
			submitted = revision;
			full = std::async(std::launch::async,
			                  [shot = app.shot()] { return shot.render(Shot::Pass::Full); });
		}
	}
	return 0;
}
catch (const std::exception &error)
{
	std::cerr << error.what() << '\n';
	return 1;
}

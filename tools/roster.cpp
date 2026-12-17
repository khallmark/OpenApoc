#include "character.h"
#include "cityhud.h"
#include <fstream>
#include <optional>
#include <tuple>

namespace OpenApoc
{
namespace
{
void blit(SDL_Surface *dst, Colour *pixels, int width, int height, SDL_Rect box,
          SDL_Rect *src = nullptr)
{
	std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> image(
	    SDL_CreateRGBSurfaceWithFormatFrom(pixels, width, height, 32, width * 4,
	                                       SDL_PIXELFORMAT_RGBA32),
	    SDL_FreeSurface);
	if (!image || SDL_BlitScaled(image.get(), src, dst, &box))
		throw std::runtime_error(SDL_GetError());
}
} // namespace

int roster(SDL_Window *window, const std::string &root, const std::string &key)
{
	Character model(root);
	CharacterView view;
	CityHUD hud;
	std::vector<std::string> keys, names, poses;
	std::vector<int> facingLengths;
	for (auto group : {"X-COM", "Alien", "City", "Civilian", "Faction"})
		for (auto &item : model.catalog)
			if (item.second.get<std::string>("group") == group)
			{
				keys.push_back(item.first);
				names.push_back(item.second.get<std::string>("name"));
			}
	int selected = std::find(keys.begin(), keys.end(), key) - keys.begin(), pose = 0;
	std::string surface;
	std::optional<CharacterImage> reference;
	bool playing = false, compare = true, drag = false, scrub = false, painted = false,
	     sculpt = false, rig = false;
	Uint32 last = 0;
	auto orient = [&]
	{
		view.yaw = model.portrait          ? model.portraitYaw
		           : model.ids.size() == 1 ? model.ids.front() * 45
		                                   : 45;
		view.pitch = model.portrait ? (rig ? 6 : 0) : 30;
	};
	auto reset = [&]
	{
		view.zoom = 1;
		orient();
	};
	auto load = [&](const std::string &mode)
	{
		surface = mode;
		model.load(keys.at(selected), poses.at(pose), surface);
		reference.emplace(model.reference);
		view.mode = 0;
	};
	auto setPose = [&](int i)
	{
		pose = i;
		playing = poses[i] == "Cycle";
		view.clock = 0;
		auto path = model.root + keys.at(selected);
		auto art = model.root + Character::artwork(keys[selected]);
		bool study = (playing || poses[i] == "Idle") && std::ifstream(art + "-fit.bin");
		rig = study && std::ifstream(model.root + "rigs/" + keys[selected] + ".json");
		painted = !study && (playing || poses[i] == "Idle") && std::ifstream(path + "-painted.bin");
		sculpt = painted && !playing && std::ifstream(art + "-plate.bin");
		bool wasPortrait = model.portrait;
		load(rig ? "Articulated" : sculpt ? "Sculpt" : painted ? "Painted" : "Neural");
		// Only the original sprite strip can have shorter directional cycles.
		facingLengths.assign(model.ids.size(), model.frames);
		if (playing)
		{
			auto &unit = model.catalog.get_child(keys.at(selected));
			if (auto lengths = unit.get_child_optional("clip.facingLengths"))
			{
				size_t column = 0;
				for (const auto &entry : *lengths)
				{
					int count = entry.second.get_value<int>();
					if (count < 1 || count > model.frames || column >= model.ids.size())
						throw std::runtime_error("Invalid character cycle length");
					facingLengths[column++] = count;
				}
			}
		}
		if (model.portrait)
			orient();
		else
		{
			if (wasPortrait || rig)
			{
				view.yaw = floor(view.yaw / 45 + .5) * 45;
				view.pitch = 30;
			}
			int facing = (int(floor(view.yaw / 45 + .5)) % 8 + 8) % 8;
			if (std::find(model.ids.begin(), model.ids.end(), facing) == model.ids.end())
			{
				view.yaw = model.ids.front() * 45;
				view.pitch = 30;
			}
		}
		last = SDL_GetTicks();
	};
	auto select = [&](int i)
	{
		selected = i;
		const auto &unit = model.catalog.get_child(keys.at(i));
		SDL_SetWindowTitle(window, ("Tactical roster · " + names[i]).c_str());
		std::string old = poses.empty() ? "Idle" : poses[pose];
		poses.clear();
		for (auto &p : unit.get_child("poses"))
			poses.push_back(p.first);
		if (unit.get<int>("clip.length", 0) > 0)
			poses.push_back("Cycle");
		auto item = std::find(poses.begin(), poses.end(), old);
		view.zoom = 1;
		setPose(item == poses.end() ? 0 : item - poses.begin());
	};
	select(selected);
	std::vector<Colour> pixels;
	enum
	{
		Roster = 501,
		Pose,
		Timeline,
		Direction = 600
	};
	SDL_Rect track{};
	auto frameKey = [&](int width, int height)
	{
		return std::make_tuple(width, height, selected, pose, surface, view.mode, view.clock,
		                       view.yaw, view.pitch, view.zoom);
	};
	auto displayed = frameKey(0, 0);
	for (;;)
	{
		auto now = SDL_GetTicks();
		if (playing)
			view.clock = fmod(view.clock + double(now - last) / model.duration, 1.);
		last = now;
		auto dst = SDL_GetWindowSurface(window);
		if (!dst)
			throw std::runtime_error(SDL_GetError());
		int w = dst->w, h = dst->h, half = compare ? w / 2 : w, top = 94, height = h - top - 88;
		auto current = frameKey(half, height);
		if (current != displayed)
		{
			pixels.resize(half * height);
			model.render(view, {half, height}, pixels.data());
			displayed = current;
		}
		SDL_FillRect(dst, nullptr, SDL_MapRGB(dst->format, 11, 22, 35));
		SDL_Rect panel{0, top, half, height};
		SDL_FillRect(dst, &panel, SDL_MapRGB(dst->format, 27, 45, 60));
		blit(dst, pixels.data(), half, height, panel);
		if (compare)
		{
			int count = facingLengths.at(model.nearest);
			SDL_Rect source{model.nearest * model.cell,
			                count ? int(round(view.clock * count)) % count * model.cell : 0,
			                model.cell, model.cell};
			double scale = view.zoom * .5 *
			               std::min(half / model.spriteExtent.x, height / model.spriteExtent.y);
			int d = round(model.cell * scale);
			SDL_Rect target{half + (half - d) / 2, top + (height - d) / 2, d, d};
			if (model.portrait)
			{
				source = {0, 0, reference->width, reference->height};
				double r = model.scale / 8;
				target = {int(half * 1.5 + (model.artOffset.x - 232) * r),
				          int(top + height * .5 + (model.artOffset.y - 232) * r), int(source.w * r),
				          int(source.h * r)};
			}
			SDL_Rect right{half, top, half, height};
			SDL_SetClipRect(dst, &right);
			blit(dst, reference->pixels.data(), reference->width, reference->height, target,
			     &source);
			SDL_SetClipRect(dst, nullptr);
		}
		hud.begin(dst);
		hud.label(12, 27, 140, "TACTICAL ROSTER", CityHUD::gold, 14);
		hud.select(158, 10, 174, names[selected], Roster);
		hud.select(340, 10, 102, poses[pose], Pose);
		hud.button(w - 186, 10, 104, "Compare", SDLK_c, compare);
		hud.button(w - 78, 10, 66, "Back", SDLK_ESCAPE);
		int x = 12;
		int id = SDLK_1;
		for (auto &s :
		     std::vector<std::string>{rig ? "Articulated" : "Sculpt", rig ? "Standing" : "Painted",
		                              "Neural", "Scale2x", "Clay", "Wire"})
		{
			int action = id++;
			if ((s == "Painted" && !painted) || (s == "Sculpt" && !sculpt) ||
			    (s == "Standing" && model.frames))
				continue;
			int width = s == "Articulated" ? 91 : 70;
			hud.button(x, 51, width, s, action,
			           view.mode ? action == SDLK_4 + view.mode : s == surface);
			x += width + 2;
		}
		hud.button(w - 161, 51, 40, "−", SDLK_MINUS);
		hud.button(w - 120, 51, 64, "Reset", SDLK_r);
		hud.button(w - 55, 51, 40, "+", SDLK_EQUALS);
		hud.label(0, top + 18, half,
		          surface + " · " + std::to_string(int(round(view.yaw))) + "° / " +
		              std::to_string(int(round(view.pitch))) + "°",
		          CityHUD::ice);
		if (compare)
			hud.label(half, top + 18, half,
			          model.portrait ? "UFOpaedia illustration" : "Original sprite", CityHUD::gold);
		int start = (w - 60 * int(model.ids.size())) / 2;
		for (int i = 0; i < int(model.ids.size()); i++)
			hud.button(start + i * 60, h - 82, 56, std::to_string(model.ids[i] * 45) + "°",
			           Direction + i, !model.portrait && i == model.nearest);
		if (poses.back() == "Cycle")
			hud.button(12, h - 42, 110,
			           playing        ? "Pause"
			           : model.frames ? "Resume"
			                          : "Play cycle",
			           SDLK_SPACE);
		if (model.frames)
		{
			track = {132, h - 27, w - 300, 6};
			hud.box(track.x, track.y, track.w, 6, 0x294860, 3);
			hud.box(track.x + round(track.w * view.clock) - 5, h - 33, 10, 18, CityHUD::ice, 4);
			hud.buttons.push_back({{track.x, h - 42, track.w, 36}, Timeline});
		}
		else
			hud.label(120, h - 24, w - 280,
			          "Drag to orbit   /   Scroll to zoom   /   Tab for next pose", 0x97aec3);
		hud.button(w - 145, h - 42, 65, "Prev", SDLK_LEFT);
		hud.button(w - 79, h - 42, 65, "Next", SDLK_RIGHT);
		if (hud.menu == Roster)
			hud.choices(158, 50, 165, w, h, names, selected);
		if (hud.menu == Pose)
			hud.choices(340, 50, 118, w, h, poses, pose);
		hud.finish();
		SDL_UpdateWindowSurface(window);
		SDL_Event e;
		if (!SDL_WaitEventTimeout(&e, playing ? std::max(0, 16 - int(SDL_GetTicks() - last)) : -1))
			continue;
		do
		{
			int action = 0;
			if (e.type == SDL_QUIT)
				return 1;
			if (e.type == SDL_KEYDOWN)
				action = e.key.keysym.sym;
			if (e.type == SDL_MOUSEBUTTONUP)
				drag = scrub = false;
			if (e.type == SDL_MOUSEBUTTONDOWN)
			{
				action = hud.hit(e.button.x, e.button.y);
				drag = !hud.menu && !action;
				scrub = action == Timeline;
			}
			if (e.type == SDL_MOUSEMOTION)
			{
				hud.hover = hud.hit(e.motion.x, e.motion.y);
				if (drag)
				{
					view.yaw -= e.motion.xrel * .65;
					view.pitch = std::clamp(view.pitch + e.motion.yrel * .45, -86., 86.);
				}
			}
			if (scrub && (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEMOTION))
			{
				playing = false;
				view.clock = std::clamp(
				    double((e.type == SDL_MOUSEBUTTONDOWN ? e.button.x : e.motion.x) - track.x) /
				        track.w,
				    0., 1.);
			}
			if (e.type == SDL_MOUSEWHEEL)
				view.zoom = std::clamp(view.zoom * exp(.1 * e.wheel.y), .4, 5.);
			if (hud.menu && (action || e.type == SDL_MOUSEBUTTONDOWN))
			{
				if (action >= 10000 && action < 10100)
				{
					if (hud.menu == Roster)
						select(action - 10000);
					else
						setPose(action - 10000);
				}
				hud.menu = 0;
				continue;
			}
			if (action == Roster || action == Pose)
				hud.menu = action;
			if (action == SDLK_ESCAPE)
				return 0;
			if (action == SDLK_LEFT || action == SDLK_RIGHT)
				select((selected + int(keys.size()) + (action == SDLK_RIGHT ? 1 : -1)) %
				       keys.size());
			if (action == SDLK_TAB)
				setPose((pose + 1) % poses.size());
			if (action == SDLK_SPACE && poses.back() == "Cycle")
			{
				if (!model.frames)
					setPose(poses.size() - 1);
				else
				{
					playing = !playing;
					last = SDL_GetTicks();
				}
			}
			if (action == SDLK_1 && (sculpt || rig))
			{
				load(rig ? "Articulated" : "Sculpt");
				reset();
			}
			if (action == SDLK_2 && (painted || (rig && !model.frames)))
			{
				load(rig ? "Standing" : "Painted");
				reset();
			}
			if (action == SDLK_3 || action == SDLK_4)
				load(action == SDLK_3 ? "Neural" : "Scale2x");
			if (action == SDLK_5 || action == SDLK_6)
				view.mode = action - SDLK_4;
			if (action == SDLK_c)
				compare = !compare;
			if (action == SDLK_r)
				reset();
			if (action == SDLK_MINUS || action == SDLK_EQUALS)
				view.zoom = std::clamp(view.zoom * (action == SDLK_MINUS ? 1 / 1.2 : 1.2), .4, 5.);
			if (action >= Direction && action < Direction + int(model.ids.size()))
			{
				if (model.portrait)
					load(rig ? "Standing" : "Painted");
				view.yaw = model.ids[action - Direction] * 45;
				view.pitch = 30;
			}
		} while (SDL_PollEvent(&e));
	}
}
} // namespace OpenApoc

#pragma once

#include "game/ui/tileview/citygl.h"
#include <SDL.h>
#include <algorithm>
#include <cairo.h>
#include <librsvg/rsvg.h>

namespace OpenApoc
{
// Draw controls at window resolution even while the scene is downsampled.
struct CityHUD
{
	static constexpr int ice = 0x94e3f1, gold = 0xffcd85, ink = 0x0a1828, white = 0xe1edf8;
	struct Button
	{
		SDL_Rect rect;
		int action;
	};
	std::vector<Button> buttons;
	int hover = 0, menu = 0, held = 0;
	bool visible = true, captured = false;
	SDL_Rect map{};
	std::vector<uint32_t> mini;
	std::unique_ptr<RsvgHandle, decltype(&g_object_unref)> svg{nullptr, g_object_unref};
	cairo_t *cr = nullptr;
	int hit(int x, int y) const
	{
		SDL_Point p{x, y};
		for (auto it = buttons.rbegin(); it != buttons.rend(); ++it)
			if (SDL_PointInRect(&p, &it->rect))
				return it->action;
		return 0;
	}
	void begin(SDL_Surface *surface)
	{
		buttons.clear();
		map = {};
		auto target = cairo_image_surface_create_for_data(static_cast<uint8_t *>(surface->pixels),
		                                                  CAIRO_FORMAT_RGB24, surface->w,
		                                                  surface->h, surface->pitch);
		cr = cairo_create(target);
		cairo_surface_destroy(target);
		cairo_select_font_face(cr, "Liberation Sans", CAIRO_FONT_SLANT_NORMAL,
		                       CAIRO_FONT_WEIGHT_BOLD);
	}
	void finish()
	{
		cairo_surface_flush(cairo_get_target(cr));
		cairo_destroy(cr);
		cr = nullptr;
	}
	void color(int rgb, double alpha = 1)
	{
		cairo_set_source_rgba(cr, (rgb >> 16) / 255., ((rgb >> 8) & 255) / 255., (rgb & 255) / 255.,
		                      alpha);
	}
	void box(int x, int y, int w, int h, int rgb = ink, int r = 8)
	{
		constexpr double a = City3D::pi / 2;
		cairo_new_sub_path(cr);
		cairo_arc(cr, x + w - r, y + r, r, -a, 0);
		cairo_arc(cr, x + w - r, y + h - r, r, 0, a);
		cairo_arc(cr, x + r, y + h - r, r, a, 2 * a);
		cairo_arc(cr, x + r, y + r, r, 2 * a, 3 * a);
		cairo_close_path(cr);
		color(rgb, rgb == ink ? .96 : 1);
		cairo_fill_preserve(cr);
		if (rgb == ink)
		{
			color(0x415568);
			cairo_set_line_width(cr, 1);
			cairo_stroke(cr);
		}
		else
			cairo_new_path(cr);
	}
	void label(int x, int y, int w, const std::string &s, int rgb = white, int font = 13)
	{
		cairo_save(cr);
		if (s == "↶" || s == "↷" || s.find("▾") != std::string::npos)
			cairo_select_font_face(cr, "DejaVu Sans", CAIRO_FONT_SLANT_NORMAL,
			                       CAIRO_FONT_WEIGHT_BOLD);
		cairo_set_font_size(cr, font);
		cairo_text_extents_t ext;
		cairo_text_extents(cr, s.c_str(), &ext);
		if (ext.width > w - 4)
		{
			cairo_set_font_size(cr, font * (w - 4) / ext.width);
			cairo_text_extents(cr, s.c_str(), &ext);
		}
		color(rgb);
		cairo_move_to(cr, round(x + (w - ext.width) / 2 - ext.x_bearing), round(y + font * .34));
		cairo_show_text(cr, s.c_str());
		cairo_restore(cr);
	}
	void button(int x, int y, int w, const std::string &s, int key, bool active = false, int h = 36)
	{
		if (key)
			buttons.push_back({{x, y, w, h}, key});
		if (active || (key && hover == key))
			box(x, y, w, h, active ? ice : 0x2a465d, 5);
		label(x, y + h / 2, w, s,
		      !key     ? 0x718298
		      : active ? 0x0d2535
		               : white,
		      s == "+" || s == "−" || s == "↶" || s == "↷" ? 21 : 13);
	}
	void select(int x, int y, int w, const std::string &title, int id)
	{
		box(x, y, w, 36, 0x1d354a, 5);
		button(x, y, w, title + "    ▾", id, menu == id);
	}
	void choices(int x, int y, int w, int width, int height, const std::vector<std::string> &items,
	             int selected = -1)
	{
		int rows = std::max(1, (height - y - 16) / 32), columns = (items.size() + rows - 1) / rows;
		w = std::min(w, (width - 32) / columns);
		x = std::min(x, width - 12 - w * columns);
		buttons.clear();
		box(x - 5, y - 5, w * columns + 10, std::min(rows, int(items.size())) * 32 + 10);
		for (int i = 0; i < int(items.size()); i++)
			button(x + i / rows * w, y + i % rows * 32, w - 2, items[i], 10000 + i, i == selected,
			       30);
	}
	void cockpit(const char *source, Vec2<int> size, bool carrier)
	{
		auto shade = cairo_pattern_create_linear(0, 0, 0, size.y);
		cairo_pattern_add_color_stop_rgba(shade, 0, 8. / 255, 20. / 255, 35. / 255, 80. / 255);
		cairo_pattern_add_color_stop_rgba(shade, .18, 0, 0, 0, 0);
		cairo_pattern_add_color_stop_rgba(shade, .75, 0, 0, 0, 0);
		cairo_pattern_add_color_stop_rgba(shade, 1, 6. / 255, 19. / 255, 38. / 255, .4);
		cairo_set_source(cr, shade);
		cairo_paint(cr);
		cairo_pattern_destroy(shade);
		if (!svg)
			svg.reset(rsvg_handle_new_from_data(reinterpret_cast<const guint8 *>(source),
			                                    strlen(source), nullptr));
		RsvgRectangle viewport{0, 0, double(size.x), double(size.y)};
		if (!svg ||
		    !rsvg_handle_render_layer(svg.get(), cr, carrier ? "#canopy" : "#handles", &viewport,
		                              nullptr) ||
		    !rsvg_handle_render_layer(svg.get(), cr, "#console", &viewport, nullptr))
			throw std::runtime_error("Cannot draw cockpit");
	}
	void minimap(const BakedCity &city, const CityCamera &camera, Vec2<int> size)
	{
		if (mini.empty())
		{
			mini.resize(400 * 400);
			for (int y = 0; y < 400; y++)
				for (int x = 0; x < 400; x++)
				{
					int z = city.mesh.scene.height[(y * 8 + 4) * 3200 + x * 8 + 4];
					mini[y * 400 + x] = z > 30 ? (std::min(255, 74 + z) << 16) |
					                                 (std::min(255, 102 + z) << 8) |
					                                 std::min(255, 116 + z)
					                    : z > 16                              ? 0x7ea5b1
					                    : city.outside[(y / 4) * 100 + x / 4] ? 0x1e313d
					                                                          : 0x2f5b60;
				}
		}
		int w = size.y <= 480 ? 94 : 152;
		map = {24, size.y - w - 48, w, w};
		box(18, map.y - 6, w + 12, w + 36);
		cairo_save(cr);
		cairo_translate(cr, map.x, map.y);
		cairo_scale(cr, w / 400., w / 400.);
		cairo_rectangle(cr, 0, 0, 400, 400);
		cairo_clip(cr);
		auto image = cairo_image_surface_create_for_data(reinterpret_cast<uint8_t *>(mini.data()),
		                                                 CAIRO_FORMAT_RGB24, 400, 400, 1600);
		cairo_set_source_surface(cr, image, 0, 0);
		cairo_paint(cr);
		cairo_surface_destroy(image);
		for (Vec2<int> d : {Vec2<int>{-1, -1}, {1, -1}, {1, 1}, {-1, 1}})
		{
			auto p = camera.plane(Vec2<double>(d * size) * .5, 16);
			cairo_line_to(cr, p.x / 8, p.y / 8);
		}
		cairo_close_path(cr);
		color(0x84d9ff, .19);
		cairo_fill_preserve(cr);
		color(0xffda8d);
		cairo_set_line_width(cr, 5);
		cairo_stroke(cr);
		cairo_arc(cr, camera.center.x / 8, camera.center.y / 8, 6, 0, 2 * City3D::pi);
		cairo_fill(cr);
		cairo_restore(cr);
		CityCamera fit;
		fit.fit(size);
		char text[64];
		snprintf(text, sizeof(text), "%02d, %02d", std::min(99, int(camera.center.x / 32)),
		         std::min(99, int(camera.center.y / 32)));
		label(24, size.y - 35, 46, text, white, 12);
		snprintf(text, sizeof(text), "%.1f×", camera.scale / fit.scale);
		label(24 + w - 46, size.y - 35, 46, text, ice, 12);
	}
};
} // namespace OpenApoc

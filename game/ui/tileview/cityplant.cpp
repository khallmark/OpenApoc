#include "game/ui/tileview/citymesh.h"
#include <algorithm>

namespace OpenApoc::City3D
{
void Builder::twinPlant(Model &m, const Rows &rows)
{
	// The connecting span repeats. Always use one section for the composite.
	int length = rows[0].size() / 3, reach = 41 + 16 * (length - 7);
	Rows padded;
	for (auto &row : rows)
	{
		auto &r = padded.emplace_back();
		for (int j : {0, 1, 2, 3, length - 3, length - 2, length - 1})
			r.insert(r.end(), {row[j * 3], row[j * 3 + 1], row[j * 3 + 2], 0, 0, 0, 0});
	}
	auto view = composite(padded, 7);
	// Retain intact roof paint. Behind a stack try the opposite wing, then
	// repeat a contiguous patch from the same material if both are obscured.
	auto sample = [&](int u, int v) -> uint8_t & { return pixel(view.x + u, view.y + v); };
	for (int v = 0; v < 76; v++)
		for (int u = 292; u < view.w; u++)
		{
			auto wing = [&](int dv, int min, int max, int patch)
			{
				int du = u - 370, front = sample(127 + du, 132 + dv),
				    back = sample(208 - du, 91 - dv);
				return front >= min && front <= max ? front
				       : back >= min && back <= max ? back
				                                    : patch;
			};
			sample(u, v) = wing(v - 30, 176, 181, sample(78 + u % 21, 118 + v % 6));
			sample(u, v + 76) = wing(v - 39, 21, 26, sample(145 + u % 24, 80 + v % 11));
			sample(u, v + 152) = sample(246 + u % 24, 122 + v % 12);
			sample(u, v + 228) = sample(217 + u % 18, 121 + v % 12);
		}
	// The two partly visible caps border a painted wall shadow and the pipe.
	// Use roof metal for their gutters instead: those occluders are real geometry.
	for (int top : {90, 124})
		for (int v = top; v < top + 17; v++)
			for (int u = 156; u < 180; u++)
			{
				auto &c = pixel(view.x + u, view.y + v);
				if ((c < 224 || c > 229) && (c < 21 || c > 27))
					c = sample(217 + u % 18, 121 + v % 12);
			}
	// At roof height the exposed fin's back corner projects to (202, 109).
	// The opposite banks meet the same two link walls and wing edges.
	constexpr int linkX = 2, halfWidth = 12, roofZ = 44;
	constexpr double nearEdge = 16.8, farEdge = 21;
	double lo = -8 - reach + farEdge, hi = -8 + reach - nearEdge;
	for (int s : {1, -1})
	{
		int origin = s * reach - 8;
		double inner = s > 0 ? -nearEdge : -farEdge;
		auto pt = [&](double x, double y, double z) { return Point{s * x, origin + s * y, z}; };
		auto roof = [&](double x, double y, double z)
		{ return view(127 + s * (x - y + origin), 176.5 + s * (x + y - origin) / 2 - z); };
		Paint red = [&](double x, double y, double)
		{ return view(370 + s * (x - y + origin), 30.5 + s * (x + y - origin) / 2); };
		Paint metal = [&](double x, double y, double)
		{ return view(370 + s * (x - y + origin), 115.5 + s * (x + y - origin) / 2); };
		auto wall = [&](double, double y, double z)
		{ return view(370 - s * (y - origin), 210 + s * (y - origin) / 2 - z); };
		auto end = [&](double x, double, double z)
		{ return view(340 + std::abs(x), 277 + std::abs(x) * .5 - z); };
		for (int side : {-1, 1})
		{
			auto at = [&](double x, double y, double z) { return pt(side * x, y, z); };
			m.quad(at(47, inner, 0), at(47, 22, 0), at(47, 22, roofZ), at(47, inner, roofZ), wall,
			       side > 0 ? 1 : 1.14);
			m.quad(at(0, inner, 0), at(47, inner, 0), at(47, inner, roofZ), at(0, inner, roofZ),
			       end);
			m.quad(at(0, 22, 0), at(47, 22, 0), at(47, 22, 44), at(0, 22, 44),
			       [&](double x, double, double z) { return view(350 + std::abs(x), 210 - z); });
			m.quad(at(0, inner, roofZ), at(47, inner, roofZ), at(47, 0, roofZ), at(0, 0, roofZ),
			       metal);
			m.quad(at(0, 0, 44), at(47, 0, 44), at(47, 22, 44), at(0, 22, 44), red);
			int strip[] = {86, 20, 87};
			for (int i = -10; i < -7; i++)
				m.quad(at(47.1, i, 0), at(47.1, i + 1, 0), at(47.1, i + 1, 44), at(47.1, i, 44),
				       strip[i + 10]);
			m.quad(at(47.1, 0, 26), at(47.1, 22, 26), at(47.1, 22, 44), at(47.1, 0, 44), 87);
			m.quad(
			    at(34, 22.1, 26), at(47, 22.1, 26), at(47, 22.1, 44), at(34, 22.1, 44),
			    [&](double x, double, double z) { return view(340 + x, 64 - z); }, .57);
			m.quad(at(36, 22.2, 42), at(47, 22.2, 42), at(47, 22.2, 44), at(36, 22.2, 44), 31);
			m.quad(at(36, 20, 44.1), at(47, 20, 44.1), at(47, 22, 44.1), at(36, 22, 44.1), 32);
			m.quad(at(39, 20, 44.2), at(44, 20, 44.2), at(44, 22, 44.2), at(39, 22, 44.2), 30);

			// Mirror the unobstructed bank below the rim so the wing's shadow in
			// the original sprite doesn't paint diagonal stripes down the steps.
			auto fin = [&](double x, double y, double z)
			{
				double depth = s * (origin - y) + inner, across = std::abs(x - linkX) - halfWidth;
				return view(202 + across - depth, 153 + (across + depth) / 2 - z);
			};
			auto cap = [&](double x, double y, double z)
			{
				// Keep filtered samples inside the cap at its two wall contacts.
				x += side * s * .2;
				y -= s * .2;
				if (side < 0)
					return fin(x, y, z);
				y += s * (41 - reach);
				return view(160 + x - y, 160 + (x + y) / 2 - z);
			};
			auto corner = [&](double x, double y, double z)
			{ return Point{linkX + side * s * (halfWidth + x), origin + s * (inner - y), z}; };
			// Fit the two silhouettes together: each outer tip has the same
			// projected depth (width + depth = 15.625) in the original view.
			constexpr double depths[] = {0, 3.25, 7.875, 12};
			for (int row = 0; row < 3; row++)
			{
				double y = depths[row], endY = depths[row + 1];
				double x = 15.625 - endY, nextX = row == 2 ? 0 : 15.625 - depths[row + 2];
				m.quad(corner(0, y, roofZ), corner(x, y, roofZ), corner(x, endY, roofZ),
				       corner(0, endY, roofZ), cap);
				for (bool alongX : {false, true})
				{
					auto a = [&](double z) { return corner(x, endY, z); };
					auto b = [&](double z)
					{ return alongX ? corner(nextX, endY, z) : corner(x, y, z); };
					double light = alongX ? (s > 0 ? .86 : 1) : (s * side > 0 ? .83 : .97);
					m.quad(a(0), b(0), b(3), a(3), 147, light);
					bool rim = side > 0 && s > 0 && !alongX;
					double top = rim ? roofZ - 1 : roofZ;
					// Only the exposed bank has a matching silhouette at the foot.
					bool exposed = side < 0 && s < 0;
					double base = exposed ? 14 : 3;
					if (exposed)
						m.quad(a(3), b(3), b(base), a(base), fin, light);
					// Each face owns four sprite columns. Keep both ends inside the
					// strip so a neighboring face cannot bleed past the step.
					auto panel = [&](double x, double y, double z)
					{
						auto uv = fin(x, y, z);
						if (exposed && z == base)
							return uv;
						double left = view.x + 206 - 8 * row + (alongX ? 0 : 4);
						uv.x = clamp(uv.x, left + .5, left + 3.5);
						uv.y = clamp(uv.y, view.y + 118.5, view.y + 154.5);
						if (row == 2 && alongX && z == base)
							uv.x = std::max(uv.x, left + 2.5);
						return uv;
					};
					m.quad(a(base), b(base), b(top), a(top), panel, light);
					if (rim)
						m.quad(a(top), b(top), b(roofZ), a(roofZ), cap, light);
				}
			}
		}
		// Invert the classic projection at the foot of the curved facade. Each knot
		// gives the composite column and the bottom and top edges of the glazing.
		struct Knot
		{
			double u, foot, head;
		};
		constexpr Knot bays[] = {
		    {71, 170.5, 148.5},    {64, 175, 153},        {59, 180, 158},
		    {58, 185, 163},        {60, 191, 169},        {63, 196.75, 176.5},
		    {65, 199.25, 169},     {67, 201.75, 167.33},  {68, 202.31, 166.5},
		    {75, 206.25, 169.03},  {77, 206.97, 169.75},  {84, 209.5, 176.56},
		    {86, 209.67, 178.5},   {90, 210, 187.75},     {98, 213.25, 191.5},
		    {114, 212.25, 190.45}, {117, 211.79, 190.25}, {127, 210.25, 188.29},
		    {131, 208.75, 187.5},  {133, 208, 186},       {139, 204.5, 182.5}};
		auto bay = [&](Knot k, double z)
		{ return pt(k.foot - 187.5 + (k.u - 105) / 2, k.foot - 165.5 - (k.u - 105) / 2, z); };
		Paint glass = roof;
		Paint rear = [&](double x, double y, double z)
		{ return view(clamp(127 + std::abs(x) - s * (y - origin), 99., 131.), 206 - .7 * z); };
		for (size_t i = 1; i < std::size(bays); i++)
		{
			auto a = bays[i - 1], b = bays[i];
			bool hidden = b.foot < 196, arch = a.u >= 63 && a.u < 90 && !hidden;
			bool pier = b.u == 63 || b.u == 98 || b.u == 139 || i == 1;
			auto l = bay(a, a.foot - a.head), r = bay(b, b.foot - b.head);
			m.quad(bay(a, 0), bay(b, 0), r, l, pier ? Paint(146) : hidden ? rear : glass);
			m.quad(l, r, bay(b, 44), bay(a, 44), arch ? 146 : 87);
			m.quad(pt(0, 22, 44), bay(a, 44), bay(b, 44), pt(0, 22, 44), arch ? metal : red);
		}
		m.frustum(0, origin + s * 32, 13, 44, 0, origin + s * 32, 13, 49, {146, 87, 146, 87}, 146);
		m.frustum(0, origin + s * 32, 12, 49, 0, origin + s * 32, 12, 56, {147, 86, 195, 87}, roof);
		// Elliptical mouths with a turned-in lip and recessed floor.
		double profile[][2] = {{44, 1.18}, {48, 1},   {55, .87}, {62, .87}, {68, .97},
		                       {70, 1},    {70, .88}, {65, .83}, {47, .75}};
		int skin[] = {87, 147, 244, 110, 244, 87, 86, 145, 85, 86, 87, 244, 87, 87, 146, 87};
		double stackY = (lo + hi) / 2 + s * reach;
		auto ring = [&](int j, double r, double z) {
			return Point{linkX + s * 11 * r * cos(j * pi / 16),
			             stackY + s * 17 * r * sin(j * pi / 16), z};
		};
		auto ledge = [&](int j, double r)
		{
			auto p = ring(j, r, 44.08);
			p.y = s > 0 ? std::max(hi, p.y) : std::min(lo, p.y);
			return p;
		};
		for (int i = 0; i < 32; i++)
		{
			m.quad(ledge(i, 1), ledge(i + 1, 1), ledge(i + 1, 1.34), ledge(i, 1.34), 146, .8);
			for (int j = 1; j < 9; j++)
			{
				auto [z, r] = profile[j - 1];
				auto [Z, R] = profile[j];
				int color = j == 6 ? 195 : j == 5 ? 145 : j == 7 ? 87 : j == 8 ? 244 : skin[i / 2];
				m.quad(ring(i, r, z), ring(i + 1, r, z), ring(i + 1, R, Z), ring(i, R, Z), color,
				       1 + .12 * sin((i + .5) * pi / 16));
			}
			m.quad({linkX, stackY, 47}, ring(i, .75, 47), ring(i + 1, .75, 47), {linkX, stackY, 47},
			       244);
		}
	}
	for (int s : {-1, 1})
	{
		double x = linkX + halfWidth * s;
		m.quad({x, lo, 0}, {x, hi, 0}, {x, hi, roofZ}, {x, lo, roofZ},
		       [&](double, double b, double z) { return view(370 - b, 210 - z); });
		m.quad(
		    {linkX, lo, roofZ}, {linkX, hi, roofZ}, {x, hi, roofZ}, {x, lo, roofZ},
		    [&](double a, double b, double) { return view(370 + a - b, 115.5 + (a + b) / 2); },
		    .85);
		for (int dx : {6, 10})
		{
			double a = linkX + dx * s, b = a + s * 1.5;
			m.quad({a, lo, 44.2}, {a, hi, 44.2}, {b, hi, 44.2}, {b, lo, 44.2}, 22);
		}
	}
	int colors[] = {244, 87, 86, 145, 85, 86, 87, 244};
	auto pipe = [](int i, double y)
	{ return Point{linkX + 5 * cos(i * pi / 8), y, 47 + 5 * sin(i * pi / 8)}; };
	for (int i = 0; i < 16; i++)
		m.quad(pipe(i, lo - 5.4), pipe(i, hi + 5.4), pipe(i + 1, hi + 5.4), pipe(i + 1, lo - 5.4),
		       colors[i % 8]);
}
} // namespace OpenApoc::City3D

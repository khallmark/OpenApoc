#pragma once

#include "library/rect.h"
#include "library/sp.h"
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace OpenApoc
{
class CityMesh;
namespace City3D
{
using Point = Vec3<double>;
using UV = Vec2<double>;
using Rows = std::vector<std::vector<int>>;
constexpr double pi = 3.141592653589793;
constexpr int atlasWidth = 4096, atlasHeight = 4096;
inline UV turn(double x, double y, int k)
{
	return std::array<UV, 4>{{{x, y}, {-y, x}, {-x, -y}, {y, -x}}}[k & 3];
}
inline Point rotate(double x, double y, double z, int k) { return {turn(x, y, k), z}; }
inline UV tileUV(int id, double u, double v)
{
	return {8 + id % 32 * 80 + u, 8 + id / 32 * 64 + v};
}
struct Sheet
{
	int x, y, w, h;
	UV operator()(double u, double v) const
	{
		return {x + clamp(u, 1., w - 2.), y + clamp(v, 1., h - 2.)};
	}
};
// Flat materials refer to palette indices. Projected materials are evaluated once at build time.
struct Paint
{
	int index = -1;
	std::function<UV(double, double, double)> project;
	Paint(int index) : index(index) {}
	template <typename F,
	          typename = std::enable_if_t<std::is_invocable_v<F, double, double, double>>>
	Paint(F f) : project(f)
	{
	}
};
using Sides = std::array<Paint, 4>;
struct Quad
{
	std::array<Point, 4> points;
	std::array<Vec2<float>, 4> uv;
	float light;
	int index;
	uint8_t receiver = 0;
};
struct Model
{
	std::vector<Quad> quads;
	bool receiveShadows = false;
	enum class Wall
	{
		None,
		Straight,
		Bent,
		Vent
	} wall = Wall::None;
	void quad(Point a, Point b, Point c, Point d, const Paint &paint, double light = 1);
	void frustum(double x, double y, double w, double z, double X, double Y, double W, double Z,
	             const Sides &sides, const Paint &cap = -1);
	void frustum(double x, double y, double w, double z, double X, double Y, double W, double Z,
	             const Paint &side, const Paint &cap = -1)
	{
		frustum(x, y, w, z, X, Y, W, Z, {side, side, side, side}, cap);
	}
};
// A picture that a GLB names but cannot hold, because the paint comes from the player's own data.
using Pictures = std::map<std::string, std::function<UV(double, double)>>;
// A shape from the City's GLB models, by its name there. See cmake/CityModels.cmake.
sp<Model> authored(const std::string &name, const Pictures &pictures = {});
bool hasAuthored(const std::string &name);
UV paint(int t, double x, double y, double z);
Paint elevation(int t, int k);
void extrusion(Model &m, double x, double X, const std::vector<UV> &profile,
               const std::vector<Paint> &skin, Paint end);
void capsule(Model &m, double l, double r, double radius, const std::vector<double> &profile,
             const std::vector<int> &colors, int top);
struct Instance
{
	sp<Model> model;
	Point center;
	int rotation;
	double radius;
	// In the Alien Dimension: 1 + the lowest level + 10 * the highest of the parts in its own
	// tile that it stands for, or zero when it spans several tiles.
	int levels = 0;
	Point world(Point p) const { return Vec3<float>(center + rotate(p.x, p.y, p.z, rotation)); }
	// List the cells that its surfaces pass through, in order.
	void visit(std::vector<int> &cells) const;
};
enum class Part : uint8_t
{
	Original,
	Module,
	Rebuilt
};
struct Scene
{
	std::vector<Instance> instances;
	std::vector<Part> parts;
	std::vector<uint8_t> atlas, height, shade, referenceShade;
	// Published scenes pack two RGB444 swatches per texel instead of palette indices.
	std::vector<uint32_t> swatches;
	std::vector<uint16_t> sun;
	std::vector<int> decks; // The paved cells of the Space Port's lot.
	double detailHeight(Point base, Point delta) const;
	void skyline(const CityMesh &mesh);
};

class Builder
{
	CityMesh &mesh;
	Scene &scene;
	int sheetX = 8, sheetY = 2180, rowHeight = 0;
	std::vector<int> footprints, group;
	std::map<int, std::pair<int, bool>> partners;
	void pairFacades();
	int domeCount = 0;
	void rotunda(Model &m, const Rows &rows);
	void district(Model &m, const Rows &rows, int type);
	void modules();
	void roads();
	Pictures paving; // Of the roads and hills
	void buildings();
	void vegetation();
	void transit();
	void scenery();
	void twinPlant(Model &shape, const Rows &rows);
	void building(Model &shape, const Rows &rows, int type);
	void architecture(Model &shape, const Rows &rows, int type);
	Sheet detail(int width, int height, const std::function<int(int, int)> &sample);
	void starport(Model &shape, const Rows &rows);
	void senate(Model &shape);
	void tower(Model &shape, const Rows &rows, int type);
	struct Material
	{
		Sheet panel{}, wall{};
		int width, height;
	};
	std::map<int, Material> materials, enamels;
	void clad(Model &model, bool enamel = false);
	// A level of a lot. The one under a Space Port's fins has its own paving and shafts.
	int apron(int p) const { return p / 10000 * 256 + footprints[p % 10000]; }
	std::set<int> aprons;
	Sheet sheet(int w, int h, int gap = 15);
	Sheet composite(const Rows &rows, int size = 1);
	Sheet stack(std::initializer_list<int> ids);
	uint8_t &pixel(int x, int y) { return scene.atlas[y * atlasWidth + x]; }
	int sprite(int t, int u, int v) const;
	int tile(int pos) const;
	bool occupied(int t, int i) const;
	Instance &place(sp<Model> shape, int p, int k = 0, int levels = 1, double radius = 24,
	                Part kind = Part::Module);

  public:
	explicit Builder(CityMesh &mesh);
	int opposite(int pos, int axis, int d, int along, int level) const;
};
} // namespace City3D
} // namespace OpenApoc

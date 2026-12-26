#include "game/ui/tileview/groundgl.h"
#include "game/ui/tileview/explorergl.h"
#include "game/ui/tileview/groundlighting.h"
#include "game/ui/tileview/live3d/levels.h"
#ifdef GROUND_FX
#include "game/ui/tileview/groundfx.h"
#endif
#include "groundshaders.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <tuple>

namespace OpenApoc
{
struct GroundGL::State : ExplorerGL
{
	GLuint composite = 0, scene = 0;
	int resolution = 1536, samples = 4;
	GLuint program = 0, caster = 0, shadow = 0, instances = 0, sprites = 0;
	GLuint flux = 0, backdrop = 0, saved = 0;
	std::tuple<int, int, double, double, double, double, double, int, bool, bool, int, bool>
	    savedView{};
	std::tuple<int, bool, bool> shadowKey{-1, false, false};

#ifdef GROUND_COMPOSITE
	struct Lift
	{
		size_t slot;
		int z, top;
		bool visible = false;
	};
	std::vector<Lift> lifts;
	Vec2<int> sceneSize{};
	GLuint targets[4]{}, sceneResolve = 0;
	GLuint skyFrame = 0, skyTexture = 0;
	bool skyReady = false;
	GLuint halo = 0, haloBuffer = 0, haloVAO = 0;
	int haloCount = 0;
	bool lightsReady = false;
	void relight(const GroundMesh &map, const std::vector<std::array<uint16_t, 4>> &cells)
	{
		GroundLighting grid(map, cells);
		auto volume = [](int unit, Vec3<int> size, const void *pixels, GLint filter)
		{
			glActiveTexture(GL_TEXTURE0 + unit);
			glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, size.x, size.y, size.z, 0, GL_RGBA,
			             GL_UNSIGNED_BYTE, pixels);
			for (auto key : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
				glTexParameteri(GL_TEXTURE_3D, key, filter);
			for (auto key : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
				glTexParameteri(GL_TEXTURE_3D, key, GL_CLAMP_TO_EDGE);
		};
		volume(10, map.size, grid.walls.data(), GL_NEAREST);
		if (grid.share)
			volume(13, map.size * 2, grid.light.data(), GL_LINEAR);
		glActiveTexture(GL_TEXTURE0);
		glUniform4f(glGetUniformLocation(program, "lampRoom"), map.size.x * 24, map.size.y * 24,
		            map.size.z * 20, grid.share);
		haloCount = grid.halos.size() / 7;
		glBindBuffer(GL_ARRAY_BUFFER, haloBuffer);
		glBufferData(GL_ARRAY_BUFFER, grid.halos.size() * sizeof(float), grid.halos.data(),
		             GL_DYNAMIC_DRAW);
		glBindBuffer(GL_ARRAY_BUFFER, instances);
		lightsReady = true;
	}
	static constexpr GLenum colors[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1,
	                                    GL_COLOR_ATTACHMENT2};
	// Named materials also write how each pixel shines, for the shots that light it later.
	bool named = false;
	int outputs() const { return named ? 3 : 2; }
	std::string rich(const char *source) const
	{
		std::string text = source, version = "#version 300 es";
		if (named)
			text.replace(text.find(version), version.size(), surfaceHeader);
		return text;
	}
	int profile = 0;

	GLuint rears = 0, glassFrame = 0, glassDepth[2]{};
	struct Pane
	{
		GroundMesh::Batch batch;
		const float *shell = nullptr;
		bool field = false, even = false;
		float tint[3]{};
	};
	std::vector<Pane> panes;
	std::vector<size_t> paneOrder;
	bool pairs = false;

	std::vector<uint16_t> finishes(const GroundMesh &map) const
	{
		int set = std::atoi(map.tileset.c_str());
		std::vector<int> windows;
		for (auto &row : paneIds)
			if (row[0] == set)
				windows.push_back(row[1]);
		return map.rearFinishes(windows);
	}

	void initGlass(const GroundMesh &map)
	{
		rears = upload(finishes(map));
		glEnableVertexAttribArray(4);
		glVertexAttribDivisor(4, 1);
		glVertexAttribPointer(4, 1, GL_UNSIGNED_SHORT, false, 0, nullptr);
		glGenFramebuffers(1, &glassFrame);
		glGenTextures(2, glassDepth);
		glUniform1i(glGetUniformLocation(program, "oddGlass"), 8);
		glUniform1i(glGetUniformLocation(program, "evenGlass"), 9);
		for (int i = 0; i < 2; i++)
		{
			glActiveTexture(GL_TEXTURE8 + i);
			glBindTexture(GL_TEXTURE_2D, glassDepth[i]);
			for (auto key : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
				glTexParameteri(GL_TEXTURE_2D, key, GL_NEAREST);
		}
		glActiveTexture(GL_TEXTURE0);
		glaze(map);
	}

	// What a pane's picture alone decides. Reading it takes far longer than placing the pane,
	// and a live map places all of them again after every hit.
	std::map<std::pair<int, bool>, Pane> looks;
	const Pane &pane(const GroundMesh &map, int set, int id, bool sheet)
	{
		auto [found, fresh] = looks.try_emplace({id, sheet});
		auto &p = found->second;
		if (!fresh)
			return p;
		for (auto &curve : curves)
			if (curve.set == set && curve.sprite == id)
				p.shell = curve.shape;
		// Full art alternates painted texels. Adjacent paint marks a frame,
		// which must retain its texture instead of using a uniform tint.
		int step = 2048 / map.atlasSize.x;
		auto pixel = [&](int x, int y)
		{
			size_t index =
			    ((id / 32 * 80 + y) / step) * map.atlasSize.x + (id % 32 * 64 + x) / step;
			return index < map.atlas.size() ? map.atlas[index] : Colour(0, 0, 0, 0);
		};
		int parity[2]{}, texels = 0, sum[3]{};
		for (int y = 0; y < 80; y += step)
			for (int x = 0; x < 64; x += step)
			{
				auto c = pixel(x, y);
				if (c.a > 127)
					++parity[(x + y) % 2];
				if (x < 8 || x >= 56 || y < 16)
					continue;
				if (c.a <= 127)
				{
					if (step > 1)
						sheet = false;
					continue;
				}
				if (step == 1 && (pixel(x + 1, y).a > 127 || pixel(x, y + 1).a > 127))
					sheet = false;
				++texels;
				sum[0] += c.r;
				sum[1] += c.g;
				sum[2] += c.b;
			}
		p.even = step == 1 && parity[0] > 9 * parity[1];
		if (sheet && texels)
			for (int i = 0; i < 3; ++i)
				p.tint[i] = std::round(257. * sum[i] / texels) / 65535.;
		return p;
	}

	void glaze(const GroundMesh &map)
	{
		panes.clear();
		paneOrder.clear();
		pairs = false;
		int set = std::atoi(map.tileset.c_str());
		std::map<std::tuple<int, std::string, std::array<float, 3>>, size_t> groups;
		std::vector<std::vector<size_t>> runs;
		for (auto &b : map.batches)
		{
			if (!b.glass || b.effect == "joined")
				continue;
			const int code = map.instances[b.offset / 8][3];
			Pane p = pane(map, set, code >> 3, b.effect != "membrane");
			p.batch = b;
			p.field = code & 4;
			pairs |= p.even;

			// Match expandPanes: windows blend at their group's first occurrence,
			// while each field keeps its own position. Opaque frames stay in batch order.
			size_t run = runs.size();
			if (!p.field)
			{
				std::array<float, 3> shape{};
				if (p.shell)
					std::copy_n(p.shell, 3, shape.begin());
				run = groups.emplace(std::make_tuple(b.floor, b.effect, shape), run).first->second;
			}
			if (run == runs.size())
				runs.emplace_back();
			runs[run].push_back(panes.size());
			panes.push_back(p);
		}
		for (auto &run : runs)
			paneOrder.insert(paneOrder.end(), run.begin(), run.end());
	}

	void placement(size_t offset)
	{
		glBindBuffer(GL_ARRAY_BUFFER, rears);
		glVertexAttribPointer(4, 1, GL_UNSIGNED_SHORT, false, 0,
		                      reinterpret_cast<void *>(offset / 4));
		glBindBuffer(GL_ARRAY_BUFFER, instances);
		glVertexAttribPointer(2, 4, GL_UNSIGNED_SHORT, false, 0, reinterpret_cast<void *>(offset));
	}

	enum class GlassPass
	{
		Frames,
		Depth,
		Under,
		Front
	};
	void drawPanes(GLuint pass, const GroundCamera &camera, GlassPass stage)
	{
		bool frames = stage == GlassPass::Frames;
		glUniform1i(glGetUniformLocation(pass, "frames"), frames);
		glUniform1i(glGetUniformLocation(pass, "under"), stage == GlassPass::Under);
		for (size_t i = 0; i < panes.size(); ++i)
		{
			auto &p = panes[frames ? i : paneOrder[i]];
			auto &b = p.batch;
			if (b.floor >= camera.level || (camera.solo && b.floor != camera.level - 1) ||
			    (frames && p.shell) || (p.field && !frames && stage != GlassPass::Front))
				continue;
			bool layered = !frames && !p.field;
			if (pass == program && !frames)
			{
				glUniform1i(glGetUniformLocation(pass, "layered"), layered);
				glBlendFuncSeparate(layered ? GL_ONE : GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
				                    GL_ONE_MINUS_SRC_ALPHA);
			}
			glUniform1i(glGetUniformLocation(pass, "decal"), !b.count);
			glUniform1i(glGetUniformLocation(pass, "metal"), b.effect == "bronze"     ? 1
			                                                 : b.effect == "gilt"     ? 2
			                                                 : b.effect == "membrane" ? 3
			                                                 : p.shell                ? 4
			                                                                          : 0);
			if (p.shell)
				glUniform3fv(glGetUniformLocation(pass, "shell"), 1, p.shell);
			placement(b.offset);
			glVertexAttrib1f(5, layered && p.even);
			if (layered)
				glVertexAttrib3fv(6, p.tint);
			else
				glVertexAttrib3f(6, 0, 0, 0);
			if (b.count)
				glDrawArraysInstanced(GL_TRIANGLES, b.start, b.count, b.copies);
			else
				glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, b.copies);
		}
		glVertexAttrib1f(5, 0);
		glVertexAttrib3f(6, 0, 0, 0);
		for (auto key : {"metal", "frames", "under", "layered"})
			glUniform1i(glGetUniformLocation(pass, key), 0);
	}

	void glassLayers(const GroundMesh &map, const GroundCamera &camera)
	{
		if (panes.empty())
			return;
		glUseProgram(caster);
		view(caster, map, camera);
		glUniform1i(glGetUniformLocation(caster, "casting"), 0);
		glUniform1i(glGetUniformLocation(caster, "glazing"), 1);
		glBindFramebuffer(GL_FRAMEBUFFER, glassFrame);
		GLenum none = GL_NONE;
		glDrawBuffers(1, &none);
		glDepthMask(true);
		for (int i = 0; i < 2; i++)
		{
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
			                       glassDepth[i], 0);
			glClear(GL_DEPTH_BUFFER_BIT);
			if (i && !pairs)
				continue;
			glUniform1i(glGetUniformLocation(caster, "layer"), i + 1);
			drawPanes(caster, camera, GlassPass::Depth);
		}
		glDepthMask(false);
		glBindFramebuffer(GL_FRAMEBUFFER, frame);
		glUniform1i(glGetUniformLocation(caster, "layer"), 0);
		glUniform1i(glGetUniformLocation(caster, "glazing"), 0);
		glUniform1i(glGetUniformLocation(caster, "casting"), 1);
		glUseProgram(program);
		if (pairs)
			drawPanes(program, camera, GlassPass::Under);
		drawPanes(program, camera, GlassPass::Front);
	}

	void trackLifts(const GroundMesh &map, const decltype(GroundMesh::instances) &cells)
	{
		lifts.clear();
		std::map<std::pair<int, int>, size_t> columns;
		for (const auto &b : map.batches)
		{
			if (b.effect != "lift" && b.effect != "shaft")
				continue;
			for (int n = 0; n < b.copies; n++)
			{
				size_t slot = b.offset / 8 + n;
				auto &p = cells[slot];
				if (p[2] != b.floor)
					continue;
				auto key = std::make_pair(p[0], p[1]);
				if (b.effect == "lift")
				{
					columns[key] = lifts.size();
					lifts.push_back({slot, b.floor, b.floor + 1});
				}
				else if (auto i = columns.find(key);
				         i != columns.end() && lifts[i->second].top == b.floor)
					++lifts[i->second].top;
			}
		}
	}

	// Match the viewer's Uint8ClampedArray relief and indirect light map.
	void materials(const GroundMesh &map)
	{
		int w = map.atlasSize.x, area = map.atlas.size();
		std::vector<uint8_t> luma(area);
		std::vector<Colour> pixels(area);
		for (int i = 0; i < area; ++i)
		{
			auto &p = map.atlas[i];
			luma[i] = (3 * p.r + 6 * p.g + p.b) / 10;
		}
		auto byte = [](double v) { return uint8_t(std::nearbyint(std::clamp(v, 0., 255.))); };
		for (int i = 0; i < area; ++i)
		{
			int v = luma[i], x = i % w;
			auto sample = [&](int j) { return j >= 0 && j < area && map.atlas[j].a ? luma[j] : v; };
			int l = x ? sample(i - 1) : v, r = x + 1 < w ? sample(i + 1) : v, u = sample(i - w),
			    d = sample(i + w);
			auto &p = map.atlas[i];
			bool glass = p.b - p.r > 48 && p.b > 88, leaf = p.g > p.r + 14 && p.g > p.b + 8;
			bool metal = !glass && (p.r > p.b + 42 || v > 175);
			double slope = glass ? .14 : leaf ? .8 : metal ? .38 : .55;
			double mean =
			    (4 * v + l + r + u + d + (x >= 4 ? sample(i - 4) : v) +
			     (x + 4 < w ? sample(i + 4) : v) + sample(i - 4 * w) + sample(i + 4 * w)) /
			    12.;
			double target = leaf ? 90 : metal ? 176 : glass ? 134 : 141;
			double gain = pow(target / (mean + 15), glass ? .22 : leaf ? .32 : metal ? .4 : .54);
			pixels[i] = {byte(128 + slope * (l - r)), byte(128 + slope * (u - d)),
			             byte(128 * std::clamp(gain, .72, 1.65)),
			             named ? map.materials[i] : uint8_t(0)};
		}
		GLuint texture;
		glGenTextures(1, &texture);
		glActiveTexture(GL_TEXTURE5);
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, map.atlasSize.y, 0, GL_RGBA, GL_UNSIGNED_BYTE,
		             pixels.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 3);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glGenerateMipmap(GL_TEXTURE_2D);
		glActiveTexture(GL_TEXTURE0);
	}

	// The scene's colour, normals, depth and, with named materials, its shine.
	static GLenum place(int i) { return i == 2 ? GL_DEPTH_ATTACHMENT : colors[i == 3 ? 2 : i]; }
	static int unit(int i) { return i == 3 ? 15 : 2 + i; }

	bool initScene(const GroundMesh &map)
	{
		composite = link(fullScreen, rich(compositeFragment).c_str());
		if (!composite)
			return false;
		glUseProgram(composite);
		glUniform1i(glGetUniformLocation(composite, "windows"), 7);
		glUniform1i(glGetUniformLocation(composite, "nearbyWalls"), 10);
		glUniform1i(glGetUniformLocation(composite, "traits"), 15);
		glUniform1i(glGetUniformLocation(composite, "steps"), resolution == 1024 ? 8 : 14);
		glGenFramebuffers(1, &scene);
		glBindFramebuffer(GL_FRAMEBUFFER, scene);
		if (samples)
		{
			glGenRenderbuffers(outputs() + 1, targets);
			for (int i = 0; i <= outputs(); ++i)
			{
				glBindRenderbuffer(GL_RENDERBUFFER, targets[i]);
				glFramebufferRenderbuffer(GL_FRAMEBUFFER, place(i), GL_RENDERBUFFER, targets[i]);
			}
			glDrawBuffers(outputs(), colors);
			glGenFramebuffers(1, &sceneResolve);
			glBindFramebuffer(GL_FRAMEBUFFER, sceneResolve);
		}
		glDrawBuffers(outputs(), colors);
		int i = 0;
		for (auto name : {"image", "normals", "sceneDepth", "traits"})
		{
			if (i > outputs())
				break;
			GLuint texture;
			glGenTextures(1, &texture);
			glActiveTexture(GL_TEXTURE0 + unit(i));
			glBindTexture(GL_TEXTURE_2D, texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glFramebufferTexture2D(GL_FRAMEBUFFER, place(i), GL_TEXTURE_2D, texture, 0);
			glUniform1i(glGetUniformLocation(composite, name), unit(i++));
		}
		trackLifts(map, map.instances);
		int n = std::atoi(map.tileset.c_str());
		profile = n == 37 ? 1 : n >= 39 && n <= 48 ? 2 : n >= 51 ? 3 : n == 11 || n == 28 ? 0 : 4;
		const auto &rig = groundRigs[profile];
		glUniform1i(glGetUniformLocation(composite, "profile"), profile);
		glUniform3fv(glGetUniformLocation(composite, "fogColor"), 1, rig.fog);
		glUniform3fv(glGetUniformLocation(composite, "skyColor"), 1, rig.skyColor);
		glUniform2fv(glGetUniformLocation(composite, "fog"), 1, rig.haze);
		glUseProgram(program);
		glUniform1i(glGetUniformLocation(program, "profile"), profile);
		glUniform3fv(glGetUniformLocation(program, "skyLight"), 1, rig.sky);
		glUniform3fv(glGetUniformLocation(program, "roomLight"), 1, rig.room);
		glUniform3fv(glGetUniformLocation(program, "keyLight"), 1, rig.key);
		glUniform1f(glGetUniformLocation(program, "night"), rig.night);
		glUniform1f(glGetUniformLocation(program, "glow"), 1);
		glUniform1i(glGetUniformLocation(program, "materials"), 5);
		glUniform1i(glGetUniformLocation(program, "skyDepth"), 6);
		glUniform1i(glGetUniformLocation(program, "nearbyWalls"), 10);
		glUniform1i(glGetUniformLocation(program, "lampLight"), 13);
		glUniform1i(glGetUniformLocation(program, "lampGlow"), 14);
		for (auto &row : carpets)
			if (row[0] == n)
				glUniform4iv(glGetUniformLocation(program, "carpet"), 1, row + 1);
		for (int unit : {10, 13, 14})
		{
			GLuint texture;
			glGenTextures(1, &texture);
			glActiveTexture(GL_TEXTURE0 + unit);
			glBindTexture(unit == 14 ? GL_TEXTURE_2D : GL_TEXTURE_3D, texture);
		}
		std::array<GroundLighting::Texel, 4096> glow{};
		for (auto &type : lampTypes)
			if (type.set == n)
				std::copy_n(type.glow, 4, glow[type.sprite].begin());
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, glow.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glActiveTexture(GL_TEXTURE0);
		halo = link(haloVertex, haloFragment);
		if (!halo)
			return false;
		glUseProgram(halo);
		glUniform1i(glGetUniformLocation(halo, "sceneDepth"), 4);
		glGenVertexArrays(1, &haloVAO);
		glBindVertexArray(haloVAO);
		glGenBuffers(1, &haloBuffer);
		glBindBuffer(GL_ARRAY_BUFFER, haloBuffer);
		for (int j : {0, 1})
		{
			glEnableVertexAttribArray(j);
			glVertexAttribPointer(j, 4 - j, GL_FLOAT, false, 28,
			                      reinterpret_cast<void *>(size_t(j) * 16));
			glVertexAttribDivisor(j, haloSlices);
		}
		glBindVertexArray(0);
		glUseProgram(program);
		materials(map);
		return true;
	}

	// Roof cover includes the floors hidden by a cutaway. Rebuild on damage or
	// rewind, independently of the current floor's directional shadow map.
	void buildSky(const GroundMesh &map, GroundCamera camera)
	{
		int size = 256;
		while (size < (resolution == 1024 ? 1024 : 2048) &&
		       size / 8 < std::max(map.size.x, map.size.y))
			size *= 2;
		glActiveTexture(GL_TEXTURE6);
		if (!skyFrame)
		{
			glGenTextures(1, &skyTexture);
			glBindTexture(GL_TEXTURE_2D, skyTexture);
			glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT16, size, size);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
				glTexParameteri(GL_TEXTURE_2D, axis, GL_CLAMP_TO_EDGE);
			glGenFramebuffers(1, &skyFrame);
			glBindFramebuffer(GL_FRAMEBUFFER, skyFrame);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, skyTexture,
			                       0);
			const GLenum none = GL_NONE;
			glDrawBuffers(1, &none);
			glReadBuffer(GL_NONE);
		}
		glBindTexture(GL_TEXTURE_2D, 0);
		glBindFramebuffer(GL_FRAMEBUFFER, skyFrame);
		glUseProgram(caster);
		camera.level = map.size.z;
		camera.solo = false;
		camera.walls = true;
		view(caster, map, camera);
		glUniform1i(glGetUniformLocation(caster, "overhead"), 1);
		for (int i : {0, 1, 3})
			glEnableVertexAttribArray(i);
		glBindBuffer(GL_ARRAY_BUFFER, instances);
		glDisable(GL_SCISSOR_TEST);
		glEnable(GL_DEPTH_TEST);
		glViewport(0, 0, size, size);
		glClear(GL_DEPTH_BUFFER_BIT);
		glEnable(GL_POLYGON_OFFSET_FILL);
		glPolygonOffset(1, 2);
		parts(caster, map, camera);
		parts(caster, map, camera, true);
		glDisable(GL_POLYGON_OFFSET_FILL);
		glUniform1i(glGetUniformLocation(caster, "overhead"), 0);
		glBindTexture(GL_TEXTURE_2D, skyTexture);
		glActiveTexture(GL_TEXTURE0);
		glUseProgram(program);
		skyReady = true;
	}

	bool beginScene(const GroundMesh &map, const GroundCamera &c)
	{
		if (!skyReady && c.lit && profile != 1 && profile != 4)
			buildSky(map, c);
		glBindFramebuffer(GL_FRAMEBUFFER, scene);
		if (sceneSize != viewport)
		{
			sceneSize = viewport;
			for (int i = 0; i < 2; i++)
			{
				glActiveTexture(GL_TEXTURE8 + i);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, viewport.x, viewport.y, 0,
				             GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
			}
			for (int i = 0; i <= outputs(); ++i)
			{
				if (samples)
				{
					glBindRenderbuffer(GL_RENDERBUFFER, targets[i]);
					glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples,
					                                 i == 2 ? GL_DEPTH_COMPONENT24 : GL_RGBA8,
					                                 viewport.x, viewport.y);
				}
				glActiveTexture(GL_TEXTURE0 + unit(i));
				glTexImage2D(GL_TEXTURE_2D, 0, i == 2 ? GL_DEPTH_COMPONENT24 : GL_RGBA8, viewport.x,
				             viewport.y, 0, i == 2 ? GL_DEPTH_COMPONENT : GL_RGBA,
				             i == 2 ? GL_UNSIGNED_INT : GL_UNSIGNED_BYTE, nullptr);
			}
			glActiveTexture(GL_TEXTURE0);
		}
		int landing = -1;
		Vec2<int> source{};
		for (auto &s : lifts)
		{
			s.visible = false;
			int bottom = c.solo ? c.level - 1 : s.z, end = std::min(c.level, s.top);
			if (c.mesh || c.zoom <= 2. / 3 || c.spriteFraction >= 1 || bottom >= end ||
			    s.z >= c.level)
				continue;
			auto &p = map.instances[s.slot];
			double u = (p[0] + 1 - map.size.x * .5) * 24 * sqrt(2.),
			       v = (p[1] + 1 - map.size.y * .5) * 24 * sqrt(2.);
			double x = viewport.x * .5 + c.pan.x + c.zoom * (u * sin(c.yaw) - v * cos(c.yaw));
			double y = c.pan.y +
			           c.zoom * ((u * cos(c.yaw) + v * sin(c.yaw)) * sin(c.pitch) -
			                     (bottom + .5 - map.size.z * .5) * 20 * 2.30940108 * cos(c.pitch));
			double margin = (c.lit && c.spill ? 220 : 54) * c.zoom,
			       height = c.zoom * (end - bottom - 1) * 20 * 2.30940108 * cos(c.pitch);
			s.visible = x + margin >= round(viewport.x * c.spriteFraction) &&
			            x - margin < viewport.x && y >= -viewport.y * .5 - margin &&
			            y - height < viewport.y * .5 + margin;
			if (s.visible && end - 1 > landing)
			{
				landing = end - 1;
				source = {(p[0] + 1) * 24, (p[1] + 1) * 24};
			}
		}
		glUniform1i(glGetUniformLocation(program, "relit"), c.lit);
		glUniform4f(glGetUniformLocation(program, "source"), source.x, source.y, landing * 20 + 13,
		            c.lit && c.spill && landing >= 0);
		return landing >= 0;
	}

	// Resolve colour and depth together, then normals into attachment 1. Animated
	// overlays reuse the resolved textures until the opaque scene changes.
	void resolveScene()
	{
		glDisable(GL_SCISSOR_TEST);
		glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sceneResolve);
		for (int i = 0; i < outputs(); i++)
		{
			GLenum only[] = {GL_NONE, GL_NONE, GL_NONE};
			only[i] = colors[i];
			glReadBuffer(colors[i]);
			glDrawBuffers(i + 1, only);
			glBlitFramebuffer(0, 0, viewport.x, viewport.y, 0, 0, viewport.x, viewport.y,
			                  GL_COLOR_BUFFER_BIT | (i ? 0 : GL_DEPTH_BUFFER_BIT), GL_NEAREST);
		}
		glDrawBuffers(outputs(), colors);
	}

	void compose(const GroundMesh &map, const GroundCamera &c, int cut, bool emit, double pulse)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, frame);
		glDisable(GL_SCISSOR_TEST);
		glDepthFunc(GL_ALWAYS);
		glUseProgram(composite);
		view(composite, map, c);
#ifdef GROUND_FX
		static const GroundFx empty;
		surface(composite, c.effects ? *c.effects : empty);
#endif
		glUniform2f(glGetUniformLocation(composite, "viewport"), viewport.x, viewport.y);
		glUniform1f(glGetUniformLocation(composite, "splitPixel"), cut);
		glUniform1i(glGetUniformLocation(composite, "weather"), c.lit);
		glUniform1f(glGetUniformLocation(composite, "time"), std::max(0., c.milliseconds) / 1000);
		glUniform1f(glGetUniformLocation(composite, "front"),
		            12 * sqrt(2.) *
		                (map.size.x * fabs(cos(c.yaw)) + map.size.y * fabs(sin(c.yaw))));
		auto light = glGetUniformLocation(composite, "light");
		if (c.lit && c.spill && emit)
		{
			double power = 1.6 * (.8 + .5 * pulse);
			glUniform3f(light, .015 * power, (101 + 122 * pulse) / 255 * power,
			            ((182 - 81 * pulse) / 255 + .18) * power);
		}
		else
		{
			auto &bio = groundRigs[profile].bio;
			double power = c.lit ? .9 : 0.;
			glUniform3f(light, bio[0] * power, bio[1] * power, bio[2] * power);
		}
		glDrawArrays(GL_TRIANGLES, 0, 3);
		glDepthFunc(GL_LESS);
		glUseProgram(program);
		glEnable(GL_SCISSOR_TEST);
	}
#endif

#ifdef GROUND_FX
	struct Pass
	{
		GLuint shader, vao, data;
		int stride, vertices;
	};
	Pass boxes{}, particles{}, beams{};
	std::vector<Pass> suits;
	std::vector<uint32_t> hidden;

	using Layout = std::initializer_list<std::pair<GLuint, int>>;
	template <typename Shape>
	bool prepare(Pass &pass, GLuint shader, const Shape &shape, Layout base, Layout instance)
	{
		pass.shader = shader;
		if (!pass.shader)
			return false;
		glGenVertexArrays(1, &pass.vao);
		glBindVertexArray(pass.vao);
		auto attributes = [](Layout fields, int divisor)
		{
			int stride = 0;
			for (auto field : fields)
				stride += field.second;
			size_t offset = 0;
			for (auto [index, width] : fields)
			{
				glEnableVertexAttribArray(index);
				glVertexAttribPointer(index, width, GL_FLOAT, GL_FALSE, stride * sizeof(float),
				                      reinterpret_cast<void *>(offset));
				glVertexAttribDivisor(index, divisor);
				offset += width * sizeof(float);
			}
			return stride;
		};
		upload(shape);
		pass.vertices = std::size(shape) / attributes(base, 0);
		glGenBuffers(1, &pass.data);
		glBindBuffer(GL_ARRAY_BUFFER, pass.data);
		pass.stride = attributes(instance, 1);
		glBindVertexArray(0);
		return true;
	}

	void damage(const GroundMesh &map, const GroundFx &fx)
	{
		if (hidden != fx.removed)
		{
			hidden = fx.removed;
			auto placements = map.instances;
			for (auto id : hidden)
				placements.at(id)[2] = 65535;
			glBindBuffer(GL_ARRAY_BUFFER, instances);
			glBufferData(GL_ARRAY_BUFFER, placements.size() * sizeof(placements[0]),
			             placements.data(), GL_DYNAMIC_DRAW);
			shadowKey = {-1, false, false};
			savedView = {};
#ifdef GROUND_COMPOSITE
			trackLifts(map, placements);
			skyReady = false;
			lightsReady = false;
#endif
		}
	}

	void surface(GLuint program, const GroundFx &fx)
	{
		int lights = fx.lights.size() / 4;
		glUniform1i(glGetUniformLocation(program, "nearbyCount"), lights);
		if (lights)
		{
			glUniform1f(glGetUniformLocation(program, "nearbyRise"), 1.633f);
			glUniform4fv(glGetUniformLocation(program, "nearbySource"), lights, fx.lights.data());
			glUniform4fv(glGetUniformLocation(program, "nearbyColor"), lights, fx.tints.data());
			glUniform3fv(glGetUniformLocation(program, "nearbyTail"), lights, fx.tails.data());
		}
		int marks = std::min<int>(48, fx.scorch.size() / 4);
		glUniform1i(glGetUniformLocation(program, "fxScorches"), marks);
		if (marks)
		{
			glUniform4fv(glGetUniformLocation(program, "fxScorch"), marks,
			             fx.scorch.data() + fx.scorch.size() - marks * 4);
			glUniform2fv(glGetUniformLocation(program, "fxBurn"), marks,
			             fx.burn.data() + fx.burn.size() - marks * 2);
		}
	}

	void overlay(const GroundMesh &map, const GroundCamera &camera, const GroundFx &fx, bool opaque)
	{
		auto run = [&](const Pass &pass, const std::vector<float> &values, GLenum mode)
		{
			if (values.empty())
				return;
			glUseProgram(pass.shader);
			view(pass.shader, map, camera);
			glUniform2f(glGetUniformLocation(pass.shader, "viewport"), viewport.x, viewport.y);
			glBindVertexArray(pass.vao);
			glBindBuffer(GL_ARRAY_BUFFER, pass.data);
			glBufferData(GL_ARRAY_BUFFER, values.size() * sizeof(float), values.data(),
			             GL_STREAM_DRAW);
			glDrawArraysInstanced(mode, 0, pass.vertices, values.size() / pass.stride);
		};
		if (opaque)
		{
			for (size_t i = 0; i < fx.suits.size(); i++)
				run(suits[i], fx.suits[i], GL_TRIANGLES);
			run(boxes, fx.boxes, GL_TRIANGLES);
		}
		else
		{
			glDepthMask(GL_FALSE);
			glEnable(GL_BLEND);
			glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			run(particles, fx.sprites, GL_TRIANGLE_STRIP);
			run(beams, fx.beams, GL_TRIANGLE_STRIP);
			glDisable(GL_BLEND);
			glDepthMask(GL_TRUE);
		}
		glBindVertexArray(0);
		glBindBuffer(GL_ARRAY_BUFFER, instances);
		glUseProgram(program);
	}
#endif

	uint64_t revision = 0;
	// Take over the instances and batches of a live map.
	void replace(const GroundMesh &map)
	{
		revision = map.revision;
		auto store = [](GLuint buffer, const auto &data)
		{
			glBindBuffer(GL_ARRAY_BUFFER, buffer);
			glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(data[0]), data.data(),
			             GL_DYNAMIC_DRAW);
		};
#ifdef GROUND_COMPOSITE
		store(rears, finishes(map));
		glaze(map);
		trackLifts(map, map.instances);
		skyReady = false;
		lightsReady = false;
#endif
		store(instances, map.instances);
		shadowKey = {-1, false, false};
		savedView = {};
	}

	template <typename T> GLuint upload(const T &data)
	{
		GLuint name;
		glGenBuffers(1, &name);
		glBindBuffer(GL_ARRAY_BUFFER, name);
		glBufferData(GL_ARRAY_BUFFER, std::size(data) * sizeof(data[0]), std::data(data),
		             GL_STATIC_DRAW);
		return name;
	}

	bool init(const GroundMesh &map, Quality quality)
	{
		if (*compositeFragment && quality == Quality::Touch)
		{
			resolution = 1024;
			samples = 0;
		}
		else
		{
			GLint maximum;
			glGetIntegerv(GL_MAX_SAMPLES, &maximum);
			samples = std::min(4, maximum);
		}
		caster = link(groundVertex, groundShadow);
#ifdef GROUND_COMPOSITE
		named = map.materials.size() == map.atlas.size() && *surfaceHeader;
		program = link(groundVertex, rich(groundFragment).c_str());
#else
		program = link(groundVertex, groundFragment);
#endif
		if (!program || !caster)
			return false;
#ifdef GROUND_COMPOSITE
		// Lift rotors turn upright about the shaft's center.
		for (auto pass : {caster, program})
		{
			glUseProgram(pass);
			glUniform3f(glGetUniformLocation(pass, "pivot"), 24, 24, 0);
			glUniform3f(glGetUniformLocation(pass, "axle"), 0, 0, 1);
		}
		if (!initScene(map))
			return false;
		initGlass(map);
#endif
#ifdef GROUND_FX
		constexpr float quad[] = {-1, -1, 1, -1, -1, 1, 1, 1}, strip[] = {0, -1, 1, -1, 0, 1, 1, 1};
		// Boxes carry paint per instance, while fitted suits carry it per vertex.
		Layout corners = {{0, 3}, {1, 3}}, painted = {{0, 3}, {1, 3}, {6, 4}};
		Layout transform = {{2, 3}, {3, 3}, {4, 3}, {5, 3}};
		Layout blocks = {{2, 3}, {3, 3}, {4, 3}, {5, 3}, {6, 4}};
		Layout plane = {{0, 2}};
		Layout dots = {{1, 4}, {2, 4}, {3, 3}, {4, 3}, {5, 4}, {6, 4}};
		Layout rays = {{1, 4}, {2, 4}, {3, 4}};
		if (!prepare(boxes, link(boxVertex, boxFragment), fxCube, corners, blocks) ||
		    !prepare(particles, link(spriteVertex, spriteFragment), quad, plane, dots) ||
		    !prepare(beams, link(beamVertex, beamFragment), strip, plane, rays))
			return false;
		glUseProgram(particles.shader);
		glUniform1i(glGetUniformLocation(particles.shader, "sceneDepth"), 4);
		suits.resize(map.suits.size());
		for (size_t i = 0; i < suits.size(); ++i)
			prepare(suits[i], boxes.shader, map.suits[i], painted, transform);
#endif
		if (*fluxVertex)
		{
			flux = link(fluxVertex, fluxFragment);
			if (!flux)
				return false;
		}
		if (flux && !composite)
		{
			backdrop = link(R"(#version 300 es
void main(){ gl_Position=vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0.,1.); })",
			                R"(#version 300 es
precision highp float;
uniform sampler2D image;
out vec4 color;
void main(){ color=texelFetch(image,ivec2(gl_FragCoord.xy),0); })");
			if (!backdrop)
				return false;
			glUseProgram(backdrop);
			glUniform1i(glGetUniformLocation(backdrop, "image"), 2);
			glGenFramebuffers(1, &saved);
			glActiveTexture(GL_TEXTURE2);
			GLuint texture;
			glGenTextures(1, &texture);
			glBindTexture(GL_TEXTURE_2D, texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glBindFramebuffer(GL_FRAMEBUFFER, saved);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
		}
		glUseProgram(caster);
		glUniform1i(glGetUniformLocation(caster, "casting"), 1);
		glUseProgram(program);
		glUniform1i(glGetUniformLocation(program, "sunDepth"), 1);
		// Without library models these inputs still need the right types, or every draw fails.
		glVertexAttribI4ui(7, 0, 0, 0, 0);
		glUniform1i(glGetUniformLocation(program, "coatColor"), COATS);
		glUniform1i(glGetUniformLocation(program, "coatForm"), COATS + 1);
		coats(map);
		GLuint textures[2];
		glGenTextures(2, textures);
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, textures[1]);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT16, resolution, resolution);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
			glTexParameteri(GL_TEXTURE_2D, axis, GL_CLAMP_TO_EDGE);
		glGenFramebuffers(1, &shadow);
		glBindFramebuffer(GL_FRAMEBUFFER, shadow);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, textures[1], 0);
		const GLenum none = GL_NONE;
		glDrawBuffers(1, &none);
		glReadBuffer(GL_NONE);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			return false;
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, textures[0]);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 3);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, map.atlasSize.x, map.atlasSize.y, 0, GL_RGBA,
		             GL_UNSIGNED_BYTE, map.atlas.data());
#ifdef GROUND_COMPOSITE
		if (named)
		{
			for (const auto &p : map.panes)
				glTexSubImage2D(GL_TEXTURE_2D, 0, p.x, p.y, p.width, p.height, GL_RGBA,
				                GL_UNSIGNED_BYTE, p.paint.data());
			GLuint speckled[8]{};
			for (int i : map.speckled)
				if (i >= 0 && i < 256)
					speckled[i >> 5] |= 1u << (i & 31);
			glUniform4uiv(glGetUniformLocation(program, "speckled"), 2, speckled);
		}
#endif
		glGenerateMipmap(GL_TEXTURE_2D);
		upload(map.vertices);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void *>(12));
		glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void *>(24));
		glEnableVertexAttribArray(2);
		glVertexAttribDivisor(2, 1);
		instances = upload(map.instances);
		revision = map.revision;
		if (!map.sprites.empty())
			sprites = upload(map.sprites);
		return glGetError() == GL_NO_ERROR;
	}

	// The level that each prop has now, see GroundMesh::Batch.
	std::vector<int> levels;
	// Units shared with the people, whose pictures are of another type.
	static constexpr int COATS = 11;
	void coats(const GroundMesh &map)
	{
		if (map.coat.empty() || !map.pictureLayers)
			return;
		upload(map.coat);
		glEnableVertexAttribArray(7);
		glVertexAttribIPointer(7, 2, GL_UNSIGNED_SHORT, 4, nullptr);
		GLuint layers[2];
		glGenTextures(2, layers);
		for (int i : {0, 1})
		{
			glActiveTexture(GL_TEXTURE0 + COATS + i);
			glBindTexture(GL_TEXTURE_2D_ARRAY, layers[i]);
			glTexStorage3D(GL_TEXTURE_2D_ARRAY, 5, GL_RGBA8, map.pictureSide, map.pictureSide,
			               map.pictureLayers);
			for (const auto &p : map.pictures)
				glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, p.x, p.y, p.layer, p.side, p.side, 1,
				                GL_RGBA, GL_UNSIGNED_BYTE, (i ? p.form : p.color).data());
			glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
			glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
			for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
				glTexParameteri(GL_TEXTURE_2D_ARRAY, axis, GL_CLAMP_TO_EDGE);
		}
		glActiveTexture(GL_TEXTURE0);
	}

	void view(GLuint pass, const GroundMesh &map, const GroundCamera &camera)
	{
		glUniform3f(glGetUniformLocation(pass, "center"), map.size.x * 12., map.size.y * 12.,
		            map.size.z * 10.);
		glUniform2f(glGetUniformLocation(pass, "floors"), camera.solo ? camera.level - 1 : 0,
		            camera.level - 1);
		glUniform1i(glGetUniformLocation(pass, "walls"), camera.walls);
		glUniform4f(glGetUniformLocation(pass, "angle"), cos(camera.yaw), sin(camera.yaw),
		            sin(camera.pitch), cos(camera.pitch));
		glUniform2f(glGetUniformLocation(pass, "scale"), 2 * camera.zoom / viewport.x,
		            2 * camera.zoom / viewport.y);
		glUniform2f(glGetUniformLocation(pass, "pan"), 2 * camera.pan.x / viewport.x,
		            -2 * camera.pan.y / viewport.y);
	}

	void parts(GLuint pass, const GroundMesh &map, const GroundCamera &camera, bool glass = false)
	{
		auto decal = glGetUniformLocation(pass, "decal");
		auto metal = glGetUniformLocation(pass, "metal");
		for (const auto &b : map.batches)
		{
			if (b.glass != glass || (pass == flux && b.effect != "lift") ||
			    (composite && b.effect == "joined"))
				continue;
			if (b.floor >= camera.level || (camera.solo && b.floor != camera.level - 1))
				continue;
			glUniform1i(decal, !b.count);
			glUniform1i(metal, b.effect == "bronze" ? 1 : b.effect == "gilt" ? 2 : 0);
#ifdef GROUND_COMPOSITE
			placement(b.offset);
#else
			glVertexAttribPointer(2, 4, GL_UNSIGNED_SHORT, GL_FALSE, 0,
			                      reinterpret_cast<void *>(b.offset));
#endif
			if (pass == flux)
			{
				int seams = liftSeams && camera.walls ? 8 : 0;
				glDrawArraysInstanced(GL_TRIANGLES, 0, 6 * (2 + 12 + 72 + seams), b.copies);
			}
			else if (pass == program && !b.levels.empty())
			{
				if (b.shared >= int(levels.size()))
					levels.resize(b.shared + 1, -1);
				auto &last = levels[b.shared];
				last = chooseLevel(b.errors, camera.zoom * sqrt(2.), last);
				const auto &level = b.levels[last];
				glDrawArraysInstanced(GL_TRIANGLES, level.start, level.count, b.copies);
			}
			else if (b.count)
				glDrawArraysInstanced(GL_TRIANGLES, b.start, b.count, b.copies);
			else
				glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, b.copies);
		}
	}

#ifdef GROUND_COMPOSITE
	void moving(const GroundMesh &map, const GroundCamera &camera)
	{
		if (map.moving.empty())
			return;
		const auto effect = glGetUniformLocation(program, "effect");
		glUniform1f(glGetUniformLocation(program, "clock"),
		            fmod(std::max(0., camera.milliseconds) / 1000, 1000));
		for (auto kind : {GroundMesh::Screen, GroundMesh::Lamp, GroundMesh::Clear})
		{
			glUniform1i(effect, kind);
			if (kind == GroundMesh::Clear)
			{
				glEnable(GL_BLEND);
				glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
				glDepthMask(false);
			}
			for (const auto &[motion, alpha, b] : map.moving)
			{
				if (motion != kind || b.floor >= camera.level ||
				    (camera.solo && b.floor != camera.level - 1))
					continue;
				if (kind == GroundMesh::Clear)
					glUniform1f(glGetUniformLocation(program, "paneAlpha"), alpha);
				placement(b.offset);
				glDrawArraysInstanced(GL_TRIANGLES, b.start, b.count, b.copies);
			}
		}
		glUniform1i(effect, 0);
		glDepthMask(true);
		glDisable(GL_BLEND);
	}
#endif

	void draw(const GroundMesh &map, GroundCamera camera)
	{
		if (revision != map.revision)
			replace(map);
#ifdef GROUND_FX
		static const GroundFx empty;
		const auto &fx = camera.effects ? *camera.effects : empty;
		damage(map, fx);
		surface(program, fx);
#endif
		int w = viewport.x, h = viewport.y, cut = std::round(w * camera.spriteFraction);
		bool emit = flux && map.visibleEffect(camera, viewport, true);
#ifdef GROUND_COMPOSITE
		if (camera.lit && cut < w && !lightsReady)
		{
			auto cells = map.instances;
#ifdef GROUND_FX
			for (auto i : hidden)
				cells.at(i)[2] = 65535;
#endif
			relight(map, cells);
		}
		glUniform1i(glGetUniformLocation(program, "animated"), 0);
		emit = beginScene(map, camera);
#endif
		bool animate = flux && camera.milliseconds >= 0 &&
		               (emit || map.visibleEffect(camera, viewport, false));
		auto pose =
		    std::make_tuple(w, h, camera.yaw, camera.pitch, camera.zoom, camera.pan.x, camera.pan.y,
		                    camera.level, camera.solo, camera.walls, cut, camera.spill);
		bool cache = composite ? !camera.mesh && cut < w && camera.lit : animate && !camera.effects;
		bool reuse = cache && pose == savedView;
		savedView = cache ? pose : decltype(pose){};
		glViewport(0, 0, w, h);
		glDisable(GL_SCISSOR_TEST);
		if (!reuse)
			glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		glEnable(GL_SCISSOR_TEST);
		view(program, map, camera);
		glUniform1i(glGetUniformLocation(program, "mesh"), camera.mesh);
		if (cut && !reuse)
		{
			// Classic uses painter order, including multi-tile vehicle fragments.
			glDisable(GL_DEPTH_TEST);
			glScissor(0, 0, cut, h);
			glUniform1i(glGetUniformLocation(program, "classic"), 1);
			for (int i : {0, 1, 3})
				glDisableVertexAttribArray(i);
#ifdef GROUND_COMPOSITE
			placement(0);
#endif
			glBindBuffer(GL_ARRAY_BUFFER, sprites);
			glVertexAttribPointer(2, 4, GL_UNSIGNED_SHORT, GL_FALSE, 0, nullptr);
			glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, map.sprites.size());
		}
		if (cut == w && !composite)
			return;
		glEnable(GL_DEPTH_TEST);
		glUniform1i(glGetUniformLocation(program, "classic"), 0);
		for (int i : {0, 1, 3})
			glEnableVertexAttribArray(i);
		glBindBuffer(GL_ARRAY_BUFFER, instances);
		auto key = std::make_tuple(camera.level, camera.solo, camera.walls);
		if (shadowKey != key)
		{
			glUseProgram(caster);
			view(caster, map, camera);
			glBindFramebuffer(GL_FRAMEBUFFER, shadow);
			glDisable(GL_SCISSOR_TEST);
			glViewport(0, 0, resolution, resolution);
			glClear(GL_DEPTH_BUFFER_BIT);
			glEnable(GL_POLYGON_OFFSET_FILL);
			glPolygonOffset(1.5, 6);
			parts(caster, map, camera);
#ifdef GROUND_COMPOSITE
			drawPanes(caster, camera, GlassPass::Frames);
#endif
			glDisable(GL_POLYGON_OFFSET_FILL);
			glBindFramebuffer(GL_FRAMEBUFFER, composite ? scene : frame);
			glUseProgram(program);
			glViewport(0, 0, w, h);
			glEnable(GL_SCISSOR_TEST);
			shadowKey = key;
		}
		glScissor(cut, 0, w - cut, h);
		// Keep multisample depth intact. Only the resolved opaque colour needs
		// restoring between frames of the two-second lift cycle.
		if (reuse && !composite)
		{
			glDisable(GL_DEPTH_TEST);
			glUseProgram(backdrop);
			glDrawArrays(GL_TRIANGLES, 0, 3);
			glUseProgram(program);
			glEnable(GL_DEPTH_TEST);
		}
		else if (!reuse && cut < w)
		{
			parts(program, map, camera);
#ifdef GROUND_COMPOSITE
			if (!camera.mesh)
				drawPanes(program, camera, GlassPass::Frames);
#endif
			if (cache && !composite)
			{
				glActiveTexture(GL_TEXTURE2);
				glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
				             nullptr);
				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, saved);
				glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, frame);
				glActiveTexture(GL_TEXTURE0);
			}
		}
#ifdef GROUND_COMPOSITE
		const auto stage = [&]() -> GroundStage
		{
			const auto &rig = groundRigs[profile];
			return {rig.sky, rig.room, rig.key, rig.fog, camera.lit ? rig.haze[0] : 0};
		};
#endif
		double phase = animate ? fmod(camera.milliseconds, 2000.) / 2000. : .28;
		double pulse = .5 - .5 * cos(phase * 2 * acos(-1.));
#ifdef GROUND_COMPOSITE
		if (samples && !reuse)
			resolveScene();
		compose(map, camera, cut, emit, pulse);
		if (cut == w)
			return;
		if (camera.actors)
		{
			(*camera.actors)(stage());
			glBindVertexArray(0);
			glBindBuffer(GL_ARRAY_BUFFER, instances);
			glActiveTexture(GL_TEXTURE0);
			glUseProgram(program);
		}
#endif
#ifdef GROUND_FX
		// Glass must test against solid actors and debris, including on a cached frame.
		if (camera.effects && opaqueBeforeGlass)
			overlay(map, camera, fx, true);
#endif
#ifdef GROUND_COMPOSITE
		glUniform1i(glGetUniformLocation(program, "animated"), 1);
		glUniform1i(glGetUniformLocation(program, "metal"), 0);
		glUniform1i(glGetUniformLocation(program, "decal"), 0);
		if (!camera.mesh)
			moving(map, camera);
		glUniform1f(glGetUniformLocation(program, "spin"),
		            animate ? fmod(camera.milliseconds, 30000.) * 2 * acos(-1.) / 30000. : 0);
		for (const auto &span : lifts)
		{
			if (span.z >= camera.level || (camera.solo && span.z != camera.level - 1))
				continue;
			placement(span.slot * 8);
			glDrawArraysInstanced(GL_TRIANGLES, map.rotorStart, map.rotorCount, 1);
		}
		if (!map.loose.empty())
		{
			glDisableVertexAttribArray(2);
			glDisableVertexAttribArray(4);
			for (const auto &part : map.loose)
			{
				glVertexAttrib4fv(2, part.cell.data());
				glVertexAttrib1f(4, std::floor(part.cell[3] / 8));
				glDrawArrays(GL_TRIANGLES, part.start, part.count);
			}
			glEnableVertexAttribArray(2);
			glEnableVertexAttribArray(4);
		}
		glUniform1f(glGetUniformLocation(program, "spin"), 0);
		if (camera.lit && !camera.mesh && haloCount)
		{
			glUseProgram(halo);
			view(halo, map, camera);
			glUniform2f(glGetUniformLocation(halo, "cut"),
			            camera.solo ? (camera.level - 1) * 20 : 0, camera.level * 20);
			glUniform1f(glGetUniformLocation(halo, "time"),
			            std::max(0., camera.milliseconds) / 1000);
			glUniform1f(glGetUniformLocation(halo, "strength"), 1);
			glEnable(GL_BLEND);
			glBlendFunc(GL_ONE, GL_ONE);
			glDepthMask(false);
			glBindVertexArray(haloVAO);
			glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, haloSlices * haloCount);
			glBindVertexArray(0);
			glDisable(GL_BLEND);
			glUseProgram(program);
		}
#endif
		auto field = [&](GLuint pass)
		{
			glUniform1f(glGetUniformLocation(pass, "phase"), phase);
			glUniform2f(glGetUniformLocation(pass, "liftColor"), (101 + 122 * pulse) / 255,
			            (182 - 81 * pulse) / 255);
		};
		field(program);
		glEnable(GL_BLEND);
		glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
		glDepthMask(camera.mesh);
		glUniform1i(glGetUniformLocation(program, "glazing"), 1);
#ifndef GROUND_COMPOSITE
		parts(program, map, camera, true);
		glUniform1i(glGetUniformLocation(program, "glazing"), 0);
#endif
		if (emit)
		{
			glUseProgram(flux);
			view(flux, map, camera);
			field(flux);
			if (liftSeams || composite)
				glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			else
				glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
#ifdef GROUND_COMPOSITE
			for (const auto &span : lifts)
			{
				if (!span.visible)
					continue;
				int height = span.top - span.z, rings = height + 1, sparks = 48 + 24 * height;
				double period = 1000. * std::max(2, height);
				glUniform3f(glGetUniformLocation(flux, "beam"), height, rings,
				            animate ? fmod(camera.milliseconds, period) / period : .28);
				glVertexAttribPointer(2, 4, GL_UNSIGNED_SHORT, GL_FALSE, 0,
				                      reinterpret_cast<void *>(span.slot * 8));
				glDrawArraysInstanced(GL_TRIANGLES, 0, 6 * (19 + rings + sparks), 1);
			}
#else
			parts(flux, map, camera);
#endif
			glUseProgram(program);
		}
#ifdef GROUND_COMPOSITE
		if (camera.mesh)
			parts(program, map, camera, true);
		else
			glassLayers(map, camera);
		glUniform1i(glGetUniformLocation(program, "glazing"), 0);
		if (camera.riders)
			(*camera.riders)(stage());
#endif
		glDepthMask(GL_TRUE);
		glDisable(GL_BLEND);
#ifdef GROUND_FX
		if (camera.effects)
		{
			if (!opaqueBeforeGlass)
				overlay(map, camera, fx, true);
			overlay(map, camera, fx, false);
		}
#endif
	}
};

bool GroundGL::render(const GroundMesh &mesh, const GroundCamera &camera, Vec2<int> size,
                      Colour *pixels)
{
	if (camera.spriteFraction > 0 && mesh.sprites.empty())
		return false;
	RestoreContext restore;
	if (!state)
		state = mksp<State>();
	if (!state->open() || (!state->program && !state->init(mesh, quality)) ||
	    !state->resize(size, state->samples))
		return false;
	state->draw(mesh, camera);
	return state->read(pixels);
}
} // namespace OpenApoc

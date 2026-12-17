#include "game/ui/tileview/groundgl.h"
#include "game/ui/tileview/explorergl.h"
#include "groundshaders.h"
#include <cmath>
#include <tuple>

namespace OpenApoc
{
struct GroundGL::State : ExplorerGL
{
	static constexpr int resolution = 1536;
	GLuint program = 0, caster = 0, shadow = 0, instances = 0, sprites = 0;
	GLuint flux = 0, backdrop = 0, saved = 0;
	std::tuple<int, int, double, double, double, double, double, int, bool, bool, int> savedView{};
	std::tuple<int, bool, bool> shadowKey{-1, false, false};

	template <typename T> GLuint upload(const std::vector<T> &data)
	{
		GLuint name;
		glGenBuffers(1, &name);
		glBindBuffer(GL_ARRAY_BUFFER, name);
		glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(T), data.data(), GL_STATIC_DRAW);
		return name;
	}

	bool init(const GroundMesh &map)
	{
		caster = link(groundVertex, groundShadow);
		program = link(groundVertex, groundFragment);
		if (!program || !caster)
			return false;
		if (*fluxVertex)
		{
			flux = link(fluxVertex, fluxFragment);
			backdrop = link(R"(#version 300 es
void main(){ gl_Position=vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0.,1.); })",
			                R"(#version 300 es
precision highp float;
uniform sampler2D image;
out vec4 color;
void main(){ color=texelFetch(image,ivec2(gl_FragCoord.xy),0); })");
			if (!flux || !backdrop)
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
		glGenerateMipmap(GL_TEXTURE_2D);
		upload(map.vertices);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, nullptr);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void *>(12));
		glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 32, reinterpret_cast<void *>(24));
		glEnableVertexAttribArray(2);
		glVertexAttribDivisor(2, 1);
		instances = upload(map.instances);
		if (!map.sprites.empty())
			sprites = upload(map.sprites);
		return glGetError() == GL_NO_ERROR;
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
		for (auto &b : map.batches)
		{
			if (b.glass != glass || (pass == flux && b.effect != "lift"))
				continue;
			if (b.floor >= camera.level || (camera.solo && b.floor != camera.level - 1))
				continue;
			glUniform1i(decal, !b.count);
			glUniform1i(metal, b.effect == "bronze" ? 1 : b.effect == "gilt" ? 2 : 0);
			glVertexAttribPointer(2, 4, GL_UNSIGNED_SHORT, GL_FALSE, 0,
			                      reinterpret_cast<void *>(b.offset));
			if (pass == flux)
			{
				int seams = liftSeams && camera.walls ? 8 : 0;
				glDrawArraysInstanced(GL_TRIANGLES, 0, 6 * (2 + 12 + 72 + seams), b.copies);
			}
			else if (b.count)
				glDrawArraysInstanced(GL_TRIANGLES, b.start, b.count, b.copies);
			else
				glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, b.copies);
		}
	}

	void draw(const GroundMesh &map, const GroundCamera &camera)
	{
		int w = viewport.x, h = viewport.y, cut = std::round(w * camera.spriteFraction);
		bool emit = flux && map.visibleEffect(camera, viewport, true);
		bool animate = flux && camera.milliseconds >= 0 &&
		               (emit || map.visibleEffect(camera, viewport, false));
		auto pose = std::make_tuple(w, h, camera.yaw, camera.pitch, camera.zoom, camera.pan.x,
		                            camera.pan.y, camera.level, camera.solo, camera.walls, cut);
		bool reuse = animate && pose == savedView;
		savedView = animate ? pose : decltype(pose){};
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
			glBindBuffer(GL_ARRAY_BUFFER, sprites);
			glVertexAttribPointer(2, 4, GL_UNSIGNED_SHORT, GL_FALSE, 0, nullptr);
			glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, map.sprites.size());
		}
		if (cut == w)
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
			glDisable(GL_POLYGON_OFFSET_FILL);
			glBindFramebuffer(GL_FRAMEBUFFER, frame);
			glUseProgram(program);
			glViewport(0, 0, w, h);
			glEnable(GL_SCISSOR_TEST);
			shadowKey = key;
		}
		glScissor(cut, 0, w - cut, h);
		// Keep multisample depth intact. Only the resolved opaque colour needs
		// restoring between frames of the two-second lift cycle.
		if (reuse)
		{
			glDisable(GL_DEPTH_TEST);
			glUseProgram(backdrop);
			glDrawArrays(GL_TRIANGLES, 0, 3);
			glUseProgram(program);
			glEnable(GL_DEPTH_TEST);
		}
		else
		{
			parts(program, map, camera);
			if (animate)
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
		double phase = animate ? fmod(camera.milliseconds, 2000.) / 2000. : .28;
		double pulse = .5 - .5 * cos(phase * 2 * acos(-1.));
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
		parts(program, map, camera, true);
		glUniform1i(glGetUniformLocation(program, "glazing"), 0);
		if (emit)
		{
			glUseProgram(flux);
			view(flux, map, camera);
			field(flux);
			if (liftSeams)
				glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			else
				glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			parts(flux, map, camera);
			glUseProgram(program);
		}
		glDepthMask(GL_TRUE);
		glDisable(GL_BLEND);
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
	if (!state->open() || (!state->program && !state->init(mesh)) || !state->resize(size, 4))
		return false;
	state->draw(mesh, camera);
	return state->read(pixels);
}
} // namespace OpenApoc

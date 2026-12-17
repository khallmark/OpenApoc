#include "character.h"
#include <boost/property_tree/json_parser.hpp>
#include <fstream>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <map>

namespace OpenApoc
{
namespace
{
using Tree = boost::property_tree::ptree;
using Matrix = glm::dmat4;
template <typename T> T array(const Tree &values)
{
	T result{};
	auto p = glm::value_ptr(result);
	if (values.size() != sizeof(T) / sizeof(*p))
		throw std::runtime_error("Invalid rig data");
	for (auto &v : values)
		*p++ = v.second.get_value<double>();
	return result;
}
template <typename T> std::vector<T> readData(const std::string &file)
{
	std::ifstream stream(file, std::ios::binary | std::ios::ate);
	stream.exceptions(std::ios::badbit | std::ios::failbit);
	std::vector<T> data(size_t(stream.tellg()) / sizeof(T));
	stream.seekg(0);
	stream.read(reinterpret_cast<char *>(data.data()), data.size() * sizeof(T));
	return data;
}
void matrix(GLuint program, const char *name, const glm::mat4 &m)
{
	glUniformMatrix4fv(glGetUniformLocation(program, name), 1, GL_FALSE, glm::value_ptr(m));
}
void vec(GLuint program, const char *name, const glm::vec3 &v)
{
	glUniform3fv(glGetUniformLocation(program, name), 1, glm::value_ptr(v));
}

// The ankle follows a level path on the planted half of the gait. Solve two
// equal 11.5-unit links to reach it, bending only the returning leg higher.
struct Gait
{
	double phase, swing, step, sway, drop, reach;
	const std::string &key;
	Gait(double phase, double swing, const std::string &key)
	    : phase(phase), swing(swing), step(sin(phase) * swing), sway(cos(phase)),
	      drop(23 * cos(step) - .32), reach(23 * sin(step)), key(key)
	{
	}
	// The four legs use the same joints as a biped's arms and legs.
	glm::dvec3 scuttle(const std::string &name, glm::dvec3 &position) const
	{
		if (name == "Hips")
			position.y = 2 + 1.45 * swing * cos(phase * 2);
		if (name == "Head")
			return {.13 + .08 * step, 0, .09 * step};
		auto sep = name.find(' ');
		if (sep == std::string::npos)
			return glm::dvec3(0);
		double side = name.front() == 'L' ? 1 : -1;
		auto part = name.substr(sep + 1);
		if (part == "shoulder")
			return {0, -.33 * step, side * .08};
		if (part == "hip")
			return {0, .33 * step, side * .21};
		if (part == "elbow")
			return {-.16 + side * step, .23 * side, side * (.07 + .31 * swing * sway)};
		if (part == "knee")
			return {.26 - side * step, -.16 * side, side * (.29 - .31 * swing * sway)};
		return glm::dvec3(0);
	}
	Matrix pose(const std::string &name, glm::dvec3 position) const
	{
		glm::dvec3 r(0);
		bool alien = key == "skel";
		double lean = (alien ? .14 : 0) + .11 * swing;
		if (key == "bsk")
			r = scuttle(name, position);
		else if (name == "Hips")
			position = {.58 * swing * sway, drop - 24, 0};
		else if (name == "Chest")
			r = {lean, .32 * step, -.06 * swing * sway};
		else if (name == "Head")
			r = {-.8 * lean, -.82 * .32 * step, 0};
		else if (auto sep = name.find(' '); sep != std::string::npos)
		{
			double side = name.front() == 'L' ? 1 : -1;
			auto part = name.substr(sep + 1);
			double lift = pow(std::max(0., side * sway), 2) * swing, down = drop - 7 * lift;
			double bend = acos(std::min(1., hypot(reach, down) / 23)),
			       hip = -atan2(side * reach, down) - bend;
			if (part == "hip")
				r.x = hip;
			if (part == "knee")
				r.x = 2 * bend;
			if (part == "ankle")
				r.x = -hip - 2 * bend + .55 * lift;
			if (part == "shoulder")
			{
				double spread = alien ? .17 : .096;
				r = {.16 + side * step * .86, 0, side * (key == "antrp" ? .32 : spread)};
			}
			if (part == "elbow")
				r.x = -.28 - .3 * swing + .21 * side * step;
			if (part == "wrist")
				r.x = .09 - .13 * side * step;
		}
		auto m = glm::translate(Matrix(1), position);
		for (int i = 0; i < 3; i++)
			m = glm::rotate(m, r[i], glm::dmat3(1)[i]);
		return m;
	}
};
} // namespace

struct Character::Study : ExplorerGL
{
	struct Bone
	{
		std::string name;
		int parent;
		Matrix portrait;
		glm::dvec3 origin;
	};
	struct Part
	{
		int first, count, bone, order;
		Matrix local, world;
		glm::vec3 color, specular;
		float shine;
		GLuint map;
		glm::dvec3 center;
		double depth;
	};
	std::vector<Bone> bones;
	std::vector<Part> parts;
	std::vector<glm::dvec3> lights;
	std::string key;
	double swing = 0, yaw = 0;
	Vec2<double> offset;
	Vec2<double> extent{};
	Matrix lightView, lightProjection;
	GLuint shadow = 0, caster = 0, plain = 0, mapped = 0, clay = 0, wire = 0;
	size_t indexCount = 0;

	GLuint image(int slot, bool repeat = false)
	{
		GLuint texture;
		glActiveTexture(GL_TEXTURE0 + slot);
		glGenTextures(1, &texture);
		glBindTexture(GL_TEXTURE_2D, texture);
		for (auto axis : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T})
			glTexParameteri(GL_TEXTURE_2D, axis, repeat ? GL_MIRRORED_REPEAT : GL_CLAMP_TO_EDGE);
		return texture;
	}
	GLuint paint(int slot, CharacterImage img, bool repeat = false)
	{
		auto texture = image(slot, repeat);
		for (int y = 0; y < img.height / 2; y++)
			std::swap_ranges(img.pixels.begin() + y * img.width,
			                 img.pixels.begin() + (y + 1) * img.width,
			                 img.pixels.begin() + (img.height - y - 1) * img.width);
		glTexImage2D(GL_TEXTURE_2D, 0, repeat ? GL_RGBA8 : GL_SRGB8_ALPHA8, img.width, img.height,
		             0, GL_RGBA, GL_UNSIGNED_BYTE, img.pixels.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glGenerateMipmap(GL_TEXTURE_2D);
		return texture;
	}
	void occlusion(int slot, const std::string &path, int w, int h)
	{
		auto values = readData<float>(path);
		if (values.size() != size_t(w * h))
			throw std::runtime_error("Incomplete paint depth map");
		image(slot);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, w, h, 0, GL_RED, GL_FLOAT, values.data());
		for (auto filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
			glTexParameteri(GL_TEXTURE_2D, filter, GL_NEAREST);
	}
	GLuint material(const Tree &shader, const Tree &model)
	{
		auto p = link(shader.get_child("vs").data().c_str(), shader.get_child("fs").data().c_str());
		if (!p)
			throw std::runtime_error("Cannot link roster material");
		glUseProgram(p);
		auto uniform = [&](const char *s) { return glGetUniformLocation(p, s); };
		for (auto &binding : shader.get_child("constants"))
		{
			auto location = uniform(binding.first.c_str());
			auto &v = binding.second;
			switch (v.size())
			{
				case 1:
					glUniform1f(location, v.front().second.get_value<float>());
					break;
				case 2:
					glUniform2fv(location, 1, glm::value_ptr(array<glm::vec2>(v)));
					break;
				case 3:
					glUniform3fv(location, 1, glm::value_ptr(array<glm::vec3>(v)));
					break;
				case 9:
					glUniformMatrix3fv(location, 1, GL_FALSE, glm::value_ptr(array<glm::mat3>(v)));
					break;
				default:
					throw std::runtime_error("Unknown character shader uniform");
			}
		}
		glUniform1i(uniform("isOrthographic"), 1);
		glUniform1i(uniform("receiveShadow"), 1);
		glUniform1i(uniform("art"), 1);
		glUniform1i(uniform("atlas"), 2);
		glUniform1i(uniform("front"), 3);
		glUniform1i(uniform("depths"), 4);
		glUniform1i(uniform("directionalShadowMap[0]"), 5);
		matrix(p, "directionalShadowMatrix[0]", array<Matrix>(model.get_child("shadow")));
		std::vector<float> angles, rays;
		for (auto &v : model.get_child("angles"))
			angles.push_back(v.second.get_value<double>());
		for (auto &v : model.get_child("rays"))
			rays.push_back(v.second.get_value<double>());
		if (angles.size() != 64 || rays.size() != 12)
			throw std::runtime_error("Expected four paint projections");
		glUniformMatrix4fv(uniform("angles[0]"), 4, GL_FALSE, angles.data());
		glUniform3fv(uniform("rays[0]"), 4, rays.data());
		return p;
	}
	void load(const std::string &root, const std::string &id)
	{
		key = id;
		const auto path = root + "rigs/" + key;
		Tree data, shaders;
		boost::property_tree::read_json(path + ".json", data);
		boost::property_tree::read_json(root + "rigs/materials.json", shaders);
		yaw = data.get<double>("yaw");
		offset = array<Vec2<double>>(data.get_child("offset"));
		if (auto size = data.get_child_optional("extent"))
			extent = array<Vec2<double>>(*size);
		lightView = array<Matrix>(data.get_child("lightView"));
		lightProjection = array<Matrix>(data.get_child("lightProjection"));
		for (auto &v : data.get_child("lights"))
			lights.push_back(array<glm::dvec3>(v.second));
		for (auto &item : data.get_child("skeleton"))
		{
			auto &b = item.second;
			bones.push_back({b.get<std::string>("name"), b.get<int>("parent"),
			                 array<Matrix>(b.get_child("portrait")),
			                 array<glm::dvec3>(b.get_child("origin"))});
		}
		RestoreContext restore;
		if (!open())
			throw std::runtime_error("Cannot open study renderer");
		plain = material(shaders.get_child("plain"), data);
		mapped = material(shaders.get_child("mapped"), data);
		clay = material(shaders.get_child("clay"), data);
		wire = material(shaders.get_child("wire"), data);
		paint(1, CharacterImage(root + key + "-paint.webp"));
		CharacterImage atlas(root + key + "-turn.webp");
		occlusion(3, path + ".front", 1024, 1024);
		occlusion(4, path + ".depths", atlas.width, atlas.height);
		paint(2, std::move(atlas));
		auto vertices = readData<float>(path + ".vertices");
		auto faces = readData<uint32_t>(path + ".indices");
		indexCount = faces.size();
		if (vertices.size() % 24 || indexCount % 3 || faces.empty() ||
		    *std::max_element(faces.begin(), faces.end()) >= vertices.size() / 24)
			throw std::runtime_error("Invalid study mesh");
		std::map<std::string, GLuint> textures;
		for (auto &item : data.get_child("meshes"))
		{
			auto &m = item.second;
			auto name = m.get<std::string>("map");
			if (!name.empty() && !textures.count(name))
				textures[name] = paint(0, CharacterImage(root + name), true);
			Part p{};
			p.map = textures[name];
			p.first = m.get<int>("first");
			p.count = m.get<int>("count");
			if (p.first < 0 || p.count < 0 || size_t(p.first) + p.count > indexCount)
				throw std::runtime_error("Invalid study part");
			p.bone = m.get<int>("bone");
			p.order = m.get<int>("order");
			p.shine = m.get<float>("shine");
			p.local = array<Matrix>(m.get_child("local"));
			p.center = array<glm::dvec3>(m.get_child("center"));
			p.color = array<glm::vec3>(m.get_child("color"));
			p.specular = array<glm::vec3>(m.get_child("specular"));
			parts.push_back(p);
		}
		faces.reserve(indexCount * 3);
		for (size_t i = 0; i < indexCount; i += 3)
			faces.insert(faces.end(), {faces[i], faces[i + 1], faces[i + 1], faces[i + 2],
			                           faces[i + 2], faces[i]});
		GLuint buffers[2];
		glGenBuffers(2, buffers);
		glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
		glBufferData(GL_ARRAY_BUFFER, vertices.size() * 4, vertices.data(), GL_STATIC_DRAW);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, faces.size() * 4, faces.data(), GL_STATIC_DRAW);
		initShadow();
		glEnable(GL_CULL_FACE);
		glEnable(GL_DEPTH_TEST);
		glDepthFunc(GL_LEQUAL);
	}
	void initShadow()
	{
		// Three's PCF soft-shadow sampler expects packed RGBA depth, not a comparison texture.
		caster = link(R"(#version 300 es
in vec3 position;uniform mat4 projectionMatrix,modelViewMatrix;out vec2 zw;
void main(){vec4 mv=modelViewMatrix*vec4(position,1.);gl_Position=projectionMatrix*mv;zw=gl_Position.zw;})",
		              R"(#version 300 es
precision highp float;in vec2 zw;out vec4 color;
void main(){float z=.5*zw.x/zw.y+.5;float i;
float a=modf(z*16777216.,i),b=modf(i/256.,i),g=modf(i/256.,i);
color=z>=1.?vec4(1.):vec4(i/255.,g*(256./255.),b*(256./255.),a);})");
		if (!caster)
			throw std::runtime_error("Cannot compile character shadows");
		glGenFramebuffers(1, &shadow);
		glBindFramebuffer(GL_FRAMEBUFFER, shadow);
		auto map = image(5);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 1024, 1024);
		for (auto filter : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
			glTexParameteri(GL_TEXTURE_2D, filter, GL_NEAREST);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, map, 0);
		GLuint z;
		glGenRenderbuffers(1, &z);
		glBindRenderbuffer(GL_RENDERBUFFER, z);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 1024, 1024);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, z);
		glActiveTexture(GL_TEXTURE0);
	}
	void bind(GLuint p, bool portrait)
	{
		glUseProgram(p);
		auto attribute = [&](const char *name, int count, size_t start)
		{
			int loc = glGetAttribLocation(p, name);
			if (loc < 0)
				return;
			glEnableVertexAttribArray(loc);
			glVertexAttribPointer(loc, count, GL_FLOAT, GL_FALSE, 96,
			                      reinterpret_cast<void *>(start * 4));
		};
		attribute("position", 3, portrait ? 6 : 0);
		attribute("normal", 3, portrait ? 9 : 3);
		attribute("uv", 2, 12);
		attribute("rest", 3, 14);
		attribute("restNormal", 3, 17);
		attribute("plate", 4, 20);
	}
	void draw(const CharacterView &view, bool portrait, const Matrix &camera,
	          const glm::mat4 &projection)
	{
		Gait gait(view.clock * 2 * acos(-1.), swing, key);
		std::vector<Matrix> joints;
		for (auto &b : bones)
		{
			auto local = portrait || b.name == "Mouth" ? b.portrait : gait.pose(b.name, b.origin);
			// The hips move without rotating. Preserve their model scale, including
			// the Anthropod's smaller skeleton, without scaling the walking offset.
			if (!portrait && b.parent < 0)
				local = local * Matrix(glm::dmat3(b.portrait));
			joints.push_back(b.parent < 0 ? local : joints.at(b.parent) * local);
		}
		glBindFramebuffer(GL_FRAMEBUFFER, shadow);
		glViewport(0, 0, 1024, 1024);
		glCullFace(GL_FRONT);
		glClearColor(1, 1, 1, 1);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		bind(caster, portrait);
		matrix(caster, "projectionMatrix", lightProjection);
		for (auto &part : parts)
		{
			part.world = joints.at(part.bone) * part.local;
			part.depth = -(camera * part.world * glm::dvec4(part.center, 1)).z;
			matrix(caster, "modelViewMatrix", lightView * part.world);
			glDrawElements(GL_TRIANGLES, part.count, GL_UNSIGNED_INT,
			               reinterpret_cast<void *>(size_t(part.first) * 4));
		}
		glBindFramebuffer(GL_FRAMEBUFFER, frame);
		glViewport(0, 0, viewport.x, viewport.y);
		glCullFace(GL_BACK);
		glClearColor(0, 0, 0, 0);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		std::sort(
		    parts.begin(), parts.end(), [](auto &a, auto &b)
		    { return std::tie(a.order, a.depth, a.first) < std::tie(b.order, b.depth, b.first); });
		GLuint active = 0;
		for (auto &part : parts)
		{
			auto p = view.mode == 2 ? wire : view.mode == 1 ? clay : part.map ? mapped : plain;
			if (p != active)
			{
				bind(p, portrait);
				active = p;
				matrix(p, "projectionMatrix", projection);
				matrix(p, "viewMatrix", camera);
				glUniform1f(glGetUniformLocation(p, "illustrated"), portrait);
				int i = 0;
				for (auto name :
				     {"directionalLights[0].direction", "directionalLights[1].direction",
				      "hemisphereLights[0].direction"})
					vec(p, name, glm::normalize(glm::dmat3(camera) * lights.at(i++)));
			}
			auto mv = camera * part.world;
			matrix(p, "modelMatrix", part.world);
			matrix(p, "modelViewMatrix", mv);
			glm::mat3 normal = glm::transpose(glm::inverse(glm::dmat3(mv)));
			glUniformMatrix3fv(glGetUniformLocation(p, "normalMatrix"), 1, GL_FALSE,
			                   glm::value_ptr(normal));
			if (!view.mode)
			{
				if (part.map)
					glBindTexture(GL_TEXTURE_2D, part.map);
				vec(p, "diffuse", part.color);
				vec(p, "specular", part.specular);
				glUniform1f(glGetUniformLocation(p, "shininess"), part.shine);
			}
			bool lines = view.mode == 2;
			size_t start = lines ? indexCount + 2 * part.first : part.first;
			glDrawElements(lines ? GL_LINES : GL_TRIANGLES, part.count * (lines ? 2 : 1),
			               GL_UNSIGNED_INT, reinterpret_cast<void *>(start * 4));
		}
	}
};

void Character::loadStudy(const std::string &key, double swing)
{
	if (!study || study->key != key)
	{
		study = mksp<Study>();
		study->load(root, key);
	}
	study->swing = swing;
	portraitYaw = study->yaw;
	artOffset = study->offset;
	if (study->extent.x > 0)
		extent = study->extent;
}
void Character::drawStudy(const CharacterView &view, Vec2<int> size, const Matrix &camera,
                          const glm::mat4 &projection, Colour *pixels)
{
	RestoreContext restore;
	if (!study->open() || !study->resize(size, 4))
		throw std::runtime_error("Cannot bind study");
	study->draw(view, portrait, camera, projection);
	if (!study->read(pixels))
		throw std::runtime_error("Study readback failed");
}
} // namespace OpenApoc

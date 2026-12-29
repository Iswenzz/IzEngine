#include "Shapes.hpp"

#include <glm/gtc/constants.hpp>

namespace IzEngine::Assets
{
	static Ref<Mesh> Finish(Ref<Mesh> mesh, const std::string& id, const std::string& name, const std::string& material)
	{
		mesh->Id = id;
		mesh->Name = name;

		SubMesh part;
		part.IndexCount = static_cast<uint32_t>(mesh->Indices.size());
		part.VertexCount = static_cast<uint32_t>(mesh->Vertices.size());
		part.Material = material;
		mesh->Parts.push_back(std::move(part));
		mesh->ComputeBounds();
		return mesh;
	}

	Ref<Mesh> Shapes::Cube(const std::string& id, float size, const std::string& material)
	{
		Ref<Mesh> mesh = Mesh::Create();
		for (int axis = 0; axis < 3; axis++)
		{
			for (const float sign : { -1.0f, 1.0f })
			{
				vec3 normal(0.0f);
				normal[axis] = sign;
				vec3 u(0.0f);
				u[(axis + 1) % 3] = 1.0f;
				const vec3 v = glm::cross(normal, u);
				const auto first = static_cast<uint32_t>(mesh->Vertices.size());

				for (int i = 0; i < 4; i++)
				{
					const float a = i == 1 || i == 2 ? 0.5f : -0.5f;
					const float b = i >= 2 ? 0.5f : -0.5f;
					Vertex vertex;

					vertex.Position = (normal * 0.5f + u * a + v * b) * size;
					vertex.Normal = normal;
					vertex.UV = vec2(a + 0.5f, 0.5f - b);
					mesh->Vertices.push_back(vertex);
				}
				for (const uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u })
					mesh->Indices.push_back(first + i);
			}
		}
		return Finish(std::move(mesh), id, "Cube", material);
	}

	Ref<Mesh> Shapes::Sphere(const std::string& id, float radius, int rings, const std::string& material)
	{
		Ref<Mesh> mesh = Mesh::Create();
		const int around = rings * 2;

		for (int y = 0; y <= rings; y++)
		{
			for (int x = 0; x <= around; x++)
			{
				const float down = static_cast<float>(y) / static_cast<float>(rings);
				const float turn = static_cast<float>(x) / static_cast<float>(around);
				const float theta = down * glm::pi<float>();
				const float phi = turn * glm::two_pi<float>();
				Vertex vertex;

				vertex.Normal =
					vec3(std::sin(theta) * std::cos(phi), std::cos(theta), -std::sin(theta) * std::sin(phi));
				vertex.Position = vertex.Normal * radius;
				vertex.UV = vec2(turn, down);
				mesh->Vertices.push_back(vertex);
			}
		}
		for (int y = 0; y < rings; y++)
		{
			for (int x = 0; x < around; x++)
			{
				const auto a = static_cast<uint32_t>(y * (around + 1) + x);
				const uint32_t b = a + static_cast<uint32_t>(around) + 1;

				if (y > 0)
					mesh->Indices.insert(mesh->Indices.end(), { a, b, a + 1 });
				if (y < rings - 1)
					mesh->Indices.insert(mesh->Indices.end(), { a + 1, b, b + 1 });
			}
		}
		return Finish(std::move(mesh), id, "Sphere", material);
	}

	Ref<Mesh> Shapes::Cylinder(const std::string& id, float size, int around, const std::string& material)
	{
		Ref<Mesh> mesh = Mesh::Create();
		const auto add = [&](const vec3& position, const vec3& normal, const vec2& uv)
		{
			Vertex vertex;
			vertex.Position = position * size;
			vertex.Normal = normal;
			vertex.UV = uv;
			mesh->Vertices.push_back(vertex);
		};
		for (int i = 0; i <= around; i++)
		{
			const float turn = static_cast<float>(i) / static_cast<float>(around);
			const vec3 out(std::cos(turn * glm::two_pi<float>()), 0.0f, -std::sin(turn * glm::two_pi<float>()));

			for (const float side : { -1.0f, 1.0f })
			{
				const vec3 up(0.0f, side, 0.0f);
				add((out + up) * 0.5f, out, vec2(turn, 0.5f - side * 0.5f));
				add((out + up) * 0.5f, up, vec2(out.x, out.z) * 0.5f + 0.5f);
			}
		}
		// Four corners at each turn: the side below, the lid below, the side above and the lid above.
		for (uint32_t i = 0; i < static_cast<uint32_t>(around); i++)
		{
			const uint32_t a = i * 4;
			const uint32_t b = a + 4;
			mesh->Indices.insert(mesh->Indices.end(), { a, b, b + 2, a, b + 2, a + 2 });

			if (i > 0 && b + 4 <= static_cast<uint32_t>(around) * 4)
				mesh->Indices.insert(mesh->Indices.end(), { 3, a + 3, b + 3, 1, b + 1, a + 1 });
		}
		return Finish(std::move(mesh), id, "Cylinder", material);
	}

	// Rises along X, from the ground to its full height.
	Ref<Mesh> Shapes::Ramp(const std::string& id, float size, const std::string& material)
	{
		Ref<Mesh> mesh = Mesh::Create();
		const auto face = [&](std::initializer_list<vec3> corners, int across, int up)
		{
			const vec3* corner = corners.begin();
			const vec3 normal = glm::normalize(glm::cross(corner[1] - corner[0], corner[2] - corner[0]));
			const auto first = static_cast<uint32_t>(mesh->Vertices.size());

			for (const vec3& position : corners)
			{
				Vertex vertex;
				vertex.Position = position * size;
				vertex.Normal = normal;
				vertex.UV = vec2(position[across] + 0.5f, 0.5f - position[up]);
				mesh->Vertices.push_back(vertex);
			}
			for (uint32_t i = 2; i < corners.size(); i++)
				mesh->Indices.insert(mesh->Indices.end(), { first, first + i - 1, first + i });
		};
		constexpr float h = 0.5f;
		const vec3 low[] = { { -h, -h, -h }, { -h, -h, h } };
		const vec3 back[] = { { h, -h, -h }, { h, -h, h } };
		const vec3 high[] = { { h, h, -h }, { h, h, h } };

		face({ low[1], high[1], high[0], low[0] }, 0, 2);
		face({ low[0], back[0], back[1], low[1] }, 0, 2);
		face({ back[1], back[0], high[0], high[1] }, 2, 1);
		face({ low[1], back[1], high[1] }, 0, 1);
		face({ low[0], high[0], back[0] }, 0, 1);
		return Finish(std::move(mesh), id, "Ramp", material);
	}

	Ref<Mesh> Shapes::Plane(const std::string& id, float size, const std::string& material)
	{
		Ref<Mesh> mesh = Mesh::Create();
		for (int i = 0; i < 4; i++)
		{
			const float a = i == 1 || i == 2 ? 0.5f : -0.5f;
			const float b = i >= 2 ? -0.5f : 0.5f;
			Vertex vertex;

			vertex.Position = vec3(a, 0.0f, b) * size;
			vertex.UV = vec2(a + 0.5f, b + 0.5f);
			mesh->Vertices.push_back(vertex);
		}
		mesh->Indices = { 0, 1, 2, 0, 2, 3 };
		return Finish(std::move(mesh), id, "Plane", material);
	}

	// What every scene has without a file: the shapes, and materials for a first level. Those that are there stay.
	void Shapes::AddTo(Library& library)
	{
		const std::string prefix = Prefix;
		const auto add = [&](const std::string& name, const vec3& color, Pick shader)
		{
			const Ref<Material> made = Material::Create();
			made->Id = prefix + name;
			made->Name = name;
			made->Color = vec4(color, 1.0f);
			made->Shader = std::move(shader);
			if (!library.Contains(made->Id))
				library.Add(made);
		};
		const auto put = [&](const Ref<Mesh>& mesh)
		{
			if (!library.Contains(mesh->Id))
				library.Add(mesh);
		};
		add("Default", vec3(0.72f), {});
		add("Grid", vec3(0.3f, 0.3f, 0.31f), { "Grid" });
		add("Grid Light", vec3(0.52f, 0.53f, 0.55f), { "Grid", { { "Squares", 0.06f }, { "Lines", 0.5f } } });
		add("Cyan", vec3(0.08f, 0.62f, 0.75f), {});

		const std::string material = prefix + "Default";
		put(Cube(prefix + "Cube", 1.0f, material));
		put(Sphere(prefix + "Sphere", 0.5f, 32, material));
		put(Cylinder(prefix + "Cylinder", 1.0f, 48, material));
		put(Ramp(prefix + "Ramp", 1.0f, material));
		put(Plane(prefix + "Plane", 1.0f, material));
	}
}

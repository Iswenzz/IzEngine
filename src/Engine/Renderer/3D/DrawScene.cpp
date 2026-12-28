#include "DrawScene.hpp"

#include <glm/gtc/quaternion.hpp>

namespace IzEngine::Render
{
	Frustum Frustum::FromMatrix(const mat4& m)
	{
		const mat4 rows = glm::transpose(m);
		Frustum frustum;

		frustum.Planes[0] = rows[3] + rows[0];
		frustum.Planes[1] = rows[3] - rows[0];
		frustum.Planes[2] = rows[3] + rows[1];
		frustum.Planes[3] = rows[3] - rows[1];
		frustum.Planes[4] = rows[2];
		frustum.Planes[5] = rows[3] - rows[2];
		return frustum;
	}

	bool Frustum::Holds(const Assets::Bounds& box) const
	{
		const vec3 center = (box.Min + box.Max) * 0.5f;
		const vec3 half = (box.Max - box.Min) * 0.5f;

		for (int i = 0; i < Count; i++)
		{
			const vec3 normal = vec3(Planes[i]);
			if (glm::dot(normal, center) + glm::dot(glm::abs(normal), half) + Planes[i].w < 0.0f)
				return false;
		}
		return true;
	}

	static vec4 Sample(const Assets::Channel& channel, float time)
	{
		const auto after = std::ranges::upper_bound(channel.Times, time);
		if (after == channel.Times.begin())
			return channel.Values.front();
		if (after == channel.Times.end())
			return channel.Values.back();

		const auto index = static_cast<size_t>(after - channel.Times.begin()) - 1;
		const vec4& a = channel.Values[index];

		if (channel.Step)
			return a;

		const vec4& b = channel.Values[index + 1];
		const float part =
			(time - channel.Times[index]) / std::max(channel.Times[index + 1] - channel.Times[index], 1e-6f);

		if (channel.Track != Assets::Track::Rotation)
			return glm::mix(a, b, part);

		const glm::quat turned = glm::slerp(glm::quat(a.w, a.x, a.y, a.z), glm::quat(b.w, b.x, b.y, b.z), part);
		return { turned.x, turned.y, turned.z, turned.w };
	}

	void Animator::Pose(const Assets::Mesh& mesh, int animation, float time, std::vector<mat4>& pose)
	{
		std::vector<Assets::Pose> local(mesh.Nodes.size());
		for (size_t i = 0; i < mesh.Nodes.size(); i++)
			local[i] = mesh.Nodes[i].Bind;
		if (animation >= 0 && animation < static_cast<int>(mesh.Animations.size()))
		{
			const Assets::Animation& playing = mesh.Animations[animation];
			if (playing.Duration > 0.0f)
				time = playing.Loop ? time - std::floor(time / playing.Duration) * playing.Duration
									: std::clamp(time, 0.0f, playing.Duration);

			for (const Assets::Channel& channel : playing.Channels)
			{
				if (channel.Times.empty())
					continue;

				const vec4 value = Sample(channel, time);
				Assets::Pose& target = local[channel.Node];

				if (channel.Track == Assets::Track::Position)
					target.Position = vec3(value);
				else if (channel.Track == Assets::Track::Scale)
					target.Scale = vec3(value);
				else
					target.Rotation = glm::normalize(glm::quat(value.w, value.x, value.y, value.z));
			}
		}
		std::vector<mat4> world(mesh.Nodes.size());
		pose.resize(mesh.Nodes.size());
		for (size_t i = 0; i < mesh.Nodes.size(); i++)
		{
			const World::Transform place = { local[i].Position, local[i].Rotation, local[i].Scale };

			// Parents come before their children; Validate made sure of it.
			world[i] = mesh.Nodes[i].Parent >= 0 ? world[mesh.Nodes[i].Parent] * place.Matrix() : place.Matrix();
			pose[i] = world[i] * mesh.Nodes[i].Inverse;
		}
	}

	void Animator::Bend(const Assets::Mesh& mesh, const std::vector<mat4>& pose, std::vector<Assets::Vertex>& vertices)
	{
		vertices = mesh.Vertices;
		for (size_t i = 0; i < mesh.Skin.size(); i++)
		{
			const Assets::VertexSkin& skin = mesh.Skin[i];
			mat4 matrix(0.0f);
			float total = 0.0f;

			for (size_t j = 0; j < 4; j++)
			{
				if (skin.Weights[j] <= 0.0f)
					continue;

				matrix += pose[skin.Nodes[j]] * skin.Weights[j];
				total += skin.Weights[j];
			}
			if (total <= 0.0f)
				continue;

			matrix /= total;
			vertices[i].Position = vec3(matrix * vec4(vertices[i].Position, 1.0f));
			vertices[i].Normal = mat3(matrix) * vertices[i].Normal;
		}
	}

	void Animator::Rest(const Assets::Mesh& mesh, std::vector<Assets::Vertex>& vertices)
	{
		std::vector<mat4> pose;
		Pose(mesh, -1, 0.0f, pose);
		Bend(mesh, pose, vertices);

		for (const Assets::SubMesh& part : mesh.Parts)
		{
			if (part.Skinned || part.Node < 0)
				continue;

			for (uint32_t i = part.FirstVertex; i < part.FirstVertex + part.VertexCount; i++)
			{
				vertices[i].Position = vec3(pose[part.Node] * vec4(vertices[i].Position, 1.0f));
				vertices[i].Normal = mat3(pose[part.Node]) * vertices[i].Normal;
			}
		}
		for (Assets::Vertex& vertex : vertices)
		{
			if (const float length = glm::length(vertex.Normal); length > 1e-20f)
				vertex.Normal /= length;
		}
	}

	// Time is kept in the component, so a scene looks the same at the same time.
	void Animator::Advance(World::Scene& scene, float seconds)
	{
		for (World::Component* component : scene.Of(World::MeshComponent::TypeName))
		{
			auto* mesh = static_cast<World::MeshComponent*>(component->Object());
			if (mesh->Playing && mesh->Enabled)
				mesh->Time += seconds * mesh->Speed;
		}
	}

	void DrawScene::Clear()
	{
		*this = {};
	}

	const Drawable* DrawScene::Find(World::EntityId id) const
	{
		const auto it = ByEntity.find(id);
		return it != ByEntity.end() ? &Drawables[it->second] : nullptr;
	}

	void DrawScene::Place(Drawable& drawable) const
	{
		drawable.World = drawable.Entity->World();
		drawable.Shown = drawable.Entity->IsShown();
		drawable.Mirrored = glm::determinant(mat3(drawable.World)) < 0.0f;

		Assets::Bounds box = drawable.Mesh->Box;
		if (!drawable.Pose.empty())
		{
			box = {};
			for (const Assets::SubMesh& part : drawable.Mesh->Parts)
			{
				if (part.Skinned)
				{
					for (const mat4& pose : drawable.Pose)
						Assets::BoundsMath::Add(box, Assets::BoundsMath::Transform(part.Box, pose));
				}
				else
					Assets::BoundsMath::Add(box,
						part.Node >= 0 ? Assets::BoundsMath::Transform(part.Box, drawable.Pose[part.Node]) : part.Box);
			}
		}
		drawable.Box = Assets::BoundsMath::Transform(box, drawable.World);
	}

	struct BatchKey
	{
		const void* Mesh;
		const void* Material;
		const void* Own;
		uint32_t Part;
		bool Mirrored;

		bool operator==(const BatchKey&) const = default;
	};

	struct BatchHash
	{
		size_t operator()(const BatchKey& key) const
		{
			size_t hash = std::hash<const void*>()(key.Mesh);
			for (const size_t more : { std::hash<const void*>()(key.Material), std::hash<const void*>()(key.Own),
					 static_cast<size_t>(key.Part) * 2 + key.Mirrored })
				hash = hash * 0x9E3779B97F4A7C15ull + more;
			return hash;
		}
	};

	static BatchTraits TraitsOf(const Assets::Material& look, bool baked)
	{
		BatchTraits traits;
		traits.Cutout = look.AlphaCutoff > 0.0f;
		traits.Terrain = look.Shading == static_cast<int>(Assets::Shading::Terrain);
		traits.Transparent = look.Blending != static_cast<int>(Assets::Blending::Opaque) && !traits.Terrain;
		traits.Lit = !baked && look.Shading != static_cast<int>(Assets::Shading::Baked)
			&& look.Shading != static_cast<int>(Assets::Shading::Unlit);
		traits.Decal = look.Decal;
		traits.CastShadow = look.CastShadow;
		traits.Sort = look.Decal ? look.Sort : 0;
		traits.Look = look.Shader;
		traits.Lighting = look.Lighting;
		return traits;
	}

	bool DrawScene::IsRegrouped() const
	{
		return std::ranges::any_of(Batches,
			[&](const Batch& batch)
			{
				const BatchTraits& traits = batch;
				return traits != TraitsOf(*batch.Material, Drawables[batch.Drawables.front()].Bake != nullptr);
			});
	}

	void DrawScene::Rebuild(World::Scene& scene)
	{
		static std::atomic<uint32_t> editions = 0;
		Edition = ++editions;
		Drawables.clear();
		Batches.clear();
		ByEntity.clear();
		Box = {};
		AnyLit = false;

		const Ref<Assets::Material> plain = Assets::Material::Create();
		std::unordered_map<std::string, Ref<Assets::Material>> materials;
		const auto material = [&](const std::string& id) -> const Ref<Assets::Material>&
		{
			const auto [it, added] = materials.try_emplace(id);
			if (added)
			{
				it->second = scene.Library.FindMaterial(id);
				if (!it->second)
					it->second = plain;
			}
			return it->second;
		};

		std::unordered_map<BatchKey, uint32_t, BatchHash> known;
		std::unordered_map<const Assets::Material*, uint32_t> looks;
		const auto add = [&](World::Component& component, const std::string& meshId, const std::string& materialId)
		{
			const Ref<Assets::Mesh> mesh = scene.Library.FindMesh(meshId);
			if (!mesh || !component.Enabled || mesh->Parts.empty())
				return;

			Drawable drawable;
			drawable.Entity = component.Owner;
			drawable.Id = component.Owner->Id;
			drawable.Mesh = mesh;
			drawable.Component = dynamic_cast<World::MeshComponent*>(&component);
			drawable.Collision = dynamic_cast<World::CollisionComponent*>(&component) != nullptr;

			if (drawable.Component)
			{
				drawable.Sky = drawable.Component->Sky;
				drawable.CastShadow = drawable.Component->CastShadow && !drawable.Sky;

				if (const Ref<Assets::Bake> bake = scene.Library.FindBake(drawable.Component->Bake);
					bake && bake->Colors.size() == mesh->Vertices.size())
					drawable.Bake = bake;
			}
			else if (const auto* terrain = dynamic_cast<World::TerrainComponent*>(&component))
				drawable.CastShadow = terrain->CastShadow;

			Place(drawable);
			drawable.Before = drawable.World;

			const auto index = static_cast<uint32_t>(Drawables.size());
			const bool alone = drawable.Bake || !mesh->Skin.empty();

			for (uint32_t part = 0; part < mesh->Parts.size(); part++)
			{
				const Ref<Assets::Material>& look =
					material(materialId.empty() ? mesh->Parts[part].Material : materialId);
				const BatchKey key = { mesh.get(), look.get(),
					alone || drawable.Sky || drawable.Collision ? &component : nullptr, part, drawable.Mirrored };
				const auto [it, fresh] = known.try_emplace(key, static_cast<uint32_t>(Batches.size()));

				if (fresh)
				{
					Batch batch;
					batch.Mesh = mesh;
					batch.Material = look;
					batch.Part = part;
					batch.Mirrored = drawable.Mirrored;
					static_cast<BatchTraits&>(batch) = TraitsOf(*look, drawable.Bake != nullptr);
					batch.Sky = drawable.Sky;
					batch.Collision = drawable.Collision;
					batch.Order = static_cast<uint32_t>(Batches.size());
					batch.Kind = looks.try_emplace(look.get(), static_cast<uint32_t>(looks.size())).first->second;
					Batches.push_back(std::move(batch));
				}
				Batches[it->second].Drawables.push_back(index);
				AnyLit |= Batches[it->second].Lit && !drawable.Sky && !drawable.Collision;
			}
			if (!drawable.Sky && !drawable.Collision)
				Assets::BoundsMath::Add(Box, drawable.Box);
			if (!drawable.Collision)
				ByEntity.try_emplace(drawable.Id, index);
			Drawables.push_back(std::move(drawable));
		};

		for (World::Component* component : scene.Of(World::MeshComponent::TypeName))
		{
			const auto* mesh = static_cast<World::MeshComponent*>(component->Object());
			add(*component, mesh->Mesh, mesh->Material);
		}
		for (World::Component* component : scene.Of(World::TerrainComponent::TypeName))
			add(*component, static_cast<World::TerrainComponent*>(component->Object())->Mesh, {});

		for (World::Component* component : scene.Of(World::CollisionComponent::TypeName))
			add(*component, static_cast<World::CollisionComponent*>(component->Object())->Mesh, {});

		// Counted, since the games' own numbers leave gaps: each layer lifts a decal off its wall.
		std::set<int> layers;
		for (const Batch& batch : Batches)
		{
			if (batch.Decal)
				layers.insert(batch.Sort);
		}
		for (Batch& batch : Batches)
		{
			if (batch.Decal)
				batch.Layer = static_cast<int>(std::distance(layers.begin(), layers.find(batch.Sort)));
		}
		// Neighbours share their material and mesh. Decals keep the order of their layers: the bias alone cannot
		// tell more than sixteen apart.
		std::ranges::stable_sort(Batches,
			[](const Batch& a, const Batch& b) {
				return std::tuple(a.Terrain, a.Layer, a.Cutout, a.Kind)
					< std::tuple(b.Terrain, b.Layer, b.Cutout, b.Kind);
			});
	}

	void DrawScene::Animate()
	{
		for (Drawable& drawable : Drawables)
		{
			const bool still = drawable.Mesh->Animations.empty();
			if (!drawable.Component || drawable.Mesh->Nodes.empty() || (still && drawable.Mesh->Skin.empty()))
				continue;

			drawable.PoseBefore = drawable.Pose;
			if ((still || drawable.PosedAt == drawable.Component->Time) && !drawable.Pose.empty())
				continue;

			drawable.PosedAt = drawable.Component->Time;
			Revision++;
			Animator::Pose(*drawable.Mesh, drawable.Component->Animation, drawable.Component->Time, drawable.Pose);

			if (drawable.PoseBefore.empty())
				drawable.PoseBefore = drawable.Pose;
			if (!drawable.Mesh->Skin.empty())
				Animator::Bend(*drawable.Mesh, drawable.Pose, drawable.Bent);
			Place(drawable);
		}
	}

	void DrawScene::Sync(World::Scene& scene)
	{
		for (Drawable& drawable : Drawables)
			drawable.Before = drawable.World;

		const bool edited = Values != scene.Values();
		if (edited)
			Revision++;

		Values = scene.Values();
		if (Source != scene.Serial || Structure != scene.Structure() || LibraryVersion != scene.Library.Version()
			|| (edited && IsRegrouped()))
		{
			Revision++;
			Source = scene.Serial;
			Structure = scene.Structure();
			LibraryVersion = scene.Library.Version();
			Movement = scene.Movement();
			Rebuild(scene);
		}
		else if (Movement != scene.Movement())
		{
			Movement = scene.Movement();
			bool turned = false;
			bool moved = false;

			for (Drawable& drawable : Drawables)
			{
				if (drawable.World == drawable.Entity->World() && drawable.Shown == drawable.Entity->IsShown())
					continue;

				const bool mirrored = drawable.Mirrored;
				Place(drawable);
				turned |= mirrored != drawable.Mirrored;
				moved = true;
			}
			Revision += moved;
			// Mirrored placements are grouped apart, since their triangles turn the other way.
			if (turned)
				Rebuild(scene);
		}
		Animate();
	}
}

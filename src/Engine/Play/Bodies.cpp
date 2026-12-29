#include "Bodies.hpp"

namespace IzEngine::Play
{
	using Physics::Motion;
	using World::BodyMotion;
	using World::Entity;
	using World::EntityId;

	struct BodyWish
	{
		const Entity* Owner = nullptr;
		const World::BodyComponent* Body = nullptr;
		ShapeWish Shape;
		Motion Moves = Motion::Static;
	};

	// Whether something above it moves, and takes it along.
	static bool IsCarried(const Entity& entity)
	{
		for (const Entity* above = entity.Parent(); above; above = above->Parent())
		{
			const auto* body = above->Get<World::BodyComponent>();
			if (above->Get<World::CharacterComponent>()
				|| (body && body->Motion != static_cast<int>(BodyMotion::Static)))
				return true;
		}
		return false;
	}

	static void Wish(const World::Component& component, const std::string& mesh, const std::string& material,
		const World::Scene& scene, std::vector<BodyWish>& wishes)
	{
		const Entity& entity = *component.Owner;
		const auto* body = entity.Get<World::BodyComponent>();
		const bool collision = component.Type() == World::CollisionComponent::TypeName;

		if (!component.Enabled || (!collision && !entity.IsShown()) || entity.Get<World::CharacterComponent>()
			|| (body && body->Motion == static_cast<int>(BodyMotion::None)) || (!body && IsCarried(entity)))
			return;

		BodyWish wish;
		wish.Owner = &entity;
		wish.Body = body;
		wish.Moves = body ? static_cast<Motion>(body->Motion) : Motion::Static;
		wish.Shape.Mesh = scene.Library.FindMesh(mesh);
		wish.Shape.Material = material;
		wish.Shape.Scale = World::Transform::FromMatrix(entity.World()).Scale;

		// What is hollow has no inside to fall with or to be in. What is carried may be made of triangles.
		const bool triangles = body && body->Shape == static_cast<int>(World::BodyShape::Mesh);
		wish.Shape.Falls =
			wish.Moves == Motion::Dynamic || (body && body->Trigger) || (wish.Moves == Motion::Kinematic && !triangles);

		if (body)
		{
			wish.Shape.Shape = static_cast<World::BodyShape>(body->Shape);
			wish.Shape.Size = body->Size;
		}
		if (wish.Shape.Mesh || wish.Shape.Size != vec3(0.0f))
			wishes.push_back(std::move(wish));
	}

	// Another number once the entity is solid in another way.
	static size_t MakeOf(const Entity& entity)
	{
		size_t make = IsCarried(entity) ? 1 : 0;
		const auto add = [&](size_t value) { make = make * 1000003 + value; };
		for (const World::ComponentPtr& component : entity.Components())
		{
			const std::string type = component->Type();
			if (type != World::MeshComponent::TypeName && type != World::TerrainComponent::TypeName
				&& type != World::CollisionComponent::TypeName && type != World::BodyComponent::TypeName)
				continue;

			add(std::hash<const void*>()(component.get()));
			add(component->Version);
			add(component->Enabled ? 1 : 2);
		}
		return make;
	}

	static std::vector<BodyWish> WishesOf(const World::Scene& scene,
		const std::unordered_map<EntityId, KnownBody>& known)
	{
		std::vector<BodyWish> wishes;
		const auto each = [&]<typename T>(const std::function<void(const World::Component&, const T&)>& visit)
		{
			for (const World::Component* component : scene.Of(T::TypeName))
			{
				if (!known.contains(component->Owner->Id))
					visit(*component, *static_cast<const T*>(component->Object()));
			}
		};
		each.operator()<World::MeshComponent>(
			[&](const World::Component& component, const World::MeshComponent& mesh)
			{
				if (!mesh.Sky)
					Wish(component, mesh.Mesh, mesh.Material, scene, wishes);
			});
		each.operator()<World::TerrainComponent>(
			[&](const World::Component& component, const World::TerrainComponent& terrain)
			{ Wish(component, terrain.Mesh, {}, scene, wishes); });
		each.operator()<World::CollisionComponent>(
			[&](const World::Component& component, const World::CollisionComponent& collision)
			{ Wish(component, collision.Mesh, {}, scene, wishes); });
		each.operator()<World::BodyComponent>(
			[&](const World::Component& component, const World::BodyComponent&)
			{
				const Entity& entity = *component.Owner;
				if (!entity.Get<World::MeshComponent>() && !entity.Get<World::TerrainComponent>()
					&& !entity.Get<World::CollisionComponent>())
					Wish(component, {}, {}, scene, wishes);
			});
		return wishes;
	}

	void Bodies::Begin(Game& game)
	{
		Take(game);
	}

	// What came into the scene gets a body, and that of what has gone is taken away. What got another component begins
	// again with it.
	void Bodies::Take(Game& game)
	{
		const World::Scene& scene = game.Scene();
		if (!game.Space || Structure == scene.Structure())
			return;

		Structure = scene.Structure();
		std::erase_if(Known,
			[&](const auto& entry)
			{
				const Entity* entity = scene.Find(entry.first);
				if (entity && MakeOf(*entity) == entry.second.Make)
					return false;
				for (const Physics::BodyId body : entry.second.Bodies)
					game.Space->Remove(body);
				return true;
			});
		std::erase_if(Moving, [&](const MovingBody& body) { return !Known.contains(body.Entity); });

		const std::vector<BodyWish> wishes = WishesOf(scene, Known);
		std::vector<ShapeWish> shapes;
		for (const BodyWish& wish : wishes)
			shapes.push_back(wish.Shape);
		game.Options().Shapes->Prepare(shapes, scene.Library, *game.Solver());

		std::vector<Physics::BodyDesc> descs;
		std::vector<const BodyWish*> of;
		for (const BodyWish& wish : wishes)
		{
			Physics::BodyDesc desc;
			desc.Shape = game.Options().Shapes->Find(wish.Shape, *game.Solver());
			if (!desc.Shape)
				continue;

			const World::Transform place = World::Transform::FromMatrix(wish.Owner->World());
			desc.At = { place.Position, place.Rotation };
			desc.Scale = ShapeStore::ScaleOf(wish.Shape);
			desc.Motion = wish.Moves;
			desc.Owner = wish.Owner->Id;

			if (wish.Body)
			{
				desc.Mass = wish.Body->Mass;
				desc.Friction = wish.Body->Friction;
				desc.Bounce = wish.Body->Bounce;
				desc.Trigger = wish.Body->Trigger;
			}
			descs.push_back(desc);
			of.push_back(&wish);
		}
		const std::vector<Physics::BodyId> made = game.Space->Add(descs);
		for (size_t i = 0; i < made.size(); i++)
		{
			if (made[i] == Physics::NoBody)
				continue;

			KnownBody& known = Known[descs[i].Owner];
			known.Bodies.push_back(made[i]);
			known.Make = MakeOf(*of[i]->Owner);
			if (descs[i].Motion != Motion::Static)
				Moving.push_back(
					{ descs[i].Owner, made[i], descs[i].Motion, of[i]->Shape.Scale, descs[i].At, descs[i].At });
		}
	}

	void Bodies::Step(Game& game, float delta)
	{
		if (!game.Space)
			return;

		Take(game);
		for (const MovingBody& body : Moving)
		{
			if (body.Motion != Motion::Kinematic)
				continue;

			const World::Transform place = World::Transform::FromMatrix(game.Scene().Find(body.Entity)->World());
			game.Space->Carry(body.Body, { place.Position, place.Rotation }, delta);
		}
		game.Space->Step(delta);

		for (MovingBody& body : Moving)
		{
			if (body.Motion != Motion::Dynamic)
				continue;

			body.Before = body.Now;
			body.Now = game.Space->Where(body.Body);
			body.Moves |= body.Before.Position != body.Now.Position || body.Before.Rotation != body.Now.Rotation;
		}
	}

	void Bodies::Frame(Game& game, float delta)
	{
		for (MovingBody& body : Moving)
		{
			Entity* entity = body.Moves ? game.Scene().Find(body.Entity) : nullptr;
			if (!entity)
				continue;

			World::Transform place;
			place.Position = glm::mix(body.Before.Position, body.Now.Position, game.Blend());
			place.Rotation = glm::slerp(body.Before.Rotation, body.Now.Rotation, game.Blend());
			place.Scale = body.Scale;
			entity->Parent() ? entity->SetWorld(place.Matrix()) : entity->SetLocal(place);

			// Once more after it came to rest, for the picture that was still on its way there.
			body.Moves = body.Before.Position != body.Now.Position || body.Before.Rotation != body.Now.Rotation;
		}
	}

	Physics::BodyId Bodies::Find(EntityId entity) const
	{
		const auto it = Known.find(entity);
		return it != Known.end() ? it->second.Bodies.front() : Physics::NoBody;
	}

	void Bodies::Place(Game& game, EntityId entity, const Physics::BodyState& at)
	{
		const auto it = Known.find(entity);
		if (it == Known.end())
			return;

		for (const Physics::BodyId body : it->second.Bodies)
			game.Space->Place(body, at);
		for (MovingBody& body : Moving)
		{
			if (body.Entity == entity)
				body.Before = body.Now = at;
		}
	}

	size_t Bodies::Count() const
	{
		return Known.size();
	}
}

#pragma once
#include "Engine/Core/Base/Ref.hpp"
#include "Engine/Core/Math/Math.hpp"

#include <glm/gtc/quaternion.hpp>

namespace IzEngine::Physics
{
	using BodyId = uint32_t;
	constexpr BodyId NoBody = UINT32_MAX;

	enum class ShapeKind : int
	{
		Box,
		Sphere,
		Capsule,
		Cylinder,
		Hull, // The smallest shape without a dent around the points.
		Mesh, // Triangles as they are. Nothing made of them can fall.
	};

	struct ShapeDesc
	{
		ShapeKind Kind = ShapeKind::Box;
		vec3 Center = vec3(0.0f);
		vec3 Size = vec3(1.0f); // From side to side, for the kinds without points.
		std::span<const vec3> Points;
		std::span<const uint32_t> Indices; // Three for each triangle of a mesh.
	};

	// Built once, and shared by every body that has it.
	class API Shape
	{
	public:
		virtual ~Shape() = default;
	};

	enum class Motion : int
	{
		Static,
		Dynamic,   // Falls, and is pushed around.
		Kinematic, // Goes where it is told and pushes what is in the way.
	};

	struct BodyState
	{
		vec3 Position = vec3(0.0f);
		glm::quat Rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
	};

	struct BodyDesc
	{
		Ref<Physics::Shape> Shape;
		BodyState At;
		vec3 Scale = vec3(1.0f);
		Physics::Motion Motion = Physics::Motion::Static;
		float Mass = 0.0f; // In kilograms, zero for as much as its size says.
		float Friction = 0.5f;
		float Bounce = 0.0f;
		bool Trigger = false; // Stops nothing, and is told of what comes into it.
		uint64_t Owner = 0;	  // Told by whatever hits it.
	};

	struct RayHit
	{
		float Distance = 0.0f;
		vec3 Position = vec3(0.0f);
		vec3 Normal = vec3(0.0f);
		BodyId Body = NoBody;
		uint64_t Owner = 0;
	};

	// Something solid that a shape reaches into.
	struct Overlap
	{
		BodyId Body = NoBody;
		uint64_t Owner = 0;
		vec3 Position = vec3(0.0f); // On the solid thing.
		vec3 Normal = vec3(0.0f);	// The way out of it.
		float Depth = 0.0f;
		vec3 Velocity = vec3(0.0f); // Of that place, if it moves.
	};

	// Two owners that met, or that parted again.
	struct Touch
	{
		uint64_t A = 0;
		uint64_t B = 0;
		vec3 Position = vec3(0.0f);
		vec3 Normal = vec3(0.0f); // From A to B.
		float Speed = 0.0f;		  // They ran into each other with.
		bool Begins = true;
	};

	struct WalkerDesc
	{
		float Radius = 0.35f;
		float Height = 1.8f;
		float MaxSlope = 50.0f;
		float StepHeight = 0.4f;
		float Mass = 80.0f;
		float Strength = 1000.0f; // The force it pushes bodies with, in newtons.
		uint64_t Owner = 0;
	};

	// An upright capsule that slides along walls, climbs steps and stays on the ground. Its place is where its feet are.
	class API Walker
	{
	public:
		virtual ~Walker() = default;
		virtual void Move(const vec3& velocity, float delta) = 0;
		virtual vec3 Position() const = 0;
		virtual void Place(const vec3& position) = 0;
		virtual vec3 Velocity() const = 0; // What walls and ceilings have left of it.
		virtual bool IsOnGround() const = 0;
		virtual vec3 GroundVelocity() const = 0;
		virtual bool SetHeight(float height) = 0; // False where there is no room for it.
	};

	struct SpaceDesc
	{
		uint32_t MostBodies = 65536;
		vec3 Gravity = vec3(0.0f, -9.81f, 0.0f);
	};

	class API Space
	{
	public:
		virtual ~Space() = default;
		virtual std::vector<BodyId> Add(std::span<const BodyDesc> bodies) = 0; // NoBody for one that cannot be.
		virtual void Remove(BodyId body) = 0;
		virtual BodyState Where(BodyId body) const = 0;
		virtual bool IsAwake(BodyId body) const = 0;
		virtual void Place(BodyId body, const BodyState& at) = 0;
		virtual void Carry(BodyId body, const BodyState& to, float delta) = 0; // A kinematic one, over the next step.
		virtual vec3 Velocity(BodyId body) const = 0;
		virtual void SetVelocity(BodyId body, const vec3& velocity) = 0;
		virtual void Push(BodyId body, const vec3& impulse) = 0;
		virtual void Step(float delta) = 0;
		virtual std::vector<Touch> Touches() = 0; // Since the last time it was asked.
		virtual std::optional<RayHit> Trace(const vec3& from, const vec3& to, uint64_t ignored = 0) const = 0;
		virtual std::vector<Overlap> Overlaps(const Shape& shape, const BodyState& at, uint64_t ignored = 0) const = 0;
		virtual bool HasRoom(const WalkerDesc& desc, const vec3& position) const = 0; // To stand there.
		virtual Scope<Physics::Walker> Walk(const WalkerDesc& desc, const vec3& position) = 0;
	};

	// A physics library under a name. The newest of a name is taken.
	struct Solver
	{
		std::string Name;
		std::string Help;
		std::function<Ref<Shape>(const ShapeDesc& desc, std::string& error)> Build; // From any thread.
		std::function<Scope<Space>(const SpaceDesc& desc)> Create;
	};

	class API Solvers
	{
	public:
		static const Solver* Find(const std::string& name = {}); // The newest of all without a name.
		static std::vector<std::string> Names();
	};
}

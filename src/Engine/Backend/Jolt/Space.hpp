#pragma once
#include "Base.hpp"

#include "Engine/Physics/Physics.hpp"

#include <Jolt/Physics/Collision/ContactListener.h>

#include <unordered_set>

namespace IzEngine::Physics
{
	class JoltShape : public Shape
	{
	public:
		JPH::ShapeRefC Made;

		static void Prepare();
		static Ref<Shape> Build(const ShapeDesc& desc, std::string& error);
	};

	// What stands still is only ever met by what moves.
	class JoltLayers : public JPH::BroadPhaseLayerInterface,
					   public JPH::ObjectVsBroadPhaseLayerFilter,
					   public JPH::ObjectLayerPairFilter
	{
	public:
		static constexpr JPH::ObjectLayer Still = 0;
		static constexpr JPH::ObjectLayer Moving = 1;

		JPH::uint GetNumBroadPhaseLayers() const override;
		JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override;
		bool ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const override;
		bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override;
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
		const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const override;
#endif
	};

	using BodyPair = std::pair<uint64_t, uint64_t>; // The lower first.

	// Bodies may touch in many places, and an owner may have many bodies. Only the first and the last one count.
	class JoltTouches : public JPH::ContactListener
	{
	public:
		void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold,
			JPH::ContactSettings& settings) override;
		void OnContactRemoved(const JPH::SubShapeIDPair& pair) override;

		void Meet(const BodyPair& bodies, Touch touch);
		void Part(const BodyPair& bodies);
		void Settle(const JPH::BodyInterface& bodies);
		std::vector<Touch> Take();

	private:
		struct Contact
		{
			BodyPair Owners;
			int Count = 0;
		};

		std::mutex Guard; // Bodies meet on many threads.
		std::map<BodyPair, Contact> Contacts;
		std::set<BodyPair> Quiet; // Jolt forgets the contacts of what falls asleep, which still lies where it was.
		std::map<BodyPair, int> Owners;
		std::vector<Touch> Fresh;

		void End(std::map<BodyPair, Contact>::iterator contact);
	};

	class JoltSpace : public Space
	{
	public:
		explicit JoltSpace(const SpaceDesc& desc);
		~JoltSpace() override;

		static Scope<Space> Create(const SpaceDesc& desc);

		std::vector<BodyId> Add(std::span<const BodyDesc> bodies) override;
		void Remove(BodyId body) override;
		BodyState Where(BodyId body) const override;
		bool IsAwake(BodyId body) const override;
		void Place(BodyId body, const BodyState& at) override;
		void Carry(BodyId body, const BodyState& to, float delta) override;
		vec3 Velocity(BodyId body) const override;
		void SetVelocity(BodyId body, const vec3& velocity) override;
		void Push(BodyId body, const vec3& impulse) override;
		void Step(float delta) override;
		std::vector<Touch> Touches() override;
		std::optional<RayHit> Trace(const vec3& from, const vec3& to, uint64_t ignored) const override;
		std::vector<Overlap> Overlaps(const Shape& shape, const BodyState& at, uint64_t ignored) const override;
		bool HasRoom(const WalkerDesc& desc, const vec3& position) const override;
		Scope<Physics::Walker> Walk(const WalkerDesc& desc, const vec3& position) override;

	private:
		friend class JoltWalker;

		JoltLayers Layers;
		JoltTouches Met;
		JPH::PhysicsSystem System;
		JPH::TempAllocatorImplWithMallocFallback Scratch;
		Ref<JPH::JobSystem> Threads;
		std::unordered_set<BodyId> Bodies;
	};
}

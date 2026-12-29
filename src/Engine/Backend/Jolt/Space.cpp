#include "Space.hpp"

#include "Convert.hpp"
#include "Walker.hpp"

#include "Engine/Core/Base/Log.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/ScaledShape.h>

namespace IzEngine::Physics
{
	constexpr float Density = 100.0f; // Kilograms in a cubic metre: a crate that can still be pushed.
	constexpr size_t ScratchBytes = 16 * 1024 * 1024;

	JPH::uint JoltLayers::GetNumBroadPhaseLayers() const
	{
		return 2;
	}

	JPH::BroadPhaseLayer JoltLayers::GetBroadPhaseLayer(JPH::ObjectLayer layer) const
	{
		return JPH::BroadPhaseLayer(static_cast<JPH::BroadPhaseLayer::Type>(layer));
	}

	bool JoltLayers::ShouldCollide(JPH::ObjectLayer a, JPH::BroadPhaseLayer b) const
	{
		return a == Moving || b == GetBroadPhaseLayer(Moving);
	}

	bool JoltLayers::ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const
	{
		return a == Moving || b == Moving;
	}

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
	const char* JoltLayers::GetBroadPhaseLayerName(JPH::BroadPhaseLayer layer) const
	{
		return layer == GetBroadPhaseLayer(Moving) ? "Moving" : "Still";
	}
#endif

	// Shared by the spaces there are, and gone with the last of them.
	static Ref<JPH::JobSystem> SharedThreads()
	{
		static std::weak_ptr<JPH::JobSystem> shared;
		Ref<JPH::JobSystem> threads = shared.lock();
		if (!threads)
		{
			const int count = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 8);
			threads = CreateRef<JPH::JobSystemThreadPool>(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, count);
			shared = threads;
		}
		return threads;
	}

	Scope<Space> JoltSpace::Create(const SpaceDesc& desc)
	{
		JoltShape::Prepare();
		return CreateScope<JoltSpace>(desc);
	}

	JoltSpace::JoltSpace(const SpaceDesc& desc) : Scratch(ScratchBytes), Threads(SharedThreads())
	{
		constexpr JPH::uint pairs = 65536;
		constexpr JPH::uint contacts = 16384;
		System.Init(desc.MostBodies, 0, pairs, contacts, Layers, Layers, Layers);
		System.SetGravity(ToJolt(desc.Gravity));

		// Half of Jolt's own, which lets things sink in far enough to be seen.
		JPH::PhysicsSettings settings = System.GetPhysicsSettings();
		settings.mPenetrationSlop = 0.01f;
		System.SetPhysicsSettings(settings);
		System.SetContactListener(&Met);
	}

	JoltSpace::~JoltSpace()
	{
		for (const BodyId body : std::vector<BodyId>(Bodies.begin(), Bodies.end()))
			Remove(body);
	}

	static bool IsFinite(const BodyState& at)
	{
		return std::isfinite(glm::dot(at.Position, at.Position)) && std::isfinite(glm::dot(at.Rotation, at.Rotation))
			&& glm::dot(at.Rotation, at.Rotation) > 1e-8f;
	}

	static JPH::ShapeRefC Sized(const BodyDesc& desc)
	{
		const auto* shape = dynamic_cast<const JoltShape*>(desc.Shape.get());
		if (!shape || !IsFinite(desc.At))
			return nullptr;
		if (desc.Scale == vec3(1.0f))
			return shape->Made;

		const JPH::Vec3 scale = ToJolt(desc.Scale);
		if (!shape->Made->IsValidScale(scale))
			return nullptr;
		return new JPH::ScaledShape(shape->Made, scale);
	}

	std::vector<BodyId> JoltSpace::Add(std::span<const BodyDesc> bodies)
	{
		JPH::BodyInterface& all = System.GetBodyInterface();
		std::vector<BodyId> made(bodies.size(), NoBody);
		std::vector<JPH::BodyID> fresh;

		for (size_t i = 0; i < bodies.size(); i++)
		{
			const BodyDesc& desc = bodies[i];
			const JPH::ShapeRefC shape = Sized(desc);
			if (!shape)
				continue;

			const Motion motion =
				desc.Motion == Motion::Dynamic && shape->MustBeStatic() ? Motion::Static : desc.Motion;
			const JPH::EMotionType type = motion == Motion::Static ? JPH::EMotionType::Static
				: motion == Motion::Dynamic						   ? JPH::EMotionType::Dynamic
																   : JPH::EMotionType::Kinematic;

			JPH::BodyCreationSettings settings(shape, JPH::RVec3(ToJolt(desc.At.Position)), ToJolt(desc.At.Rotation),
				type, motion == Motion::Static ? JoltLayers::Still : JoltLayers::Moving);
			settings.mFriction = std::max(desc.Friction, 0.0f);
			settings.mRestitution = std::clamp(desc.Bounce, 0.0f, 1.0f);
			settings.mUserData = desc.Owner;
			settings.mIsSensor = desc.Trigger;
			settings.mEnhancedInternalEdgeRemoval = motion == Motion::Dynamic;

			if (motion == Motion::Dynamic)
			{
				settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
				settings.mMassPropertiesOverride.mMass =
					desc.Mass > 0.0f ? desc.Mass : std::max(shape->GetVolume() * Density, 0.1f);
			}
			// Triangles have no weight of their own, and what is carried needs none.
			else if (motion == Motion::Kinematic && shape->MustBeStatic())
			{
				settings.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
				settings.mMassPropertiesOverride.SetMassAndInertiaOfSolidBox(JPH::Vec3::sOne(), Density);
			}
			const JPH::Body* body = all.CreateBody(settings);
			if (!body)
			{
				Log::WriteLine(Channel::Error, "Physics: more than {} bodies", System.GetMaxBodies());
				break;
			}
			made[i] = body->GetID().GetIndexAndSequenceNumber();
			fresh.push_back(body->GetID());
			Bodies.insert(made[i]);
		}
		if (fresh.empty())
			return made;

		const int count = static_cast<int>(fresh.size());
		const JPH::BodyInterface::AddState state = all.AddBodiesPrepare(fresh.data(), count);
		all.AddBodiesFinalize(fresh.data(), count, state, JPH::EActivation::Activate);

		if (fresh.size() > 100)
			System.OptimizeBroadPhase();
		return made;
	}

	void JoltSpace::Remove(BodyId body)
	{
		if (!Bodies.erase(body))
			return;

		System.GetBodyInterface().RemoveBody(JPH::BodyID(body));
		System.GetBodyInterface().DestroyBody(JPH::BodyID(body));
	}

	BodyState JoltSpace::Where(BodyId body) const
	{
		JPH::RVec3 position = JPH::RVec3::sZero();
		JPH::Quat rotation = JPH::Quat::sIdentity();
		System.GetBodyInterface().GetPositionAndRotation(JPH::BodyID(body), position, rotation);
		return { FromJolt(JPH::Vec3(position)), FromJolt(rotation) };
	}

	bool JoltSpace::IsAwake(BodyId body) const
	{
		return System.GetBodyInterface().IsActive(JPH::BodyID(body));
	}

	void JoltSpace::Place(BodyId body, const BodyState& at)
	{
		if (IsFinite(at))
			System.GetBodyInterface().SetPositionAndRotation(JPH::BodyID(body), JPH::RVec3(ToJolt(at.Position)),
				ToJolt(at.Rotation), JPH::EActivation::Activate);
	}

	void JoltSpace::Carry(BodyId body, const BodyState& to, float delta)
	{
		if (IsFinite(to) && delta > 0.0f)
			System.GetBodyInterface().MoveKinematic(JPH::BodyID(body), JPH::RVec3(ToJolt(to.Position)),
				ToJolt(to.Rotation), delta);
	}

	vec3 JoltSpace::Velocity(BodyId body) const
	{
		return FromJolt(System.GetBodyInterface().GetLinearVelocity(JPH::BodyID(body)));
	}

	void JoltSpace::SetVelocity(BodyId body, const vec3& velocity)
	{
		if (std::isfinite(glm::dot(velocity, velocity)))
			System.GetBodyInterface().SetLinearVelocity(JPH::BodyID(body), ToJolt(velocity));
	}

	void JoltSpace::Push(BodyId body, const vec3& impulse)
	{
		if (std::isfinite(glm::dot(impulse, impulse)))
			System.GetBodyInterface().AddImpulse(JPH::BodyID(body), ToJolt(impulse));
	}

	void JoltSpace::Step(float delta)
	{
		if (delta > 0.0f)
		{
			System.Update(delta, 1, &Scratch, Threads.get());
			Met.Settle(System.GetBodyInterface());
		}
	}

	static BodyPair InOrder(uint64_t a, uint64_t b)
	{
		return { std::min(a, b), std::max(a, b) };
	}

	void JoltTouches::OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& manifold,
		JPH::ContactSettings&)
	{
		const JPH::RVec3 at = manifold.GetWorldSpaceContactPointOn1(0);
		const JPH::Vec3 between = b.GetPointVelocity(at) - a.GetPointVelocity(at);
		Meet(InOrder(a.GetID().GetIndexAndSequenceNumber(), b.GetID().GetIndexAndSequenceNumber()),
			{ a.GetUserData(), b.GetUserData(), FromJolt(JPH::Vec3(at)), FromJolt(manifold.mWorldSpaceNormal),
				std::max(-between.Dot(manifold.mWorldSpaceNormal), 0.0f) });
	}

	void JoltTouches::OnContactRemoved(const JPH::SubShapeIDPair& pair)
	{
		const std::scoped_lock lock(Guard);
		const BodyPair bodies =
			InOrder(pair.GetBody1ID().GetIndexAndSequenceNumber(), pair.GetBody2ID().GetIndexAndSequenceNumber());
		const auto contact = Contacts.find(bodies);
		if (contact != Contacts.end() && !--contact->second.Count)
			Quiet.insert(bodies);
	}

	void JoltTouches::Settle(const JPH::BodyInterface& bodies)
	{
		const std::scoped_lock lock(Guard);
		std::erase_if(Quiet,
			[&](const BodyPair& pair)
			{
				const auto contact = Contacts.find(pair);
				if (contact == Contacts.end() || contact->second.Count)
					return true;

				const JPH::BodyID a(static_cast<JPH::uint32>(pair.first));
				const JPH::BodyID b(static_cast<JPH::uint32>(pair.second));
				if (bodies.IsAdded(a) && bodies.IsAdded(b) && !bodies.IsActive(a) && !bodies.IsActive(b))
					return false;

				End(contact);
				return true;
			});
	}

	void JoltTouches::Meet(const BodyPair& bodies, Touch touch)
	{
		const std::scoped_lock lock(Guard);
		const auto [it, fresh] = Contacts.try_emplace(bodies);
		Contact& contact = it->second;
		contact.Count++;
		if (!fresh)
			return;

		contact.Owners = InOrder(touch.A, touch.B);
		if (!Owners[contact.Owners]++)
			Fresh.push_back(touch);
	}

	void JoltTouches::Part(const BodyPair& bodies)
	{
		const std::scoped_lock lock(Guard);
		const auto contact = Contacts.find(bodies);
		if (contact != Contacts.end() && !--contact->second.Count)
			End(contact);
	}

	void JoltTouches::End(std::map<BodyPair, Contact>::iterator contact)
	{
		const auto owners = Owners.find(contact->second.Owners);
		Contacts.erase(contact);
		if (--owners->second)
			return;

		Fresh.push_back({ .A = owners->first.first, .B = owners->first.second, .Begins = false });
		Owners.erase(owners);
	}

	// Always in the same order, however the threads ran.
	std::vector<Touch> JoltTouches::Take()
	{
		const std::scoped_lock lock(Guard);
		std::vector<Touch> touches = std::exchange(Fresh, {});
		std::ranges::stable_sort(touches, {}, [](const Touch& touch) { return InOrder(touch.A, touch.B); });
		return touches;
	}

	std::vector<Touch> JoltSpace::Touches()
	{
		return Met.Take();
	}

	// What can be run into, apart from one.
	class SolidOthers : public JPH::BodyFilter
	{
	public:
		explicit SolidOthers(uint64_t ignored) : Ignored(ignored) { }

		bool ShouldCollideLocked(const JPH::Body& body) const override
		{
			return !body.IsSensor() && (!Ignored || body.GetUserData() != Ignored);
		}

	private:
		uint64_t Ignored;
	};

	std::optional<RayHit> JoltSpace::Trace(const vec3& from, const vec3& to, uint64_t ignored) const
	{
		const JPH::RRayCast ray(JPH::RVec3(ToJolt(from)), ToJolt(to - from));
		JPH::RayCastResult found;
		if (!System.GetNarrowPhaseQuery().CastRay(ray, found, {}, {}, SolidOthers(ignored)))
			return {};

		RayHit hit;
		const JPH::RVec3 at = ray.GetPointOnRay(found.mFraction);
		hit.Position = FromJolt(JPH::Vec3(at));
		hit.Distance = glm::distance(from, hit.Position);
		hit.Body = found.mBodyID.GetIndexAndSequenceNumber();

		const JPH::BodyLockRead lock(System.GetBodyLockInterface(), found.mBodyID);
		if (lock.Succeeded())
		{
			hit.Normal = FromJolt(lock.GetBody().GetWorldSpaceSurfaceNormal(found.mSubShapeID2, at));
			hit.Owner = lock.GetBody().GetUserData();
		}
		return hit;
	}

	// The deepest first. Triangles are met from their front alone, and the seams between them are not felt.
	std::vector<Overlap> JoltSpace::Overlaps(const Shape& shape, const BodyState& at, uint64_t ignored) const
	{
		const auto* made = dynamic_cast<const JoltShape*>(&shape);
		if (!made || !IsFinite(at))
			return {};

		JPH::CollideShapeSettings settings;
		settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideWithAll;
		settings.mCollectFacesMode = JPH::ECollectFacesMode::CollectFaces;

		const JPH::RVec3 base(ToJolt(at.Position));
		JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> found;
		System.GetNarrowPhaseQuery().CollideShapeWithInternalEdgeRemoval(made->Made, JPH::Vec3::sReplicate(1.0f),
			JPH::RMat44::sRotationTranslation(ToJolt(at.Rotation), base).PreTranslated(made->Made->GetCenterOfMass()),
			settings, base, found, {}, {}, SolidOthers(ignored));
		found.Sort();

		std::vector<Overlap> overlaps;
		for (const JPH::CollideShapeResult& hit : found.mHits)
		{
			const JPH::RVec3 position = base + hit.mContactPointOn2;
			Overlap overlap;
			overlap.Body = hit.mBodyID2.GetIndexAndSequenceNumber();
			overlap.Position = FromJolt(JPH::Vec3(position));
			overlap.Normal = FromJolt(-hit.mPenetrationAxis.NormalizedOr(JPH::Vec3::sAxisY()));
			overlap.Depth = hit.mPenetrationDepth;

			// Triangles that lie in one plane are one surface.
			const bool known = std::ranges::any_of(overlaps,
				[&](const Overlap& other)
				{
					return other.Body == overlap.Body && glm::dot(other.Normal, overlap.Normal) > 0.9999f
						&& glm::distance(other.Position, overlap.Position) < 1e-3f;
				});
			if (known)
				continue;

			const JPH::BodyLockRead lock(System.GetBodyLockInterface(), hit.mBodyID2);
			if (!lock.Succeeded())
				continue;

			overlap.Owner = lock.GetBody().GetUserData();
			overlap.Velocity = FromJolt(lock.GetBody().GetPointVelocity(position));
			overlaps.push_back(overlap);
		}
		return overlaps;
	}

	bool JoltSpace::HasRoom(const WalkerDesc& desc, const vec3& position) const
	{
		// It may touch the ground and the walls.
		constexpr float touch = 0.03f;
		const float radius = std::max(desc.Radius, 0.05f) - touch;
		const JPH::ShapeRefC shape = JoltWalker::Capsule(radius, desc.Height - touch * 2.0f);
		const JPH::RMat44 at = JPH::RMat44::sTranslation(JPH::RVec3(ToJolt(position + vec3(0.0f, touch, 0.0f))));

		JPH::CollideShapeSettings settings;
		settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;
		JPH::AnyHitCollisionCollector<JPH::CollideShapeCollector> found;
		System.GetNarrowPhaseQuery().CollideShape(shape, JPH::Vec3::sReplicate(1.0f),
			at.PreTranslated(shape->GetCenterOfMass()), settings, JPH::RVec3::sZero(), found, {}, {},
			SolidOthers(desc.Owner));
		return !found.HadHit();
	}

	Scope<Walker> JoltSpace::Walk(const WalkerDesc& desc, const vec3& position)
	{
		return CreateScope<JoltWalker>(*this, desc, position);
	}
}

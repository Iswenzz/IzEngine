#include "Walker.hpp"

#include "Convert.hpp"

#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/ShapeFilter.h>

namespace IzEngine::Physics
{
	JoltWalker::JoltWalker(JoltSpace& space, const WalkerDesc& desc, const vec3& position) : World(space), Desc(desc)
	{
		Desc.Radius = std::max(desc.Radius, 0.05f);
		Desc.StepHeight = std::max(desc.StepHeight, 0.0f);

		JPH::CharacterVirtualSettings settings;
		settings.mShape = Capsule(Desc.Radius, Desc.Height);
		settings.mMass = std::max(desc.Mass, 0.1f);
		settings.mMaxStrength = std::max(desc.Strength, 0.0f);
		settings.mMaxSlopeAngle = glm::radians(std::clamp(desc.MaxSlope, 0.0f, 89.0f));
		settings.mEnhancedInternalEdgeRemoval = true;
		settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -Desc.Radius); // Only its foot can stand.

		// What others run into, and what a trace hits.
		settings.mInnerBodyShape = settings.mShape;
		settings.mInnerBodyLayer = JoltLayers::Moving;

		Body = new JPH::CharacterVirtual(&settings, JPH::RVec3(ToJolt(position)), JPH::Quat::sIdentity(), Desc.Owner,
			&World.System);
		Place(position);
	}

	JoltWalker::~JoltWalker()
	{
		for (const BodyPair& bodies : Touching)
			World.Met.Part(bodies);
	}

	JPH::ShapeRefC JoltWalker::Capsule(float radius, float height)
	{
		const float half = std::max(height * 0.5f, radius + 0.01f);
		return new JPH::RotatedTranslatedShape(JPH::Vec3(0.0f, half, 0.0f), JPH::Quat::sIdentity(),
			new JPH::CapsuleShape(half - radius, radius));
	}

	void JoltWalker::Move(const vec3& velocity, float delta)
	{
		if (!std::isfinite(glm::dot(velocity, velocity)) || delta <= 0.0f)
			return;

		JPH::CharacterVirtual::ExtendedUpdateSettings steps;
		steps.mStickToFloorStepDown = JPH::Vec3(0.0f, -Desc.StepHeight, 0.0f);
		steps.mWalkStairsStepUp = JPH::Vec3(0.0f, Desc.StepHeight, 0.0f);

		const vec3 from = Position();
		Body->UpdateGroundVelocity();
		Body->SetLinearVelocity(ToJolt(velocity));
		Body->ExtendedUpdate(delta, World.System.GetGravity(), steps,
			World.System.GetDefaultBroadPhaseLayerFilter(JoltLayers::Moving),
			World.System.GetDefaultLayerFilter(JoltLayers::Moving), {}, {}, World.Scratch);
		Left = velocity;

		// The front of a stair is a wall too, but one it got over.
		const vec2 wanted = vec2(velocity.x, velocity.z) * delta;
		const vec2 way = vec2(Position().x - from.x, Position().z - from.z);
		Hinder(glm::dot(way, wanted) < glm::dot(wanted, wanted) * 0.95f);

		// Nor does anyone fall faster for as long as something holds them.
		if (velocity.y < 0.0f && Left.y < 0.0f)
			Left.y = std::clamp((Position().y - from.y) / delta, velocity.y, 0.0f);
		Tell(velocity);
	}

	void JoltWalker::Tell(const vec3& velocity)
	{
		const uint64_t self = Body->GetInnerBodyID().GetIndexAndSequenceNumber();
		std::set<BodyPair> now;
		for (const JPH::CharacterVirtual::Contact& contact : Body->GetActiveContacts())
		{
			if (contact.mBodyB.IsInvalid() || (contact.mIsSensorB ? contact.mDistance > 0.0f : !contact.mHadCollision))
				continue;

			const uint64_t other = contact.mBodyB.GetIndexAndSequenceNumber();
			const BodyPair bodies = { std::min(self, other), std::max(self, other) };
			if (!now.insert(bodies).second || Touching.contains(bodies))
				continue;

			const vec3 normal = -FromJolt(contact.mContactNormal);
			World.Met.Meet(bodies,
				{ Desc.Owner, contact.mUserData, FromJolt(JPH::Vec3(contact.mPosition)), normal,
					std::max(glm::dot(velocity - FromJolt(contact.mLinearVelocity), normal), 0.0f) });
		}
		for (const BodyPair& bodies : Touching)
		{
			if (!now.contains(bodies))
				World.Met.Part(bodies);
		}
		Touching = std::move(now);
	}

	// Jolt keeps the speed it was asked for, which would come back at the end of a wall.
	void JoltWalker::Hinder(bool stopped)
	{
		const float steep = Body->GetCosMaxSlopeAngle() - 0.01f;
		for (const JPH::CharacterVirtual::Contact& contact : Body->GetActiveContacts())
		{
			if (!contact.mHadCollision || contact.mIsSensorB || contact.mWasDiscarded
				|| contact.mMotionTypeB == JPH::EMotionType::Dynamic)
				continue;

			vec3 normal = FromJolt(contact.mContactNormal);
			if (normal.y > steep)
				continue;
			if (normal.y > -0.5f)
			{
				if (!stopped)
					continue;
				normal.y = 0.0f;
				if (glm::length(normal) < 1e-3f)
					continue;
				normal = glm::normalize(normal);
			}
			const float into = glm::dot(Left - FromJolt(contact.mLinearVelocity), normal);
			if (into < 0.0f)
				Left -= normal * into;
		}
	}

	vec3 JoltWalker::Position() const
	{
		return FromJolt(JPH::Vec3(Body->GetPosition()));
	}

	void JoltWalker::Place(const vec3& position)
	{
		if (!std::isfinite(glm::dot(position, position)))
			return;

		Left = vec3(0.0f);
		Body->SetLinearVelocity(JPH::Vec3::sZero());
		Body->SetPosition(JPH::RVec3(ToJolt(position)));
		Body->RefreshContacts(World.System.GetDefaultBroadPhaseLayerFilter(JoltLayers::Moving),
			World.System.GetDefaultLayerFilter(JoltLayers::Moving), {}, {}, World.Scratch);
	}

	vec3 JoltWalker::Velocity() const
	{
		return Left;
	}

	bool JoltWalker::IsOnGround() const
	{
		return Body->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
	}

	vec3 JoltWalker::GroundVelocity() const
	{
		return FromJolt(Body->GetGroundVelocity());
	}

	bool JoltWalker::SetHeight(float height)
	{
		if (std::abs(height - Desc.Height) < 1e-4f)
			return true;
		if (!Body->SetShape(Capsule(Desc.Radius, height), 0.03f,
				World.System.GetDefaultBroadPhaseLayerFilter(JoltLayers::Moving),
				World.System.GetDefaultLayerFilter(JoltLayers::Moving), {}, {}, World.Scratch))
			return false;

		Body->SetInnerBodyShape(Body->GetShape());
		Desc.Height = height;
		return true;
	}
}

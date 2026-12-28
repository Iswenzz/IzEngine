#pragma once
#include "Space.hpp"

#include <Jolt/Physics/Character/CharacterVirtual.h>

namespace IzEngine::Physics
{
	class JoltWalker : public Walker
	{
	public:
		JoltWalker(JoltSpace& space, const WalkerDesc& desc, const vec3& position);
		~JoltWalker() override;

		void Move(const vec3& velocity, float delta) override;
		vec3 Position() const override;
		void Place(const vec3& position) override;
		vec3 Velocity() const override;
		bool IsOnGround() const override;
		vec3 GroundVelocity() const override;
		bool SetHeight(float height) override;

		static JPH::ShapeRefC Capsule(float radius, float height);

	private:
		JoltSpace& World;
		WalkerDesc Desc;
		JPH::Ref<JPH::CharacterVirtual> Body;
		vec3 Left = vec3(0.0f);
		std::set<BodyPair> Touching;

		void Hinder(bool stopped);
		void Tell(const vec3& velocity);
	};
}

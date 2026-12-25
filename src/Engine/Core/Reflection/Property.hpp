#pragma once
#include "Engine/Core/Base.hpp"
#include "Engine/Core/Math/Math.hpp"

#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

namespace IzEngine
{
	enum class PropertyType : uint8_t
	{
		Bool,
		Int,
		Float,
		Vec2,
		Vec3,
		Vec4,
		Color,
		Color4,
		Rotation,
		String,
		// An index into Options.
		Choice,
		// Bits, named by Options.
		Flags,
		// The id of an asset of the kind Asset names.
		Asset,
		// Text keys and values, like a game entity's.
		Pairs,
	};

	using Pairs = std::map<std::string, std::string>;

	struct Property
	{
		std::string Name;
		std::string Group;
		PropertyType Type = PropertyType::Float;
		void* (*Access)(void* object) = nullptr;
		float Min = 0.0f;
		float Max = 0.0f;
		float Step = 0.0f;
		std::vector<std::string> Options;
		std::string Asset;
		std::string Help;
		bool ReadOnly = false;
		bool NamesSource = false;
	};

	template <typename T>
	struct MemberOwner;

	template <typename Class, typename Value>
	struct MemberOwner<Value Class::*>
	{
		using Type = Class;
	};

	template <auto Member>
	void* AccessMember(void* object)
	{
		using Class = typename MemberOwner<decltype(Member)>::Type;
		return &(static_cast<Class*>(object)->*Member);
	}

	class API Properties
	{
	public:
		static nlohmann::json Read(const Property& property, const void* object);
		static bool Write(const Property& property, void* object, const nlohmann::json& value);
		static nlohmann::json ReadAll(std::span<const Property> properties, const void* object);
		static nlohmann::json ReadChanged(std::span<const Property> properties, const void* object,
			const void* defaults);
		static std::vector<std::string> WriteAll(std::span<const Property> properties, void* object,
			const nlohmann::json& values);
		static void Limit(std::span<const Property> properties, void* object);
		static bool Equal(const Property& property, const void* a, const void* b);
		static const Property* Find(std::span<const Property> properties, const std::string& name);
	};
}

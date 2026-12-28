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
		Choice, // An index into Options.
		Flags,	// Bits, named by Options.
		Asset,	// The id of an asset of the kind Asset names.
		Pairs,	// Text keys and values, like a game entity's.
		Pick,	// One of Names, with the values that Parameters lists for it.
		Picks,	// Several of them, in order.
	};

	using Pairs = std::map<std::string, std::string>;

	struct Pick
	{
		std::string Name;
		nlohmann::json Values; // Only those that are not as they come.

		bool operator==(const Pick&) const = default;
	};

	struct Parameter;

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
		std::vector<std::string> (*Names)() = nullptr; // What a text or a pick may be, when that is only known later.
		std::span<const Parameter> (*Parameters)(const std::string& name) = nullptr;
	};

	// A property that belongs to no class: About reads and writes a Loose.
	struct Parameter
	{
		Property About;
		nlohmann::json Default;
	};

	struct Loose
	{
		vec4 Numbers = vec4(0.0f);
		int Whole = 0;
		bool Flag = false;
		std::string Text;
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
		static std::string Refusal(const Property& property, const nlohmann::json& value);
		static void* (*LooseAccess(PropertyType type))(void*);
		static Loose Take(const Parameter& parameter, const nlohmann::json& values);
		static const Property* Find(std::span<const Property> properties, const std::string& name);
	};
}

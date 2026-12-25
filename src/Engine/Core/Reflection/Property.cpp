#include "Property.hpp"

namespace IzEngine
{
	using nlohmann::json;

	static size_t Components(PropertyType type)
	{
		switch (type)
		{
		case PropertyType::Vec2:
			return 2;
		case PropertyType::Vec3:
		case PropertyType::Color:
			return 3;
		case PropertyType::Vec4:
		case PropertyType::Color4:
		case PropertyType::Rotation:
			return 4;
		default:
			return 1;
		}
	}

	static void* Pointer(const Property& property, const void* object)
	{
		return property.Access(const_cast<void*>(object));
	}

	json Properties::Read(const Property& property, const void* object)
	{
		const void* at = Pointer(property, object);
		switch (property.Type)
		{
		case PropertyType::Bool:
			return *static_cast<const bool*>(at);
		case PropertyType::Int:
		case PropertyType::Choice:
		case PropertyType::Flags:
			return *static_cast<const int*>(at);
		case PropertyType::Float:
			return *static_cast<const float*>(at);
		case PropertyType::String:
		case PropertyType::Asset:
			return *static_cast<const std::string*>(at);
		case PropertyType::Pairs:
			return *static_cast<const Pairs*>(at);
		default:
		{
			json out = json::array();
			for (size_t i = 0; i < Components(property.Type); i++)
				out.push_back(static_cast<const float*>(at)[i]);
			return out;
		}
		}
	}

	static bool Finite(const json& value, float& out)
	{
		if (!value.is_number())
			return false;

		out = value.get<float>();
		return std::isfinite(out);
	}

	// False, with the object untouched, when the value has the wrong type or is not finite.
	bool Properties::Write(const Property& property, void* object, const json& value)
	{
		void* at = Pointer(property, object);
		const bool limited = property.Max > property.Min;

		switch (property.Type)
		{
		case PropertyType::Bool:
			if (!value.is_boolean())
				return false;

			*static_cast<bool*>(at) = value.get<bool>();
			return true;
		case PropertyType::Int:
		case PropertyType::Choice:
		case PropertyType::Flags:
		{
			if (property.Type == PropertyType::Choice && value.is_string())
			{
				const auto option = std::ranges::find(property.Options, value.get<std::string>());
				if (option == property.Options.end())
					return false;

				*static_cast<int*>(at) = static_cast<int>(option - property.Options.begin());
				return true;
			}
			if (!value.is_number_integer())
				return false;

			const int64_t wide =
				value.is_number_unsigned() && value.get<uint64_t>() > INT_MAX ? -1 : value.get<int64_t>();
			if (wide < INT_MIN || wide > INT_MAX)
				return false;
			if (property.Type == PropertyType::Choice
				&& (wide < 0 || wide >= static_cast<int64_t>(property.Options.size())))
				return false;

			int number = static_cast<int>(wide);
			if (limited && property.Type == PropertyType::Int)
				number = std::clamp(number, static_cast<int>(property.Min), static_cast<int>(property.Max));

			*static_cast<int*>(at) = number;
			return true;
		}
		case PropertyType::Float:
		{
			float number = 0.0f;
			if (!Finite(value, number))
				return false;

			*static_cast<float*>(at) = limited ? std::clamp(number, property.Min, property.Max) : number;
			return true;
		}
		case PropertyType::String:
		case PropertyType::Asset:
			if (!value.is_string())
				return false;

			*static_cast<std::string*>(at) = value.get<std::string>();
			return true;
		case PropertyType::Pairs:
		{
			if (!value.is_object())
				return false;

			Pairs pairs;
			for (const auto& [key, text] : value.items())
			{
				if (!text.is_string())
					return false;

				pairs[key] = text.get<std::string>();
			}
			*static_cast<Pairs*>(at) = std::move(pairs);
			return true;
		}
		default:
		{
			const size_t count = Components(property.Type);
			float numbers[4] = {};

			if (!value.is_array() || value.size() != count)
				return false;

			for (size_t i = 0; i < count; i++)
			{
				if (!Finite(value[i], numbers[i]))
					return false;
			}
			if (property.Type == PropertyType::Rotation)
			{
				const float length = std::sqrt(numbers[0] * numbers[0] + numbers[1] * numbers[1]
					+ numbers[2] * numbers[2] + numbers[3] * numbers[3]);
				if (length < 1e-6f)
					return false;

				// Left alone when it is already a unit, so a saved rotation loads back to the same bits.
				if (std::abs(length - 1.0f) > 1e-4f)
				{
					for (float& number : numbers)
						number /= length;
				}
			}
			std::copy_n(numbers, count, static_cast<float*>(at));
			return true;
		}
		}
	}

	json Properties::ReadAll(std::span<const Property> properties, const void* object)
	{
		json out = json::object();
		for (const Property& property : properties)
			out[property.Name] = Read(property, object);
		return out;
	}

	json Properties::ReadChanged(std::span<const Property> properties, const void* object, const void* defaults)
	{
		json out = json::object();
		for (const Property& property : properties)
		{
			if (!Equal(property, object, defaults))
				out[property.Name] = Read(property, object);
		}
		return out;
	}

	// Holds numbers set in code to what a file may say, so an object saves and loads as it is.
	void Properties::Limit(std::span<const Property> properties, void* object)
	{
		for (const Property& property : properties)
		{
			void* at = Pointer(property, object);
			const bool limited = property.Max > property.Min;

			switch (property.Type)
			{
			case PropertyType::Int:
				if (limited)
					*static_cast<int*>(at) = std::clamp(*static_cast<int*>(at), static_cast<int>(property.Min),
						static_cast<int>(property.Max));
				break;
			case PropertyType::Choice:
				*static_cast<int*>(at) =
					std::clamp(*static_cast<int*>(at), 0, std::max(static_cast<int>(property.Options.size()) - 1, 0));
				break;
			case PropertyType::Bool:
			case PropertyType::Flags:
			case PropertyType::String:
			case PropertyType::Asset:
			case PropertyType::Pairs:
				break;
			default:
				for (size_t i = 0; i < Components(property.Type); i++)
				{
					float& number = static_cast<float*>(at)[i];
					if (!std::isfinite(number))
						number = 0.0f;
					if (limited && property.Type == PropertyType::Float)
						number = std::clamp(number, property.Min, property.Max);
				}
			}
		}
	}

	std::vector<std::string> Properties::WriteAll(std::span<const Property> properties, void* object,
		const json& values)
	{
		std::vector<std::string> refused;
		if (!values.is_object())
			return refused;

		for (const auto& [name, value] : values.items())
		{
			const Property* property = Find(properties, name);
			if (!property || !Write(*property, object, value))
				refused.push_back(name);
		}
		return refused;
	}

	bool Properties::Equal(const Property& property, const void* a, const void* b)
	{
		const void* left = Pointer(property, a);
		const void* right = Pointer(property, b);

		switch (property.Type)
		{
		case PropertyType::Bool:
			return *static_cast<const bool*>(left) == *static_cast<const bool*>(right);
		case PropertyType::Int:
		case PropertyType::Choice:
		case PropertyType::Flags:
			return *static_cast<const int*>(left) == *static_cast<const int*>(right);
		case PropertyType::String:
		case PropertyType::Asset:
			return *static_cast<const std::string*>(left) == *static_cast<const std::string*>(right);
		case PropertyType::Pairs:
			return *static_cast<const Pairs*>(left) == *static_cast<const Pairs*>(right);
		default:
			return std::memcmp(left, right, Components(property.Type) * sizeof(float)) == 0;
		}
	}

	const Property* Properties::Find(std::span<const Property> properties, const std::string& name)
	{
		const auto it = std::ranges::find(properties, name, &Property::Name);
		return it != properties.end() ? &*it : nullptr;
	}
}

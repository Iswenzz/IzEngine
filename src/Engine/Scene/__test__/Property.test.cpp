#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Scene/Scene.hpp"

using namespace IzEngine::World;
using nlohmann::json;

struct Everything
{
	bool Switch = false;
	int Count = 0;
	int Kind = 0;
	int Bits = 0;
	float Size = 0.0f;
	vec2 Two = vec2(0.0f);
	vec3 Three = vec3(0.0f);
	vec4 Four = vec4(0.0f);
	vec4 Turn = vec4(0.0f, 0.0f, 0.0f, 1.0f);
	std::string Text;
	Pairs Keys;
};

static const std::vector<Property>& Describe()
{
	using E = Everything;
	static const std::vector<Property> properties = {
		{ .Name = "Switch", .Type = PropertyType::Bool, .Access = AccessMember<&E::Switch> },
		{ .Name = "Count", .Type = PropertyType::Int, .Access = AccessMember<&E::Count>, .Min = -5.0f, .Max = 5.0f },
		{ .Name = "Kind",
			.Type = PropertyType::Choice,
			.Access = AccessMember<&E::Kind>,
			.Options = { "Red", "Green" } },
		{ .Name = "Bits", .Type = PropertyType::Flags, .Access = AccessMember<&E::Bits>, .Options = { "A", "B" } },
		{ .Name = "Size", .Access = AccessMember<&E::Size>, .Min = 0.0f, .Max = 10.0f },
		{ .Name = "Two", .Type = PropertyType::Vec2, .Access = AccessMember<&E::Two> },
		{ .Name = "Three", .Type = PropertyType::Vec3, .Access = AccessMember<&E::Three> },
		{ .Name = "Four", .Type = PropertyType::Color4, .Access = AccessMember<&E::Four> },
		{ .Name = "Turn", .Type = PropertyType::Rotation, .Access = AccessMember<&E::Turn> },
		{ .Name = "Text", .Type = PropertyType::String, .Access = AccessMember<&E::Text> },
		{ .Name = "Keys", .Type = PropertyType::Pairs, .Access = AccessMember<&E::Keys> },
	};
	return properties;
}

TEST(Property, EveryTypeSurvivesATripThroughJson)
{
	Everything a;
	a.Switch = true;
	a.Count = -3;
	a.Kind = 1;
	a.Bits = 3;
	a.Size = 0.1f;
	a.Two = vec2(1.5f, -2.25f);
	a.Three = vec3(1e-7f, 3.3333333f, -1e20f);
	a.Four = vec4(0.1f, 0.2f, 0.3f, 0.4f);
	a.Turn = vec4(0.6f, 0.0f, 0.8f, 0.0f);
	a.Text = "a \"quoted\" \xC3\xA9 text";
	a.Keys = { { "classname", "light" }, { "", "empty key" } };

	const json saved = json::parse(Properties::ReadAll(Describe(), &a).dump());
	Everything b;

	EXPECT_TRUE(Properties::WriteAll(Describe(), &b, saved).empty());
	for (const Property& property : Describe())
		EXPECT_TRUE(Properties::Equal(property, &a, &b)) << property.Name;
}

TEST(Property, WrongValuesAreRefusedAndChangeNothing)
{
	const std::vector<std::pair<std::string, json>> wrong = {
		{ "Switch", 1 },
		{ "Count", 1.5 },
		{ "Count", 99999999999999ll },
		{ "Count", "3" },
		{ "Kind", 2 },
		{ "Kind", -1 },
		{ "Kind", "Blue" },
		{ "Size", std::numeric_limits<double>::infinity() },
		{ "Size", std::numeric_limits<double>::quiet_NaN() },
		{ "Size", 1e300 },
		{ "Size", nullptr },
		{ "Two", { 1, 2, 3 } },
		{ "Three", { 1, 2, "3" } },
		{ "Three", { 1, 2, 1e300 } },
		{ "Four", json::object() },
		{ "Turn", { 0, 0, 0, 0 } },
		{ "Text", 5 },
		{ "Keys", { { "a", 1 } } },
		{ "Nothing", 1 },
	};
	const Everything untouched;

	for (const auto& [name, value] : wrong)
	{
		Everything object;
		EXPECT_EQ(Properties::WriteAll(Describe(), &object, { { name, value } }), std::vector{ name })
			<< name << " " << value;
		for (const Property& property : Describe())
			EXPECT_TRUE(Properties::Equal(property, &object, &untouched)) << name << " " << value;
	}
}

TEST(Property, NumbersStayWithinTheirLimits)
{
	Everything object;
	EXPECT_TRUE(
		Properties::WriteAll(Describe(), &object, { { "Count", 50 }, { "Size", -3.0 }, { "Kind", "Green" } }).empty());
	EXPECT_EQ(object.Count, 5);
	EXPECT_EQ(object.Size, 0.0f);
	EXPECT_EQ(object.Kind, 1);
}

TEST(Property, NumbersSetInCodeAreHeldToTheSameLimits)
{
	Everything object;
	object.Count = 50;
	object.Size = -3.0f;
	object.Kind = 9;
	Properties::Limit(Describe(), &object);
	EXPECT_EQ(object.Count, 5);
	EXPECT_EQ(object.Size, 0.0f);
	EXPECT_LT(object.Kind, 9);
	object.Size = std::numeric_limits<float>::quiet_NaN();
	Properties::Limit(Describe(), &object);

	Everything again;
	EXPECT_TRUE(Properties::WriteAll(Describe(), &again, Properties::ReadAll(Describe(), &object)).empty());
	EXPECT_EQ(Properties::ReadAll(Describe(), &again), Properties::ReadAll(Describe(), &object));
}

TEST(Property, OnlyChangesAreSaved)
{
	const Everything plain;
	Everything object;

	EXPECT_TRUE(Properties::ReadChanged(Describe(), &object, &plain).empty());
	object.Three.y = 2.0f;
	object.Text = "x";

	const json changed = Properties::ReadChanged(Describe(), &object, &plain);
	EXPECT_EQ(changed.size(), 2u);
	EXPECT_TRUE(changed.contains("Three") && changed.contains("Text"));
}

TEST(Property, EveryComponentDescribesItself)
{
	const std::vector<const ComponentType*> types = ComponentTypes::All();
	EXPECT_GE(types.size(), 11u);
	for (const ComponentType* type : types)
	{
		const ComponentPtr made = ComponentTypes::Create(type->Name);
		ASSERT_TRUE(made) << type->Name;
		EXPECT_EQ(made->Type(), type->Name);

		std::set<std::string> names;
		for (const Property& property : type->Properties)
		{
			EXPECT_TRUE(names.insert(property.Name).second) << type->Name << "." << property.Name;
			EXPECT_TRUE(Properties::Equal(property, made->Object(), type->Defaults->Object()))
				<< type->Name << "." << property.Name;

			const json value = Properties::Read(property, made->Object());
			EXPECT_TRUE(Properties::Write(property, made->Object(), value))
				<< type->Name << "." << property.Name << " " << value;
			EXPECT_TRUE(Properties::Equal(property, made->Object(), type->Defaults->Object()))
				<< type->Name << "." << property.Name << ": its default is outside its own limits";
		}
	}
}

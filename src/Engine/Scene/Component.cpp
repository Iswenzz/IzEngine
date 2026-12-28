#include "Component.hpp"

#include "Engine/Assets/ShaderPart.hpp"
#include "Engine/Core/Base/Log.hpp"
#include "Engine/Play/Movement.hpp"
#include "Engine/Plugins/Registry.hpp"
#include "Engine/Renderer/3D/Pass.hpp"

namespace IzEngine::World
{
	using Assets::PartSlot;
	using Assets::ShaderParts;

	void ComponentDeleter::operator()(Component* component) const
	{
		if (component && Destroy)
			Destroy(component);
	}

	const void* Component::Object() const
	{
		return const_cast<Component*>(this)->Object();
	}

	static bool AddBuiltIn();

	static auto Types()
	{
		[[maybe_unused]] static const bool ready = AddBuiltIn();
		return Registry::All<ComponentType>();
	}

	static void Keep(ComponentType type)
	{
		type.Defaults = Ref<Component>(type.Create(), type.Destroy);
		const std::string plugin = type.Plugin;
		Registry::Add(plugin, std::move(type));
	}

	bool ComponentTypes::Add(ComponentType type)
	{
		if (type.Name.empty() || !type.Create || !type.Destroy || Find(type.Name))
		{
			Log::WriteLine(Channel::Error, "Component type {} is not usable or already there", type.Name);
			return false;
		}
		Keep(std::move(type));
		return true;
	}

	const ComponentType* ComponentTypes::Find(const std::string& name)
	{
		for (const Registered<ComponentType>& type : Types())
		{
			if (type.Item->Name == name)
				return type.Item;
		}
		return nullptr;
	}

	// By name.
	std::vector<const ComponentType*> ComponentTypes::All()
	{
		std::vector<const ComponentType*> all;
		for (const Registered<ComponentType>& type : Types())
			all.push_back(type.Item);

		std::ranges::sort(all, {}, &ComponentType::Name);
		return all;
	}

	ComponentPtr ComponentTypes::Create(const std::string& name)
	{
		const ComponentType* type = Find(name);
		return type ? ComponentPtr(type->Create(), ComponentDeleter{ type->Destroy }) : ComponentPtr();
	}

	template <typename T>
	static void BuiltIn(const char* label, const char* icon, const char* help, bool single = true)
	{
		ComponentType type;
		type.Name = T::TypeName;
		type.Label = label;
		type.Icon = icon;
		type.Help = help;
		type.Single = single;
		type.Create = []() -> Component* { return new T(); };
		type.Destroy = [](Component* component) { delete component; };
		type.Copy = [](const Component& component) -> Component*
		{ return new T(*static_cast<const T*>(component.Object())); };
		type.Properties = T::Describe();
		Keep(std::move(type));
	}

	static bool AddBuiltIn()
	{
		BuiltIn<MeshComponent>("Mesh", "cube", "Draws a mesh");
		BuiltIn<TerrainComponent>("Terrain", "mountain", "Ground kept as heights and painted layers");
		BuiltIn<LightComponent>("Light", "lightbulb", "A lamp, a spotlight or a second sun");
		BuiltIn<CameraComponent>("Camera", "video", "A place to look from");
		BuiltIn<EnvironmentComponent>("Environment", "sun", "Sun, sky, fog, water and the look of the picture");
		BuiltIn<ProbeComponent>("Reflection probe", "circle", "Captures its surroundings for reflections");
		BuiltIn<DecalComponent>("Decal", "stamp", "Paints a material onto what is inside its box");
		BuiltIn<EffectComponent>("Effect", "fire", "Where a particle effect plays");
		BuiltIn<SoundComponent>("Sound", "volume", "A sound at a point, or heard everywhere");
		BuiltIn<CollisionComponent>("Collision", "shield", "What stops a player");
		BuiltIn<BodyComponent>("Body", "cubes", "Falls, is pushed around, or stands in the way");
		BuiltIn<CharacterComponent>("Character", "person", "Walks, jumps and climbs stairs. The player is one");
		BuiltIn<DataComponent>("Data", "tag", "A game entity's class and keys");
		return true;
	}

	std::vector<Property> MeshComponent::Describe()
	{
		return {
			{ .Name = "Mesh",
				.Group = "Mesh",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&MeshComponent::Mesh>,
				.Asset = "Mesh" },
			{ .Name = "Material",
				.Group = "Mesh",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&MeshComponent::Material>,
				.Asset = "Material",
				.Help = "Replaces every material of the mesh" },
			{ .Name = "Bake",
				.Group = "Mesh",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&MeshComponent::Bake>,
				.Asset = "Bake",
				.Help = "Light baked into this placement's vertices" },
			{ .Name = "CastShadow",
				.Group = "Mesh",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&MeshComponent::CastShadow> },
			{ .Name = "Sky", .Group = "Mesh", .Type = PropertyType::Bool, .Access = AccessMember<&MeshComponent::Sky> },
			{ .Name = "Animation",
				.Group = "Animation",
				.Type = PropertyType::Int,
				.Access = AccessMember<&MeshComponent::Animation>,
				.Min = -1.0f,
				.Max = 4095.0f },
			{ .Name = "Playing",
				.Group = "Animation",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&MeshComponent::Playing> },
			{ .Name = "Speed",
				.Group = "Animation",
				.Access = AccessMember<&MeshComponent::Speed>,
				.Min = -10.0f,
				.Max = 10.0f },
		};
	}

	std::vector<Property> TerrainComponent::Describe()
	{
		return {
			{ .Name = "Mesh",
				.Group = "Terrain",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&TerrainComponent::Mesh>,
				.Asset = "Mesh" },
			{ .Name = "Data",
				.Group = "Terrain",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&TerrainComponent::Data>,
				.Asset = "Attachment",
				.ReadOnly = true },
			{ .Name = "CastShadow",
				.Group = "Terrain",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&TerrainComponent::CastShadow> },
		};
	}

	std::vector<Property> LightComponent::Describe()
	{
		return {
			{ .Name = "Kind",
				.Group = "Light",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&LightComponent::Kind>,
				.Options = { "Point", "Spot", "Directional" } },
			{ .Name = "Color",
				.Group = "Light",
				.Type = PropertyType::Color,
				.Access = AccessMember<&LightComponent::Color> },
			{ .Name = "Intensity",
				.Group = "Light",
				.Access = AccessMember<&LightComponent::Intensity>,
				.Max = 1000000.0f },
			{ .Name = "Range",
				.Group = "Light",
				.Access = AccessMember<&LightComponent::Range>,
				.Min = 0.01f,
				.Max = 100000.0f },
			{ .Name = "InnerAngle",
				.Group = "Light",
				.Access = AccessMember<&LightComponent::InnerAngle>,
				.Max = 180.0f },
			{ .Name = "OuterAngle",
				.Group = "Light",
				.Access = AccessMember<&LightComponent::OuterAngle>,
				.Max = 180.0f },
			{ .Name = "CastShadow",
				.Group = "Light",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&LightComponent::CastShadow> },
			{ .Name = "Windowed",
				.Group = "Light",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&LightComponent::Windowed>,
				.Help = "Ends smoothly at the range instead of fading by distance alone" },
		};
	}

	std::vector<Property> CameraComponent::Describe()
	{
		return {
			{ .Name = "FieldOfView",
				.Group = "Camera",
				.Access = AccessMember<&CameraComponent::FieldOfView>,
				.Min = 5.0f,
				.Max = 170.0f },
			{ .Name = "Near",
				.Group = "Camera",
				.Access = AccessMember<&CameraComponent::Near>,
				.Min = 0.001f,
				.Max = 1000.0f },
			{ .Name = "Far",
				.Group = "Camera",
				.Access = AccessMember<&CameraComponent::Far>,
				.Min = 1.0f,
				.Max = 1000000.0f },
			{ .Name = "Start",
				.Group = "Camera",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&CameraComponent::Start>,
				.Help = "The viewport starts here when the scene opens" },
		};
	}

	std::vector<Property> EnvironmentComponent::Describe()
	{
		using E = EnvironmentComponent;
		return {
			{ .Name = "SunDirection",
				.Group = "Sun",
				.Type = PropertyType::Vec3,
				.Access = AccessMember<&E::SunDirection>,
				.Help = "Points at the sun" },
			{ .Name = "SunColor", .Group = "Sun", .Type = PropertyType::Color, .Access = AccessMember<&E::SunColor> },
			{ .Name = "SunIntensity", .Group = "Sun", .Access = AccessMember<&E::SunIntensity>, .Max = 200.0f },
			{ .Name = "SunShadows",
				.Group = "Sun",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&E::SunShadows> },
			{ .Name = "AmbientColor",
				.Group = "Ambient",
				.Type = PropertyType::Color,
				.Access = AccessMember<&E::AmbientColor> },
			{ .Name = "AmbientIntensity",
				.Group = "Ambient",
				.Access = AccessMember<&E::AmbientIntensity>,
				.Max = 10.0f },
			{ .Name = "SkyLight", .Group = "Ambient", .Access = AccessMember<&E::SkyLight>, .Max = 10.0f },
			{ .Name = "Sky",
				.Group = "Sky",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&E::Sky>,
				.Options = { "Gradient", "Cube", "Color" } },
			{ .Name = "HorizonColor",
				.Group = "Sky",
				.Type = PropertyType::Color,
				.Access = AccessMember<&E::HorizonColor> },
			{ .Name = "ZenithColor",
				.Group = "Sky",
				.Type = PropertyType::Color,
				.Access = AccessMember<&E::ZenithColor> },
			{ .Name = "SkyMap",
				.Group = "Sky",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&E::SkyMap>,
				.Asset = "Texture" },
			{ .Name = "SkyRotation",
				.Group = "Sky",
				.Access = AccessMember<&E::SkyRotation>,
				.Min = -360.0f,
				.Max = 360.0f },
			{ .Name = "SkyTint", .Group = "Sky", .Type = PropertyType::Color, .Access = AccessMember<&E::SkyTint> },
			{ .Name = "SkyIntensity", .Group = "Sky", .Access = AccessMember<&E::SkyIntensity>, .Max = 100.0f },
			{ .Name = "Clouds", .Group = "Sky", .Type = PropertyType::Bool, .Access = AccessMember<&E::Clouds> },
			{ .Name = "Fog", .Group = "Fog", .Type = PropertyType::Bool, .Access = AccessMember<&E::Fog> },
			{ .Name = "FogColor", .Group = "Fog", .Type = PropertyType::Color, .Access = AccessMember<&E::FogColor> },
			{ .Name = "FogTopColor",
				.Group = "Fog",
				.Type = PropertyType::Color,
				.Access = AccessMember<&E::FogTopColor> },
			{ .Name = "FogStart", .Group = "Fog", .Access = AccessMember<&E::FogStart>, .Max = 100000.0f },
			{ .Name = "FogEnd", .Group = "Fog", .Access = AccessMember<&E::FogEnd>, .Min = 0.1f, .Max = 1000000.0f },
			{ .Name = "FogHeight",
				.Group = "Fog",
				.Access = AccessMember<&E::FogHeight>,
				.Min = -100000.0f,
				.Max = 100000.0f },
			{ .Name = "FogFalloff",
				.Group = "Fog",
				.Access = AccessMember<&E::FogFalloff>,
				.Max = 10.0f,
				.Step = 0.0001f },
			{ .Name = "Water", .Group = "Water", .Type = PropertyType::Bool, .Access = AccessMember<&E::Water> },
			{ .Name = "WaterLevel",
				.Group = "Water",
				.Access = AccessMember<&E::WaterLevel>,
				.Min = -100000.0f,
				.Max = 100000.0f },
			{ .Name = "WaterColor",
				.Group = "Water",
				.Type = PropertyType::Color,
				.Access = AccessMember<&E::WaterColor> },
			{ .Name = "AutoExposure",
				.Group = "Look",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&E::AutoExposure> },
			{ .Name = "Exposure", .Group = "Look", .Access = AccessMember<&E::Exposure>, .Min = 0.01f, .Max = 100.0f },
			{ .Name = "Tint", .Group = "Look", .Type = PropertyType::Color, .Access = AccessMember<&E::Tint> },
			{ .Name = "Brightness",
				.Group = "Look",
				.Access = AccessMember<&E::Brightness>,
				.Min = -1.0f,
				.Max = 1.0f },
			{ .Name = "Contrast", .Group = "Look", .Access = AccessMember<&E::Contrast>, .Min = -1.0f, .Max = 1.0f },
			{ .Name = "Saturation",
				.Group = "Look",
				.Access = AccessMember<&E::Saturation>,
				.Min = -1.0f,
				.Max = 1.0f },
			{ .Name = "Hue", .Group = "Look", .Access = AccessMember<&E::Hue>, .Min = -1.0f, .Max = 1.0f },
			{ .Name = "Vignette", .Group = "Look", .Access = AccessMember<&E::Vignette>, .Max = 4.0f },
			{ .Name = "Hour",
				.Group = "Look",
				.Access = AccessMember<&E::Hour>,
				.Max = 24.0f,
				.Help = "The time of day it was made for. Kept for exports; the picture does not change with it" },
			{ .Name = "Pipeline",
				.Group = "Look",
				.Type = PropertyType::String,
				.Access = AccessMember<&E::Pipeline>,
				.Help = "The passes a frame is made of",
				.Names = Render::Pipelines::Names },
			{ .Name = "Surface",
				.Group = "Look",
				.Type = PropertyType::Pick,
				.Access = AccessMember<&E::Surface>,
				.Help = "What every material shows that has no shader of its own",
				.Names = [] { return ShaderParts::Names(PartSlot::Surface); },
				.Parameters = [](const std::string& name)
				{ return ShaderParts::ParametersOf(PartSlot::Surface, name); } },
			{ .Name = "Lighting",
				.Group = "Look",
				.Type = PropertyType::Pick,
				.Access = AccessMember<&E::Lighting>,
				.Help = "How light falls on the scene",
				.Names = [] { return ShaderParts::Names(PartSlot::Lighting); },
				.Parameters = [](const std::string& name)
				{ return ShaderParts::ParametersOf(PartSlot::Lighting, name); } },
			{ .Name = "Tone",
				.Group = "Look",
				.Type = PropertyType::Pick,
				.Access = AccessMember<&E::Tone>,
				.Help = "How light turns into the colours of a screen",
				.Names = [] { return ShaderParts::Names(PartSlot::Tone); },
				.Parameters = [](const std::string& name) { return ShaderParts::ParametersOf(PartSlot::Tone, name); } },
			{ .Name = "Effects",
				.Group = "Look",
				.Type = PropertyType::Picks,
				.Access = AccessMember<&E::Effects>,
				.Help = "What is done to the finished picture, in this order",
				.Names = [] { return ShaderParts::Names(PartSlot::Effect); },
				.Parameters = [](const std::string& name)
				{ return ShaderParts::ParametersOf(PartSlot::Effect, name); } },
		};
	}

	std::vector<Property> ProbeComponent::Describe()
	{
		return {
			{ .Name = "Extent",
				.Group = "Probe",
				.Type = PropertyType::Vec3,
				.Access = AccessMember<&ProbeComponent::Extent> },
			{ .Name = "Falloff",
				.Group = "Probe",
				.Access = AccessMember<&ProbeComponent::Falloff>,
				.Min = 0.01f,
				.Max = 1.0f },
			{ .Name = "Intensity", .Group = "Probe", .Access = AccessMember<&ProbeComponent::Intensity>, .Max = 10.0f },
		};
	}

	std::vector<Property> DecalComponent::Describe()
	{
		return {
			{ .Name = "Material",
				.Group = "Decal",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&DecalComponent::Material>,
				.Asset = "Material" },
			{ .Name = "Opacity", .Group = "Decal", .Access = AccessMember<&DecalComponent::Opacity>, .Max = 1.0f },
			{ .Name = "Sort",
				.Group = "Decal",
				.Type = PropertyType::Int,
				.Access = AccessMember<&DecalComponent::Sort> },
		};
	}

	std::vector<Property> EffectComponent::Describe()
	{
		return {
			{ .Name = "Effect",
				.Group = "Effect",
				.Type = PropertyType::String,
				.Access = AccessMember<&EffectComponent::Effect> },
			{ .Name = "Kind",
				.Group = "Effect",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&EffectComponent::Kind>,
				.Options = { "Loop", "One shot" } },
			{ .Name = "Direction",
				.Group = "Effect",
				.Type = PropertyType::Vec3,
				.Access = AccessMember<&EffectComponent::Direction> },
			{ .Name = "Interval",
				.Group = "Effect",
				.Access = AccessMember<&EffectComponent::Interval>,
				.Max = 3600.0f },
			{ .Name = "Sound",
				.Group = "Effect",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&EffectComponent::Sound>,
				.Asset = "Sound" },
		};
	}

	std::vector<Property> SoundComponent::Describe()
	{
		return {
			{ .Name = "Sound",
				.Group = "Sound",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&SoundComponent::Sound>,
				.Asset = "Sound" },
			{ .Name = "Kind",
				.Group = "Sound",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&SoundComponent::Kind>,
				.Options = { "Point", "Music", "Ambience", "Cue" } },
			{ .Name = "Volume", .Group = "Sound", .Access = AccessMember<&SoundComponent::Volume>, .Max = 1.0f },
			{ .Name = "Radius", .Group = "Sound", .Access = AccessMember<&SoundComponent::Radius>, .Max = 100000.0f },
			{ .Name = "Interval", .Group = "Sound", .Access = AccessMember<&SoundComponent::Interval>, .Max = 3600.0f },
		};
	}

	std::vector<Property> CollisionComponent::Describe()
	{
		return {
			{ .Name = "Mesh",
				.Group = "Collision",
				.Type = PropertyType::Asset,
				.Access = AccessMember<&CollisionComponent::Mesh>,
				.Asset = "Mesh" },
			{ .Name = "Material",
				.Group = "Collision",
				.Type = PropertyType::String,
				.Access = AccessMember<&CollisionComponent::Material> },
			{ .Name = "Contents",
				.Group = "Collision",
				.Type = PropertyType::Int,
				.Access = AccessMember<&CollisionComponent::Contents> },
		};
	}

	std::vector<Property> BodyComponent::Describe()
	{
		return {
			{ .Name = "Motion",
				.Group = "Body",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&BodyComponent::Motion>,
				.Options = { "Static", "Dynamic", "Kinematic", "None" },
				.Help = "Stays, falls, is moved by something else and pushes, or stops nothing" },
			{ .Name = "Shape",
				.Group = "Body",
				.Type = PropertyType::Choice,
				.Access = AccessMember<&BodyComponent::Shape>,
				.Options = { "Auto", "Box", "Sphere", "Capsule", "Cylinder", "Hull", "Mesh" },
				.Help = "Auto takes the mesh as it is, or its hull when it moves" },
			{ .Name = "Size",
				.Group = "Body",
				.Type = PropertyType::Vec3,
				.Access = AccessMember<&BodyComponent::Size>,
				.Help = "From side to side. Zero takes the mesh's" },
			{ .Name = "Mass",
				.Group = "Body",
				.Access = AccessMember<&BodyComponent::Mass>,
				.Max = 1000000.0f,
				.Help = "In kilograms. Zero goes by its size" },
			{ .Name = "Friction", .Group = "Body", .Access = AccessMember<&BodyComponent::Friction>, .Max = 2.0f },
			{ .Name = "Bounce", .Group = "Body", .Access = AccessMember<&BodyComponent::Bounce>, .Max = 1.0f },
			{ .Name = "Trigger",
				.Group = "Body",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&BodyComponent::Trigger>,
				.Help = "Stops nothing. Game code is told what comes in and what goes out" },
		};
	}

	std::vector<Property> CharacterComponent::Describe()
	{
		using C = CharacterComponent;
		return {
			{ .Name = "Player",
				.Group = "Character",
				.Type = PropertyType::Bool,
				.Access = AccessMember<&C::Player>,
				.Help = "Does what the keys and the mouse say" },
			{ .Name = "Movement",
				.Group = "Character",
				.Type = PropertyType::String,
				.Access = AccessMember<&C::Movement>,
				.Help = "The way it moves. Plugins can add their own",
				.Names = Play::Movements::Names },
			{ .Name = "Speed", .Group = "Movement", .Access = AccessMember<&C::Speed>, .Max = 100.0f },
			{ .Name = "SprintSpeed", .Group = "Movement", .Access = AccessMember<&C::SprintSpeed>, .Max = 100.0f },
			{ .Name = "CrouchSpeed", .Group = "Movement", .Access = AccessMember<&C::CrouchSpeed>, .Max = 100.0f },
			{ .Name = "JumpHeight", .Group = "Movement", .Access = AccessMember<&C::JumpHeight>, .Max = 100.0f },
			{ .Name = "Gravity", .Group = "Movement", .Access = AccessMember<&C::Gravity>, .Max = 200.0f },
			{ .Name = "Radius", .Group = "Shape", .Access = AccessMember<&C::Radius>, .Min = 0.05f, .Max = 10.0f },
			{ .Name = "Height", .Group = "Shape", .Access = AccessMember<&C::Height>, .Min = 0.2f, .Max = 50.0f },
			{ .Name = "StepHeight",
				.Group = "Shape",
				.Access = AccessMember<&C::StepHeight>,
				.Max = 10.0f,
				.Help = "The highest stair it walks up" },
			{ .Name = "MaxSlope",
				.Group = "Shape",
				.Access = AccessMember<&C::MaxSlope>,
				.Max = 89.0f,
				.Help = "The steepest ground it can stand on, in degrees" },
		};
	}

	std::vector<Property> DataComponent::Describe()
	{
		return {
			{ .Name = "Class",
				.Group = "Data",
				.Type = PropertyType::String,
				.Access = AccessMember<&DataComponent::Class> },
			{ .Name = "Values",
				.Group = "Data",
				.Type = PropertyType::Pairs,
				.Access = AccessMember<&DataComponent::Values> },
		};
	}

	std::string UnknownComponent::Type() const
	{
		return Name;
	}

	void* UnknownComponent::Object()
	{
		return this;
	}
}

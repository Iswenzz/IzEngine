#pragma once
#include "Engine/Core/Reflection/Property.hpp"

#include "Engine/Core/Base/Ref.hpp"

namespace IzEngine::World
{
	class Entity;

	// Object is the most derived object, which a property's Access takes.
	class API Component
	{
	public:
		Entity* Owner = nullptr;
		bool Enabled = true;
		uint32_t Version = 1; // Raised after its values change, for whoever keeps something built from them.

		virtual ~Component() = default;
		virtual std::string Type() const = 0;
		virtual void* Object() = 0;
		const void* Object() const;
	};

	struct ComponentType
	{
		std::string Name;
		std::string Label;
		std::string Icon;
		std::string Help;
		bool Single = true;
		Component* (*Create)() = nullptr;
		void (*Destroy)(Component* component) = nullptr;
		Component* (*Copy)(const Component& component) = nullptr;
		std::vector<Property> Properties;
		std::string Plugin;
		Ref<Component> Defaults;
	};

	struct API ComponentDeleter
	{
		void (*Destroy)(Component* component) = nullptr;

		void operator()(Component* component) const;
	};

	using ComponentPtr = std::unique_ptr<Component, ComponentDeleter>;

	class API ComponentTypes
	{
	public:
		static bool Add(ComponentType type);
		static const ComponentType* Find(const std::string& name);
		static std::vector<const ComponentType*> All();
		static ComponentPtr Create(const std::string& name);

		template <typename T>
		static bool Add(std::string label, std::string icon, std::string help, std::string plugin = {},
			bool single = true)
		{
			ComponentType type;
			type.Name = T::TypeName;
			type.Label = std::move(label);
			type.Icon = std::move(icon);
			type.Help = std::move(help);
			type.Single = single;
			type.Plugin = std::move(plugin);
			type.Create = []() -> Component* { return new T(); };
			type.Destroy = [](Component* component) { delete component; };
			type.Copy = [](const Component& component) -> Component*
			{ return new T(*static_cast<const T*>(component.Object())); };
			type.Properties = T::Describe();
			return Add(std::move(type));
		}
	};

	template <typename T>
	class ComponentOf : public Component
	{
	public:
		std::string Type() const override
		{
			return T::TypeName;
		}

		void* Object() override
		{
			return static_cast<T*>(this);
		}
	};

	class API MeshComponent : public ComponentOf<MeshComponent>
	{
	public:
		static constexpr const char* TypeName = "Mesh";
		std::string Mesh;
		std::string Material;
		std::string Bake;
		bool CastShadow = true;
		bool Sky = false; // Drawn behind everything and always around the camera: a sky the game ships as a model.
		int Animation = 0;
		bool Playing = true;
		float Speed = 1.0f;
		float Time = 0.0f;

		static std::vector<Property> Describe();
	};

	// Ground kept as heights; Mesh is what is drawn.
	class API TerrainComponent : public ComponentOf<TerrainComponent>
	{
	public:
		static constexpr const char* TypeName = "Terrain";
		std::string Mesh;
		std::string Data;
		bool CastShadow = true;

		static std::vector<Property> Describe();
	};

	enum class LightKind : int
	{
		Point,
		Spot,
		Directional,
	};

	class API LightComponent : public ComponentOf<LightComponent>
	{
	public:
		static constexpr const char* TypeName = "Light";
		int Kind = 0;
		vec3 Color = vec3(1.0f);
		float Intensity = 1.0f;
		float Range = 10.0f;
		float InnerAngle = 30.0f;
		float OuterAngle = 45.0f;
		bool CastShadow = false;
		bool Windowed = true; // Fades by a smooth window over the range rather than by distance squared alone.

		static std::vector<Property> Describe();
	};

	class API CameraComponent : public ComponentOf<CameraComponent>
	{
	public:
		static constexpr const char* TypeName = "Camera";
		float FieldOfView = 60.0f;
		float Near = 0.1f;
		float Far = 50000.0f;
		bool Start = false;

		static std::vector<Property> Describe();
	};

	enum class SkyKind : int
	{
		Gradient,
		Cube,
		Color,
	};

	class API EnvironmentComponent : public ComponentOf<EnvironmentComponent>
	{
	public:
		static constexpr const char* TypeName = "Environment";
		vec3 SunDirection = vec3(0.4f, 0.8f, 0.45f);
		vec3 SunColor = vec3(1.0f, 0.96f, 0.88f);
		float SunIntensity = 3.0f;
		bool SunShadows = true;
		vec3 AmbientColor = vec3(0.28f, 0.30f, 0.30f);
		float AmbientIntensity = 0.0f;
		float SkyLight = 1.0f;

		int Sky = 0;
		vec3 HorizonColor = vec3(0.55f, 0.72f, 0.95f);
		vec3 ZenithColor = vec3(0.20f, 0.42f, 0.85f);
		std::string SkyMap;
		float SkyRotation = 0.0f;
		vec3 SkyTint = vec3(1.0f);
		float SkyIntensity = 1.0f;
		bool Clouds = true;

		bool Fog = false;
		vec3 FogColor = vec3(0.46f, 0.68f, 0.72f);
		vec3 FogTopColor = vec3(0.20f, 0.42f, 0.85f); // What the fog turns to when looking up.
		float FogStart = 32.0f;
		float FogEnd = 1500.0f;
		float FogHeight = 0.0f;
		float FogFalloff = 0.002f;

		bool Water = false;
		float WaterLevel = 0.0f;
		vec3 WaterColor = vec3(0.10f, 0.28f, 0.32f);

		bool AutoExposure = false;
		float Exposure = 1.0f;
		vec3 Tint = vec3(1.0f);
		float Brightness = 0.0f;
		float Contrast = 0.0f;
		float Saturation = 0.0f;
		float Hue = 0.0f;
		float Vignette = 0.0f;
		float Hour = 12.0f;

		std::string Pipeline;
		Pick Surface;
		Pick Lighting;
		Pick Tone;
		std::vector<Pick> Effects;

		static std::vector<Property> Describe();
	};

	class API ProbeComponent : public ComponentOf<ProbeComponent>
	{
	public:
		static constexpr const char* TypeName = "ReflectionProbe";
		vec3 Extent = vec3(10.0f);
		float Falloff = 0.2f;
		float Intensity = 1.0f;

		static std::vector<Property> Describe();
	};

	class API DecalComponent : public ComponentOf<DecalComponent>
	{
	public:
		static constexpr const char* TypeName = "Decal";
		std::string Material;
		float Opacity = 1.0f;
		int Sort = 0;

		static std::vector<Property> Describe();
	};

	enum class EffectKind : int
	{
		Loop,
		OneShot,
	};

	class API EffectComponent : public ComponentOf<EffectComponent>
	{
	public:
		static constexpr const char* TypeName = "Effect";
		std::string Effect;
		int Kind = 0;
		vec3 Direction = vec3(0.0f, 1.0f, 0.0f);
		float Interval = 0.0f;
		std::string Sound;

		static std::vector<Property> Describe();
	};

	enum class SoundKind : int
	{
		Point,
		Music,
		Ambience,
		Cue,
	};

	class API SoundComponent : public ComponentOf<SoundComponent>
	{
	public:
		static constexpr const char* TypeName = "Sound";
		std::string Sound;
		int Kind = 0;
		float Volume = 1.0f;
		float Radius = 0.0f;
		float Interval = 0.0f;

		static std::vector<Property> Describe();
	};

	class API CollisionComponent : public ComponentOf<CollisionComponent>
	{
	public:
		static constexpr const char* TypeName = "Collision";
		std::string Mesh;
		std::string Material;
		int Contents = 0;

		static std::vector<Property> Describe();
	};

	enum class BodyMotion : int
	{
		Static,
		Dynamic,
		Kinematic,
		None,
	};

	enum class BodyShape : int
	{
		Auto,
		Box,
		Sphere,
		Capsule,
		Cylinder,
		Hull,
		Mesh,
	};

	class API BodyComponent : public ComponentOf<BodyComponent>
	{
	public:
		static constexpr const char* TypeName = "Body";
		int Motion = static_cast<int>(BodyMotion::Dynamic);
		int Shape = 0;
		vec3 Size = vec3(0.0f);
		float Mass = 0.0f;
		float Friction = 0.5f;
		float Bounce = 0.0f;
		bool Trigger = false;

		static std::vector<Property> Describe();
	};

	// Stands with its feet where the entity is. A camera below it is its eyes.
	class API CharacterComponent : public ComponentOf<CharacterComponent>
	{
	public:
		static constexpr const char* TypeName = "Character";
		bool Player = true;
		std::string Movement = "Walk";
		float Speed = 5.0f;
		float SprintSpeed = 8.0f;
		float CrouchSpeed = 2.5f;
		float JumpHeight = 1.1f;
		float Gravity = 20.0f;
		float Radius = 0.35f;
		float Height = 1.8f;
		float StepHeight = 0.4f;
		float MaxSlope = 50.0f;

		static std::vector<Property> Describe();
	};

	class API DataComponent : public ComponentOf<DataComponent>
	{
	public:
		static constexpr const char* TypeName = "Data";
		std::string Class;
		Pairs Values;

		static std::vector<Property> Describe();
	};

	// Holds what a plugin that is not loaded would understand, so saving keeps it.
	class API UnknownComponent : public Component
	{
	public:
		std::string Name;
		nlohmann::json Values = nlohmann::json::object();

		std::string Type() const override;
		void* Object() override;
	};
}

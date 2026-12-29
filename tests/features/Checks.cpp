#include "Engine/Assets/ShaderPart.hpp"
#include "Engine/Assets/Shapes.hpp"
#include "Engine/Play/GameCode.hpp"
#include "Engine/Play/Movement.hpp"
#include "Engine/Play/Sounds.hpp"

// Uses everything that code of a game can use, each in the shortest way, and writes down what worked.
class Checks : public Play::BehaviourOf<Checks>
{
public:
	static constexpr const char* TypeName = "Checks";
	std::string Report; // A file that gets a line for each.

	static std::vector<Property> Describe()
	{
		return { { .Name = "Report", .Type = PropertyType::String, .Access = AccessMember<&Checks::Report> } };
	}

	void Begin(Play::Game& game) override
	{
		std::string missing;
		for (const World::ComponentType* type : World::ComponentTypes::All())
		{
			if (type->Plugin.empty() && game.Scene().Of(type->Name).empty())
				missing += type->Name + " ";
		}
		Tell("every component", missing.empty(), missing);
		Tell("a solver", game.Solver() && game.Space);
		Tell("a player", game.Player() && game.Player()->Find("Character"));
		Tell("the shapes", HasShapes(game));
		Tell("a shader of the scene", Assets::ShaderParts::Find(Assets::PartSlot::Tone, "Dusk"));
		Tell("systems", game.Find<Play::Behaviours>() && game.Find<Play::Sounds>());

		const vec3 above = vec3(Owner->World()[3]) + vec3(0.0f, 5.0f, 0.0f);
		Ball = game.Spawn("Ball", { .Position = above }).Id;
		Tell("a prefab", game.Scene().Find(Ball) && game.Scene().Find(Ball)->Find("Body"));

		game.MakeSound("tone", above, 0.5f, 60.0f);
		if (World::Entity* bell = game.Scene().FindByName("Bell"))
			game.MakeSound(*bell);
		if (World::Entity* walker = game.Scene().FindByName("Walker"))
			From = walker->World()[3];
	}

	void Step(Play::Game& game, float) override
	{
		World::Entity* ball = game.Scene().Find(Ball);
		if (game.Holds("Fire") && game.Holds("Wave"))
			Tell("actions that are held", true);
		if (game.Pressed("Wave"))
			Tell("an action that begins", true);

		if (Stage == 0 && game.Time() > 0.4f)
		{
			Stage++;
			Tell("gravity", game.Velocity(*ball).y < -2.0f);
			game.SetVelocity(*ball, vec3(0.0f, 1.0f, 0.0f));
			Tell("a velocity", game.Velocity(*ball).y > 0.9f);
			game.Push(*ball, vec3(0.0f, 0.0f, 0.0f));

			const vec3 here = Owner->World()[3];
			const std::optional<Play::Sight> sight = game.Trace(here + vec3(0.0f, 2.0f, 0.0f), here, ball);
			Tell("a trace", sight && sight->Entity == Owner && sight->Normal.y > 0.9f);

			const std::vector<Play::Surface> below = game.Around(here + vec3(0.0f, 0.3f, 0.0f), 0.3f);
			Tell("what is near", !below.empty() && below.front().Entity == Owner && below.front().Normal.y > 0.9f);

			const Play::Sounds* sounds = game.Find<Play::Sounds>();
			game.Save("Features", { { "Here", here.x } });
			Tell("what is saved", game.Load("Features")["Here"] == here.x && game.Load("Nothing").is_null());
			Tell("sounds", !game.Options().Mixer || !sounds->Heard().empty());
		}
		if (Stage == 1 && Landed)
		{
			Stage++;
			game.Place(*ball, vec3(Owner->World()[3]) + vec3(0.0f, 4.0f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
			Left = game.Time();
		}
		if (Stage == 2 && game.Time() > Left + 0.1f)
		{
			Stage++;
			Tell("a place", ball->World()[3].y > 3.0f);
			game.Destroy(*ball);
		}
		else if (Stage == 3 && !ball)
		{
			Stage++;
			Tell("what is destroyed", true);

			const World::Entity* walker = game.Scene().FindByName("Walker");
			Tell("a way of moving", walker && glm::distance(vec3(walker->World()[3]), From) > 0.5f);
		}
		else if (Stage == 4 && game.Time() > 2.5f)
		{
			Stage++;
			game.Enter("Next");
		}
	}

	void Frame(Play::Game& game, float) override
	{
		Tell("pictures between steps", game.Blend() >= 0.0f && game.Blend() <= 1.0f);
	}

	void Draw(Play::Game&) override
	{
		// Text is placed in units, of which a screen of any size is 480 high.
		const Rect2D back = Draw2D::Screen.ToPixels({ vec2(10.0f, 10.0f), vec2(150.0f, 28.0f) });
		Draw2D::DrawQuad(vec3(back.Position, 0.0f), back.Size, vec4(0.0f, 0.0f, 0.0f, 0.6f));
		Text(std::format("{} of them work", Told.size()), FONT_OPENSANS, 20.0f, 16.0f, 1.0f, vec4(1.0f)).Render();
		Tell("drawing", true);
	}

	void Touched(Play::Game&, const Play::Contact& contact) override
	{
		if (!contact.Other || contact.Other->Id != Ball)
			return;
		Landed = true;
		Tell("a touch", contact.Speed > 1.0f);
	}

	void Parted(Play::Game&, const Play::Contact& contact) override
	{
		if (contact.Other && contact.Other->Id == Ball)
			Tell("a touch that ends", true);
	}

private:
	static bool HasShapes(const Play::Game& game)
	{
		const std::vector<std::string> names = { "Cube", "Sphere", "Cylinder", "Ramp", "Plane" };
		return std::ranges::all_of(names,
			[&](const std::string& name) { return game.Scene().Library.Contains(Assets::Shapes::Prefix + name); });
	}

	World::EntityId Ball = 0;
	vec3 From = vec3(0.0f);
	std::set<std::string> Told;
	int Stage = 0;
	bool Landed = false;
	float Left = 0.0f;

	void Tell(const std::string& what, bool good, const std::string& detail = {})
	{
		if (Told.insert(what).second)
			std::ofstream(Report, std::ios::app) << (good ? "good " : "BAD ") << what << ' ' << detail << '\n';
	}
};

IZ_BEHAVIOUR(Checks, "list-check", "Tries everything that code of a game can use");

// Waits in the scene that this one goes to.
class Arrival : public Play::BehaviourOf<Arrival>
{
public:
	static constexpr const char* TypeName = "Arrival";
	std::string Report;

	static std::vector<Property> Describe()
	{
		return { { .Name = "Report", .Type = PropertyType::String, .Access = AccessMember<&Arrival::Report> } };
	}

	void Begin(Play::Game& game) override
	{
		const bool whole = !game.Scene().Of("Environment").empty() && !game.Scene().FindByName("Checks");
		std::ofstream(Report, std::ios::app) << (whole ? "good" : "BAD") << " another scene \n";
	}
};

IZ_BEHAVIOUR(Arrival, "door-open", "Says that the game came here");

// A way of moving for characters, and a key.
static const bool Parts = Play::GameParts::Add(
	[](PluginContext& context)
	{
		context.Add(Play::Movement{ "March", "Always ahead",
			[](Play::MovementStep& step) { step.Velocity = step.Heading * vec3(0.0f, 0.0f, -step.Character.Speed); } });
		context.Add(Play::Action{ "Wave", "Says hello", { Key_G } });
	});

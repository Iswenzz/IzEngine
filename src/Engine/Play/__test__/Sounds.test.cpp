#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Play/Behaviour.hpp"
#include "Engine/Play/Sounds.hpp"

using namespace IzEngine;
using namespace IzEngine::Play;
using World::SoundKind;

// Half a second of nothing much, as a WAV file.
static Ref<Assets::Sound> Hum(const std::string& id)
{
	const Ref<Assets::Sound> sound = Assets::Sound::Create();
	sound->Id = "test/" + id;
	sound->Name = id;
	constexpr uint32_t rate = 8000, bytes = rate;
	const uint32_t header[] = { 0x46464952, 36 + bytes, 0x45564157, 0x20746D66, 16, 0x00010001, rate, rate * 2,
		0x00100002, 0x61746164, bytes };
	sound->Data.resize(sizeof(header) + bytes, 1);
	std::memcpy(sound->Data.data(), header, sizeof(header));
	return sound;
}

struct SoundsTest : testing::Test
{
	World::Scene Level;
	std::string Error;
	Ref<Audio::Mixer> Mix = Audio::Drivers::Find()->Create({ .Silent = true }, Error);

	void SetUp() override
	{
		for (const char* name : { "Wind", "Bird", "Song" })
			Level.Library.Add(Hum(name));
	}

	World::Entity& Add(const std::string& name, SoundKind kind, const vec3& at = {}, float radius = 0.0f,
		float interval = 0.0f)
	{
		World::Entity& entity = Level.Create(name);
		entity.SetLocal({ .Position = at });
		auto& sound = *entity.Add<World::SoundComponent>();
		sound.Sound = "test/" + name;
		sound.Kind = static_cast<int>(kind);
		sound.Radius = radius;
		sound.Interval = interval;
		return entity;
	}

	GameOptions Options() const
	{
		return { .Mixer = Mix };
	}

	static std::vector<std::string> Heard(const Game& game)
	{
		return game.Find<Sounds>()->Heard();
	}

	using Names = std::vector<std::string>;
};

TEST_F(SoundsTest, OnlyWhatIsNearIsHeard)
{
	World::Entity& wind = Add("Wind", SoundKind::Point, vec3(30.0f, 0.0f, 0.0f), 10.0f);
	Add("Song", SoundKind::Music, vec3(5000.0f, 0.0f, 0.0f));
	Add("Bird", SoundKind::Cue);
	Game game(Level, Options());
	game.Update(0.1f);
	EXPECT_EQ(Heard(game), Names{ "test/Song" });

	wind.SetLocal({ .Position = game.View.Position + vec3(4.0f, 0.0f, 0.0f) });
	for (int i = 0; i < 20; i++)
		game.Update(0.1f);
	EXPECT_EQ(Heard(game), (Names{ "test/Song", "test/Wind" }));

	wind.Visible = false;
	game.Update(0.1f);
	EXPECT_EQ(Heard(game), Names{ "test/Song" });
}

TEST_F(SoundsTest, AnIntervalLeavesPauses)
{
	Add("Bird", SoundKind::Ambience, {}, 0.0f, 3.0f);
	Game game(Level, Options());
	int heard = 0;
	int starts = 0;
	bool before = false;
	for (int i = 0; i < 1200; i++)
	{
		game.Update(0.05f);
		const bool now = !Heard(game).empty();
		heard += now;
		starts += now && !before;
		before = now;
	}
	EXPECT_GT(starts, 15);
	EXPECT_LT(starts, 60);
	EXPECT_LT(heard, 600);
}

TEST_F(SoundsTest, CodeMakesSoundsByIdNameOrEntity)
{
	const World::Entity& bird = Add("Bird", SoundKind::Cue);
	Game game(Level, Options());
	game.MakeSound("Wind");
	game.MakeSound("test/Song", vec3(1.0f, 0.0f, 0.0f), 0.5f);
	game.MakeSound(bird);
	game.MakeSound("Nothing of that name");
	EXPECT_EQ(Heard(game), (Names{ "Wind", "test/Bird", "test/Song" }));

	for (int i = 0; i < 10; i++)
		game.Update(0.1f);
	EXPECT_EQ(Heard(game), Names{});
}

TEST_F(SoundsTest, TheNearestOfManyAreHeard)
{
	for (int i = 0; i < 200; i++)
		Add("Wind", SoundKind::Point, vec3(static_cast<float>(i), 0.0f, 0.0f), 1000.0f);
	Game game(Level, Options());
	game.Update(0.1f);
	EXPECT_EQ(Heard(game).size(), Sounds::MostVoices);
}

TEST_F(SoundsTest, AGameWithoutAMixerIsQuiet)
{
	Add("Song", SoundKind::Music);
	Game game(Level);
	game.MakeSound("Song");
	game.Update(0.1f);
	EXPECT_EQ(Heard(game), Names{});
}

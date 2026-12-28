#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Audio/Audio.hpp"

using namespace IzEngine;
using namespace IzEngine::Audio;

// A tone as a WAV file of one channel.
static Ref<Assets::Sound> Tone(float seconds, uint32_t rate = 22050)
{
	const uint32_t count = static_cast<uint32_t>(seconds * static_cast<float>(rate));
	const Ref<Assets::Sound> sound = Assets::Sound::Create();
	sound->Id = "tone";
	const auto put = [&](auto value)
	{
		const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
		sound->Data.insert(sound->Data.end(), bytes, bytes + sizeof(value));
	};
	const auto text = [&](std::string_view name) { sound->Data.insert(sound->Data.end(), name.begin(), name.end()); };

	text("RIFF"), put(36 + count * 2), text("WAVEfmt "), put(16u);
	put(uint16_t(1)), put(uint16_t(1)), put(rate), put(rate * 2), put(uint16_t(2)), put(uint16_t(16));
	text("data"), put(count * 2);
	for (uint32_t i = 0; i < count; i++)
		put(static_cast<int16_t>(16000.0 * std::sin(i * 440.0 * glm::two_pi<double>() / rate)));
	return sound;
}

struct AudioTest : testing::Test
{
	std::string Error;
	Scope<Mixer> Mix = Drivers::Find("MiniAudio")->Create({ .Silent = true }, Error);

	// How loud each side is.
	vec2 Loudness(float seconds)
	{
		std::vector<float> samples;
		Mix->Advance(seconds, &samples);
		vec2 sum(0.0f);
		for (size_t i = 0; i + 1 < samples.size(); i += 2)
			sum += vec2(samples[i] * samples[i], samples[i + 1] * samples[i + 1]);
		return glm::sqrt(sum / std::max(static_cast<float>(samples.size() / 2), 1.0f));
	}
};

TEST_F(AudioTest, PlaysToItsEndAndThenIsOver)
{
	const Scope<Voice> voice = Mix->Play({ .Sound = Tone(0.5f) }, Error);
	ASSERT_TRUE(voice) << Error;
	const vec2 loud = Loudness(0.25f);
	EXPECT_NEAR(loud.x, 16000.0f / 32768.0f / std::sqrt(2.0f), 0.02f);
	EXPECT_NEAR(loud.y, loud.x, 1e-3f);
	EXPECT_FALSE(voice->IsOver());
	Loudness(0.5f);
	EXPECT_TRUE(voice->IsOver());
	EXPECT_LT(Loudness(0.1f).x, 1e-4f);
}

TEST_F(AudioTest, GoesOnForEverInALoop)
{
	const Scope<Voice> voice = Mix->Play({ .Sound = Tone(0.1f), .Volume = 0.5f, .Loop = true }, Error);
	Loudness(1.0f);
	EXPECT_FALSE(voice->IsOver());
	EXPECT_NEAR(Loudness(0.2f).x, 16000.0f / 32768.0f / std::sqrt(2.0f) / 2.0f, 0.02f);
}

// Whoever looks along -Z has X on the right.
TEST_F(AudioTest, ComesFromWhereItIs)
{
	Mix->Listen(vec3(0.0f), vec3(0.0f, 0.0f, -1.0f), vec3(0.0f, 1.0f, 0.0f));
	const Scope<Voice> voice =
		Mix->Play({ .Sound = Tone(1.0f), .Position = vec3(5.0f, 0.0f, 0.0f), .Radius = 20.0f, .Loop = true }, Error);
	const vec2 right = Loudness(0.3f);
	EXPECT_GT(right.y, right.x * 1.5f);

	voice->Place(vec3(-5.0f, 0.0f, 0.0f));
	Loudness(0.1f);
	const vec2 left = Loudness(0.3f);
	EXPECT_GT(left.x, left.y * 1.5f);

	Mix->Listen(vec3(0.0f), vec3(0.0f, 0.0f, 1.0f), vec3(0.0f, 1.0f, 0.0f));
	Loudness(0.1f);
	const vec2 turned = Loudness(0.3f);
	EXPECT_GT(turned.y, turned.x * 1.5f);
}

TEST_F(AudioTest, IsSofterFarAwayAndSilentBeyondItsRadius)
{
	const Scope<Voice> voice =
		Mix->Play({ .Sound = Tone(1.0f), .Position = vec3(0.0f, 0.0f, -1.0f), .Radius = 20.0f, .Loop = true }, Error);
	const float near = Loudness(0.3f).x;
	voice->Place(vec3(0.0f, 0.0f, -11.0f));
	Loudness(0.1f);
	const float half = Loudness(0.3f).x;
	voice->Place(vec3(0.0f, 0.0f, -21.0f));
	Loudness(0.1f);
	EXPECT_NEAR(half, near * 0.5f, near * 0.05f);
	EXPECT_LT(Loudness(0.3f).x, 1e-4f);
}

TEST_F(AudioTest, StandsStillWhilePaused)
{
	const Scope<Voice> voice = Mix->Play({ .Sound = Tone(0.2f) }, Error);
	Mix->SetPaused(true);
	Loudness(1.0f);
	EXPECT_FALSE(voice->IsOver());
	Mix->SetPaused(false);
	EXPECT_GT(Loudness(0.1f).x, 0.1f);
}

TEST_F(AudioTest, RefusesWhatIsNoSound)
{
	EXPECT_FALSE(Mix->Play({}, Error));
	EXPECT_FALSE(Error.empty());

	const Ref<Assets::Sound> noise = Assets::Sound::Create();
	noise->Id = "noise";
	for (int i = 0; i < 5000; i++)
		noise->Data.push_back(static_cast<uint8_t>(i * 7));
	EXPECT_FALSE(Mix->Play({ .Sound = noise }, Error));
	EXPECT_TRUE(Error.contains("noise"));
}

TEST_F(AudioTest, VoicesMayOutliveTheirMixer)
{
	const Scope<Voice> voice = Mix->Play({ .Sound = Tone(0.2f), .Loop = true }, Error);
	Mix.reset();
	voice->SetVolume(0.5f);
	EXPECT_FALSE(voice->IsOver());
}

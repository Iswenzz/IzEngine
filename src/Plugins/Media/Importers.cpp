#include "Importers.hpp"

#include "Engine/Assets/Images.hpp"
#include "Engine/Assets/Panorama.hpp"
#include "Engine/Assets/Shapes.hpp"
#include "Engine/Audio/Audio.hpp"
#include "Engine/Core/Utils/StringUtils.hpp"

namespace IzEngine::Media
{
	static std::filesystem::path PathOf(const ImportRequest& request)
	{
		return std::u8string(request.Path.begin(), request.Path.end());
	}

	static std::string NameOf(const std::filesystem::path& path)
	{
		const std::u8string name = path.stem().u8string();
		return { name.begin(), name.end() };
	}

	SoundImporter::SoundImporter()
	{
		Name = "sound";
		Label = "Sound";
		Extensions = { ".wav", ".mp3", ".ogg", ".flac" };
	}

	void SoundImporter::Import(const ImportRequest& request, World::Scene& scene, JobContext&)
	{
		const std::filesystem::path path = PathOf(request);
		std::ifstream file(path, std::ios::binary);
		if (!file)
			throw std::runtime_error(std::format("could not open {}", request.Path));

		const Ref<Assets::Sound> sound = Assets::Sound::Create();
		sound->Name = NameOf(path);
		sound->Id = std::format("{}/sound/{}", request.Prefix, sound->Name);
		sound->Source = request.Path;
		sound->Format = StringUtils::ToLower(path.extension().string()).substr(1);
		sound->Data.assign(std::istreambuf_iterator<char>(file), {});

		std::string error = "the file is no sound";
		const Audio::Driver* driver = Audio::Drivers::Find();
		const Scope<Audio::Mixer> mixer = driver ? driver->Create({ .Silent = true }, error) : nullptr;
		if (mixer && !mixer->Play({ .Sound = sound }, error))
			throw std::runtime_error(error);

		scene.Name = sound->Name;
		scene.Library.Add(sound);
		scene.Create(sound->Name).Add<World::SoundComponent>()->Sound = sound->Id;
	}

	SkyImporter::SkyImporter()
	{
		Name = "sky";
		Label = "Sky";
		Extensions = { ".hdr" };
	}

	void SkyImporter::Import(const ImportRequest& request, World::Scene& scene, JobContext& job)
	{
		std::ifstream file(PathOf(request), std::ios::binary);
		if (!file)
			throw std::runtime_error(std::format("could not open {}", request.Path));

		std::string error;
		const std::vector<uint8_t> bytes{ std::istreambuf_iterator<char>(file), {} };
		std::optional<Assets::Panorama> picture = Assets::Panorama::Decode(bytes, error);
		if (!picture)
			throw std::runtime_error(error);

		job.Progress(0.5f, "Looking for the sun");
		const std::optional<Assets::PanoramaSun> sun = picture->TakeSun();
		const Ref<Assets::Texture> cube = picture->Cube();
		cube->Source = request.Path;
		scene.Name = cube->Name = NameOf(PathOf(request));
		cube->Id = std::format("{}/texture/{}", request.Prefix, scene.Name);
		scene.Library.Add(cube);

		auto* sky = scene.Create("Environment").Add<World::EnvironmentComponent>();
		sky->Sky = static_cast<int>(World::SkyKind::Cube);
		sky->SkyMap = cube->Id;
		sky->SunIntensity = sun ? sun->Intensity : 0.0f;
		if (sun)
		{
			sky->SunDirection = sun->Direction;
			sky->SunColor = sun->Color;
		}
	}

	PictureImporter::PictureImporter()
	{
		Name = "picture";
		Label = "Picture";
		Extensions = { ".png", ".jpg", ".jpeg", ".bmp", ".dds" };
	}

	void PictureImporter::Import(const ImportRequest& request, World::Scene& scene, JobContext&)
	{
		std::string error;
		const Ref<Assets::Texture> texture = Assets::Images::Load(PathOf(request), error);
		if (!texture)
			throw std::runtime_error(error);

		scene.Name = texture->Name = NameOf(PathOf(request));
		texture->Id = std::format("{}/texture/{}", request.Prefix, scene.Name);
		scene.Library.Add(texture);

		const Ref<Assets::Material> material = Assets::Material::Create();
		material->Name = scene.Name;
		material->Id = std::format("{}/material/{}", request.Prefix, scene.Name);
		material->ColorMap = texture->Id;
		material->TwoSided = true;
		if (texture->HasAlpha)
			material->Blending = static_cast<int>(Assets::Blending::Alpha);
		scene.Library.Add(material);

		const Ref<Assets::Mesh> board =
			Assets::Shapes::Plane(std::format("{}/mesh/{}", request.Prefix, scene.Name), 1.0f, material->Id);
		board->Name = scene.Name;
		scene.Library.Add(board);

		// It lies on the ground as it is made; a picture hangs.
		World::Entity& entity = scene.Create(scene.Name);
		entity.Add<World::MeshComponent>()->Mesh = board->Id;
		entity.SetLocal({ .Position = vec3(0.0f, 0.5f, 0.0f),
			.Rotation = glm::angleAxis(glm::half_pi<float>(), vec3(1.0f, 0.0f, 0.0f)),
			.Scale = vec3(static_cast<float>(texture->Width) / static_cast<float>(texture->Height), 1.0f, 1.0f) });
	}
}

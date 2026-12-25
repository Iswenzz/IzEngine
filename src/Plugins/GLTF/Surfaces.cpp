#include "Builder.hpp"

#include "Engine/Assets/Images.hpp"

namespace IzEngine::GLTF
{
	using nlohmann::json;

	// glTF's factors are linear light; the engine multiplies colours as pictures store them.
	static vec3 Stored(const vec3& linear)
	{
		return glm::pow(glm::max(linear, vec3(0.0f)), vec3(1.0f / 2.2f));
	}

	Mapping Builder::Layout(const json& texture)
	{
		Mapping layout;
		layout.Set = Read::Whole(texture, "texCoord", 0);
		const json& moved = Read::Extension(texture, "KHR_texture_transform");
		layout.Set = Read::Whole(moved, "texCoord", layout.Set);
		Read::Numbers(moved, "offset", { &layout.Offset.x, 2 });
		Read::Numbers(moved, "scale", { &layout.Scale.x, 2 });
		layout.Rotation = Read::Number(moved, "rotation", 0.0f);
		return layout;
	}

	static void Convert(std::vector<uint8_t>& pixels, PictureUse use)
	{
		if (use == PictureUse::Values)
			return;

		// Green points up in glTF's normal maps and down in the engine's, as in the games it reads.
		if (use == PictureUse::Bumps)
		{
			for (size_t i = 1; i < pixels.size(); i += 4)
				pixels[i] = static_cast<uint8_t>(255 - pixels[i]);
			return;
		}
		// The engine's curve is a plain power; sRGB differs from it in the dark.
		static const std::array<uint8_t, 256> table = []
		{
			std::array<uint8_t, 256> made = {};
			for (int i = 0; i < 256; i++)
			{
				const float value = static_cast<float>(i) / 255.0f;
				const float linear = value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
				made[static_cast<size_t>(i)] = static_cast<uint8_t>(std::pow(linear, 1.0f / 2.2f) * 255.0f + 0.5f);
			}
			return made;
		}();
		for (size_t i = 0; i < pixels.size(); i++)
		{
			if (i % 4 != 3)
				pixels[i] = table[pixels[i]];
		}
	}

	Sampling Builder::Sampler(int64_t texture)
	{
		const int64_t sampler = Read::Whole(File.Item("textures", texture), "sampler", -1);
		if (sampler < 0)
			return {};

		const json& how = File.Item("samplers", sampler);
		const auto wrap = [](int64_t value)
		{
			return static_cast<int>(value == 33071 ? Assets::Wrap::Clamp
					: value == 33648			   ? Assets::Wrap::Mirror
												   : Assets::Wrap::Repeat);
		};
		return { wrap(Read::Whole(how, "wrapS", 10497)), wrap(Read::Whole(how, "wrapT", 10497)),
			Read::Whole(how, "magFilter", 9729) == 9728 };
	}

	// Empty when it cannot be read: a missing picture does not stop the import.
	std::string Builder::Picture(int64_t index, PictureUse use)
	{
		if (index < 0)
			return {};

		const int64_t source = Read::Whole(File.Item("textures", index), "source", -1);
		if (source < 0)
		{
			File.Warn(std::format("Texture {} has no picture this importer can read", index));
			return {};
		}
		static constexpr const char* names[] = { "color", "values", "bumps" };
		const std::string key = std::format("{} {}", source, names[static_cast<int>(use)]);

		if (const auto it = Pictures.find(key); it != Pictures.end())
			return it->second;

		std::string& id = Pictures[key];
		std::string error;
		const std::string name = Read::Text(File.Item("images", source), "name");

		try
		{
			if (const Ref<Assets::Texture> picture = Assets::Images::Decode(File.Picture(source), error))
			{
				Convert(picture->Data, use);
				id = Unique(names[static_cast<int>(use)], name, source);
				picture->Id = id;
				picture->Name = name;
				picture->Source = Request.Path;
				Scene.Library.Add(picture);
			}
		}
		catch (const std::runtime_error& failure)
		{
			error = failure.what();
		}
		if (id.empty())
			File.Warn(std::format("Picture {}: {}", source, error));
		return id;
	}

	// The engine keeps occlusion, roughness and metal in one picture, so two are put together here.
	std::string Builder::SurfacePicture(int64_t occlusion, int64_t metal, Assets::Material& material)
	{
		const std::string a = Picture(occlusion, PictureUse::Values);
		const std::string b = Picture(metal, PictureUse::Values);

		if (a == b || a.empty())
		{
			// The red of a picture that only has roughness and metal means nothing.
			if (a.empty())
				material.OcclusionStrength = 0.0f;
			return b;
		}
		std::string& id = Pictures[a + "|" + b];
		if (!id.empty())
			return id;

		const Ref<Assets::Texture> red = Scene.Library.FindTexture(a);
		const Ref<Assets::Texture> rest = Scene.Library.FindTexture(b);
		const Ref<Assets::Texture> both = Assets::Texture::Create();

		both->Width = std::max(red->Width, rest ? rest->Width : 1);
		both->Height = std::max(red->Height, rest ? rest->Height : 1);
		both->Data.assign(static_cast<size_t>(both->Width) * both->Height * 4, 255);

		const auto at = [&](const Assets::Texture& from, uint32_t x, uint32_t y)
		{
			const size_t column = static_cast<size_t>(x) * from.Width / both->Width;
			const size_t row = static_cast<size_t>(y) * from.Height / both->Height;
			return from.Data.data() + (row * from.Width + column) * 4;
		};
		for (uint32_t y = 0; y < both->Height; y++)
		{
			for (uint32_t x = 0; x < both->Width; x++)
			{
				uint8_t* out = both->Data.data() + (static_cast<size_t>(y) * both->Width + x) * 4;
				out[0] = at(*red, x, y)[0];
				if (rest)
				{
					out[1] = at(*rest, x, y)[1];
					out[2] = at(*rest, x, y)[2];
				}
			}
		}
		Assets::Images::MakeMips(*both);
		id = Unique("picture", red->Name + " surface", occlusion);
		both->Id = id;
		both->Name = red->Name + " surface";
		both->Source = Request.Path;
		Scene.Library.Add(both);
		return id;
	}

	const Surface& Builder::Material(int64_t index)
	{
		if (const auto it = Surfaces.find(index); it != Surfaces.end())
			return it->second;

		static const json plain = json::object();
		const json& item = index < 0 ? plain : File.Item("materials", index);
		const Ref<Assets::Material> material = Assets::Material::Create();
		Surface surface;

		const json& metal = Read::Object(item, "pbrMetallicRoughness");
		vec4 color(1.0f);

		Read::Numbers(metal, "baseColorFactor", { &color.x, 4 });
		material->Color = vec4(Stored(vec3(color)), color.w);
		material->Metallic = Read::Number(metal, "metallicFactor", 1.0f);
		material->Roughness = Read::Number(metal, "roughnessFactor", 1.0f);
		Read::Numbers(item, "emissiveFactor", { &material->Emissive.x, 3 });
		material->Emissive *=
			Read::Number(Read::Extension(item, "KHR_materials_emissive_strength"), "emissiveStrength", 1.0f);
		material->TwoSided = Read::Flag(item, "doubleSided", false);

		const std::string alpha = Read::Text(item, "alphaMode", "OPAQUE");
		if (alpha == "MASK")
			material->AlphaCutoff = Read::Number(item, "alphaCutoff", 0.5f);
		else if (alpha == "BLEND")
			material->Blending = static_cast<int>(Assets::Blending::Alpha);
		else
			material->Color.w = 1.0f;
		if (Read::Object(item, "extensions").contains("KHR_materials_unlit"))
			material->Shading = static_cast<int>(Assets::Shading::Unlit);

		// The engine's Specular of 0.5 is glass's four percent, an index of refraction of 1.5.
		const float bend = Read::Number(Read::Extension(item, "KHR_materials_ior"), "ior", 1.5f);
		const float mirror = (bend - 1.0f) / std::max(bend + 1.0f, 1e-3f);
		const json& shine = Read::Extension(item, "KHR_materials_specular");

		material->Specular =
			std::clamp(mirror * mirror / 0.08f * Read::Number(shine, "specularFactor", 1.0f), 0.0f, 1.0f);
		if (shine.contains("specularTexture") || shine.contains("specularColorTexture")
			|| shine.contains("specularColorFactor"))
			File.Warn("Pictures and colours of reflections were left out; only their strength is used");

		// One layout and one sampler have to do for every picture of a material; the colour's are seen most.
		std::optional<Mapping> layout;
		std::optional<Sampling> sampling;
		const auto texture = [&](const json& owner, const char* key)
		{
			const json& used = Read::Object(owner, key);
			const int64_t number = Read::Whole(used, "index", -1);

			if (number < 0)
				return number;

			const Mapping mapping = Layout(used);
			if (layout && *layout != mapping)
				File.Warn("A material lays its pictures on in different ways; all of them now lie like the first");

			layout = layout.value_or(mapping);
			const Sampling how = Sampler(number);
			if (sampling && *sampling != how)
				File.Warn("A material repeats its pictures in different ways; all of them now repeat like the first");

			sampling = sampling.value_or(how);
			return number;
		};
		const json& normal = Read::Object(item, "normalTexture");
		const json& occlusion = Read::Object(item, "occlusionTexture");

		material->ColorMap = Picture(texture(metal, "baseColorTexture"), PictureUse::Color);
		material->NormalMap = Picture(texture(item, "normalTexture"), PictureUse::Bumps);
		material->NormalScale = Read::Number(normal, "scale", 1.0f);
		material->OcclusionStrength = Read::Number(occlusion, "strength", 1.0f);

		// One with a layout of its own is a bake: lying like the colour, it would darken the wrong places.
		const bool baked = layout && Read::Whole(occlusion, "index", -1) >= 0 && Layout(occlusion) != *layout;
		if (baked)
			File.Warn("Occlusion that does not lie on the model like its colour was left out");

		const int64_t shade = baked ? -1 : texture(item, "occlusionTexture");
		material->SurfaceMap = SurfacePicture(shade, texture(metal, "metallicRoughnessTexture"), *material);
		material->EmissiveMap = Picture(texture(item, "emissiveTexture"), PictureUse::Color);

		const Sampling how = sampling.value_or(Sampling());
		material->WrapU = how.WrapU;
		material->WrapV = how.WrapV;
		material->PointSampled = how.PointSampled;
		surface.Layout = layout.value_or(Mapping());

		if (surface.Layout.Rotation == 0.0f)
		{
			material->Offset = surface.Layout.Offset;
			material->Scale = surface.Layout.Scale;
			surface.Layout = { .Set = surface.Layout.Set };
		}
		material->Name = Read::Text(item, "name", index < 0 ? "Default" : std::format("Material {}", index));
		material->Id = surface.Material = Unique("material", material->Name, index);
		material->Source = Request.Path;
		Scene.Library.Add(material);
		return Surfaces[index] = surface;
	}
}

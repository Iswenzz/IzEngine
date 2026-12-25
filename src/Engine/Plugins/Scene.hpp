#pragma once
#include "Engine/Core/System/Jobs.hpp"
#include "Engine/Renderer/Device/Device.hpp"
#include "Engine/Scene/Scene.hpp"

namespace IzEngine
{
	struct ImportRequest
	{
		std::string Path;
		nlohmann::json Options = nlohmann::json::object();
		// Starts every asset id the import makes, so two imports never clash.
		std::string Prefix;
	};

	// Import fills an empty scene on a background thread, and throws or calls Fail if it cannot.
	class API Importer
	{
	public:
		using Kind = Importer;

		std::string Name;
		std::string Label;
		// With the dot and in lower case; empty for one that is not opened by file.
		std::vector<std::string> Extensions;

		virtual ~Importer() = default;
		virtual void Import(const ImportRequest& request, World::Scene& scene, JobContext& job) = 0;

		static Importer* For(const std::filesystem::path& file);
	};

	struct ExportRequest
	{
		std::filesystem::path Path;
		nlohmann::json Options = nlohmann::json::object();
	};

	// Refusal says why it cannot, or nothing. Begin runs on the main thread: it takes what it needs from
	// the scene and returns the slow part.
	class API Exporter
	{
	public:
		using Kind = Exporter;

		std::string Name;
		std::string Label;
		std::string Extension;

		virtual ~Exporter() = default;
		virtual std::string Refusal(const World::Scene& scene) const;
		virtual std::function<void(JobContext&)> Begin(const World::Scene& scene, const ExportRequest& request) = 0;
	};

	// Thumbnail makes a square RGBA picture on the main thread, or returns false for the icon alone.
	class API AssetType
	{
	public:
		using Kind = AssetType;

		std::string Name;
		std::string Label;
		std::string Icon;

		virtual ~AssetType() = default;
		virtual bool Thumbnail(const Assets::Asset& asset, uint32_t size, std::vector<uint8_t>& pixels);
	};

	enum class PassStage : int
	{
		AfterOpaque,
		AfterTransparent,
		AfterPost,
	};

	struct PassContext
	{
		RHI::Device& Device;
		const World::Scene& Scene;
		RHI::Texture* Color = nullptr;
		RHI::Texture* Depth = nullptr;
		mat4 View = mat4(1.0f);
		mat4 Projection = mat4(1.0f);
		vec3 Eye = vec3(0.0f);
		uint32_t Width = 0;
		uint32_t Height = 0;
		float Time = 0.0f;
	};

	class API RenderPass
	{
	public:
		using Kind = RenderPass;

		std::string Name;
		PassStage Stage = PassStage::AfterTransparent;
		bool Enabled = true;

		virtual ~RenderPass() = default;
		virtual void Draw(const PassContext& context) = 0;
	};
}

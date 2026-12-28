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
		std::string Prefix; // Starts every asset id the import makes, so two imports never clash.
	};

	// Import fills an empty scene on a background thread, and throws or calls Fail if it cannot.
	class API Importer
	{
	public:
		using Kind = Importer;

		std::string Name;
		std::string Label;
		std::vector<std::string> Extensions; // With the dot, in lower case; empty for one that is not opened by file.

		virtual ~Importer() = default;
		virtual void Import(const ImportRequest& request, World::Scene& scene, JobContext& job) = 0;

		static Importer* For(const std::filesystem::path& file);
	};

	// A scene's file only names what it shows. Reads that again from the scene's sources.
	class API SourceReader
	{
	public:
		std::set<std::string> Plugins;	  // Whose code reads it.
		std::vector<std::string> Missing; // What could not be read, and why.

		explicit SourceReader(const World::Scene& scene); // On the main thread, like Give.
		void Read(JobContext& job);
		void Give(World::Scene& scene);

	private:
		std::vector<std::pair<Importer*, ImportRequest>> Imports;
		World::Scene Assets;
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
		virtual std::vector<Parameter> Options() const; // What a request may say, to be asked for first.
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
}

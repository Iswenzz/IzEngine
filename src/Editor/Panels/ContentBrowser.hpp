#pragma once
#include "Editor/Core/Session.hpp"

#include "Engine/Backend/ImGUI/Base.hpp"

namespace IzEngine::Editor
{
	struct ThumbnailEntry
	{
		uint32_t Version = 0;
		uint64_t Used = 0;
		Ref<RHI::Texture> Picture;
	};

	class Thumbnails
	{
	public:
		static constexpr uint32_t Size = 128;

		explicit Thumbnails(Session& session);
		RHI::Texture* Find(const Ref<Assets::Asset>& asset);
		void Pump();
		void Clear();
		size_t Count() const;

	private:
		Session& Work;
		std::unordered_map<std::string, ThumbnailEntry> Made;
		std::deque<std::string> Wanted;
		uint64_t Frame = 0;
		bool Stale = false;

		Ref<RHI::Texture> Make(const Assets::Asset& asset) const;
		Ref<RHI::Texture> Upload(const Assets::Texture& texture) const;
	};

	struct AssetFolder
	{
		std::map<std::string, AssetFolder> Inside;
		size_t Count = 0;
	};

	struct AssetTile
	{
		std::string Id;
		std::string Label;
		std::string Kind;
		uint64_t Bytes = 0;
		bool IsFolder = false;
	};

	class ContentBrowser : public Panel
	{
	public:
		Editor::Thumbnails Thumbnails;

		explicit ContentBrowser(Session& session);
		void Draw(IEditor& editor) override;
		void Show(const std::string& id);
		void Forget();
		const std::string& Selected() const;

		static void RegisterTypes();

	private:
		Session& Work;
		AssetFolder Root;
		std::string Current;
		std::vector<std::string> Trail;
		std::string Search;
		std::set<std::string> Kinds;
		std::vector<AssetTile> Tiles;
		std::string Chosen;
		uint32_t Version = 0;
		bool Stale = true;
		bool AsList = false;
		bool Jump = false;
		float TileSize = 92.0f;

		void Rebuild();
		void DrawTree(const AssetFolder& folder, const std::string& path, const std::string& name);
		void DrawBar();
		void DrawTiles();
		void DrawList();
		void DrawTileMenu(const AssetTile& tile);
		void DrawTip(const AssetTile& tile) const;
		void Handle(const AssetTile& tile);
		void Enter(const std::string& path);
	};

	class AssetPanel : public Panel
	{
	public:
		AssetPanel(Session& session, ContentBrowser& browser);
		void Draw(IEditor& editor) override;

	private:
		Session& Work;
		ContentBrowser& Browser;
		std::string Search;
	};
}

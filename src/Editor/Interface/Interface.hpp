#pragma once
#include "Editor/Panels/ContentBrowser.hpp"
#include "Editor/Panels/Outliner.hpp"
#include "Editor/Panels/Panels.hpp"
#include "Editor/Viewport/Viewport.hpp"

namespace IzEngine::Editor
{
	struct Question
	{
		std::string Title;
		std::string Text;
		std::vector<std::pair<std::string, std::function<void()>>> Answers;
		std::function<bool()> Holds;
	};

	class Interface
	{
	public:
		explicit Interface(Session& session);
		~Interface();

		void Frame(float delta);
		Viewport& View();
		void OfferRecovery();
		void Refresh(const std::string& plugin = "");
		void KeepPanels();
		void SaveSettings();
		void LoadSettings();

	private:
		Session& Work;
		Viewport* Scene = nullptr;
		Outliner* Tree = nullptr;
		ContentBrowser* Content = nullptr;
		std::deque<Question> Questions;
		bool Closing = false;
		std::vector<std::filesystem::path> Arrived;
		std::string Layout;
		bool ResetLayout = false;
		std::map<std::string, bool> OpenAtFirst;
		bool OnlyViewport = false;
		bool Searching = false;
		std::string SearchText;
		int SearchAt = 0;
		std::deque<std::string> Focus;
		int Settling = 3;
		std::string LayoutName;
		float ContentScale = 1.0f;
		std::vector<std::filesystem::path> Recent;
		std::filesystem::path Known;

		void AddPanels();
		void AddCommands();
		void AddMenus();
		void Ask(Question question);
		void AskFile(const std::string& question, const std::function<void(const std::filesystem::path&)>& action);
		void Remember(const std::filesystem::path& file);
		void TakeArrived();

		void DrawMenus();
		void DrawMenu(const std::string& path);
		void DrawExtras(const std::string& path);
		void DrawToolbar();
		void DrawStatusBar();
		void DrawPanels();
		void DrawQuestions();
		void DrawSearch();
		void BuildLayout(uint32_t dock);
		static uint32_t DockOf(DockSide side);
		std::filesystem::path LayoutFile(const std::string& name) const;
	};
}

#pragma once
#include "ContentBrowser.hpp"
#include "Editor/Viewport/Viewport.hpp"

namespace IzEngine::Editor
{
	enum class LogKind : uint8_t
	{
		Output,
		Notice,
		Warning,
		Failure,
	};

	struct LogLine
	{
		std::string Text;
		std::string Time;
		LogKind Kind = LogKind::Output;
		// As drawn last, 0 for one that was not.
		float Height = 0.0f;
	};

	class OutputLog : public Panel
	{
	public:
		static constexpr size_t MaxLines = 8000;

		OutputLog();
		void Draw(IEditor& editor) override;
		static void Hear(const std::string& text);
		static std::vector<LogLine> Last(size_t count);
		static size_t Failures();
		static uint64_t Count();
		static void Clear();

	private:
		static inline std::mutex Guard;
		static inline std::deque<LogLine> Lines;
		static inline size_t Failed = 0;
		static inline uint64_t Written = 0;
		static inline float Cut = 0.0f;

		std::string Search;
		bool Follow = true;
		bool Wrap = false;
		bool Shown[4] = { true, true, true, true };
		uint64_t Seen = 0;
		float Scroll = 0.0f;
	};

	class HistoryPanel : public Panel
	{
	public:
		explicit HistoryPanel(Session& session);
		void Draw(IEditor& editor) override;

	private:
		Session& Work;
	};

	class PluginsPanel : public Panel
	{
	public:
		explicit PluginsPanel(Session& session);
		void Draw(IEditor& editor) override;

	private:
		Session& Work;
		std::string Search;
	};

	class PreferencesPanel : public Panel
	{
	public:
		explicit PreferencesPanel(Session& session);
		void Draw(IEditor& editor) override;

	private:
		Session& Work;
		std::string Page = "General";
		std::string Search;
		std::string Listening;

		void DrawGeneral();
		void DrawViewport();
		void DrawShortcuts();
	};

	class StatisticsPanel : public Panel
	{
	public:
		StatisticsPanel(Session& session, Viewport& view);
		void Draw(IEditor& editor) override;

	private:
		Session& Work;
		Viewport& View;
		std::vector<float> Times;
	};

	class JobsPanel : public Panel
	{
	public:
		JobsPanel();
		void Draw(IEditor& editor) override;
	};

	class ControlsPanel : public Panel
	{
	public:
		ControlsPanel();
		void Draw(IEditor& editor) override;
	};
}

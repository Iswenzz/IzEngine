#pragma once
#include "App.hpp"

namespace IzEngine::Editor
{
	// The script is JSON: {"api": "dx11", "software": false, "steps": [{"do": "open", ...}, ...]}.
	// With "window": [width, height] the interface is drawn too, into a window that is never shown.
	class Batch
	{
	public:
		Batch(Session& session, std::filesystem::path folder, App* app = nullptr);

		nlohmann::json Step(const nlohmann::json& step);
		nlohmann::json Play(const nlohmann::json& step);
		nlohmann::json Act(const nlohmann::json& step);
		void BuildCode();
		nlohmann::json Coded() const;
		RHI::Format Draw(const nlohmann::json& step, std::vector<uint8_t>& pixels, nlohmann::json& result);
		Camera CameraFrom(const nlohmann::json& step) const;
		void Settle(size_t noticed);
		static vec3 VectorFrom(const nlohmann::json& value);
		static int Run(const std::filesystem::path& script, const std::filesystem::path& report);

	private:
		Session& Work;
		std::filesystem::path Folder;

		App* Whole = nullptr;

		nlohmann::json Shoot(const nlohmann::json& step);
		nlohmann::json Picture(const nlohmann::json& step);
		nlohmann::json Measure(const nlohmann::json& step);
		nlohmann::json Standing() const;
		nlohmann::json Describe() const;
		std::filesystem::path Resolve(const std::string& path) const;
	};
}

#pragma once
#include "Editor/Core/Session.hpp"

namespace IzEngine::Editor
{
	class AssetPicker
	{
	public:
		static constexpr const char* Payload = "IzAsset";

		static bool Draw(const char* id, const std::string& kind, std::string& value, Session& session,
			bool readOnly = false);
	};
}

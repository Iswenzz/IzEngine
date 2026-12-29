#pragma once
#include "Editor/Core/Session.hpp"

namespace IzEngine::Editor
{
	// What the open game is like as a program of its own.
	class PackagePanel : public Panel
	{
	public:
		explicit PackagePanel(Session& session);
		void Draw(IEditor& editor) override;

	private:
		Session& Work;
	};
}

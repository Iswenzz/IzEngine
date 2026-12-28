#pragma once
#include "Engine/Plugins/Scene.hpp"

namespace IzEngine::Media
{
	// A sound that is heard from where its entity stands.
	class SoundImporter : public Importer
	{
	public:
		SoundImporter();
		void Import(const ImportRequest& request, World::Scene& scene, JobContext& job) override;
	};

	// A picture of everything around, as the sky of a scene and the light that comes from it.
	class SkyImporter : public Importer
	{
	public:
		SkyImporter();
		void Import(const ImportRequest& request, World::Scene& scene, JobContext& job) override;
	};

	// A picture on a board as wide as it is, one metre high.
	class PictureImporter : public Importer
	{
	public:
		PictureImporter();
		void Import(const ImportRequest& request, World::Scene& scene, JobContext& job) override;
	};
}

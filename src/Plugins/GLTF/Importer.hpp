#pragma once
#include "Engine/Plugins/Scene.hpp"

namespace IzEngine::GLTF
{
	// Options: "Scene", the number of the scene to open; "LightScale", for files whose lamps count in lumens;
	// "Environment", false to leave out the sky and the sun.
	class GLTFImporter : public Importer
	{
	public:
		static constexpr const char* ReportType = "glTF";

		GLTFImporter();
		void Import(const ImportRequest& request, World::Scene& scene, JobContext& job) override;
	};
}

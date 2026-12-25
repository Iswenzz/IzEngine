#include "Importer.hpp"

#include "Builder.hpp"

namespace IzEngine::GLTF
{
	GLTFImporter::GLTFImporter()
	{
		Name = "gltf";
		Label = "glTF";
		Extensions = { ".gltf", ".glb" };
	}

	// Runs on a background thread. Throwing is how an importer fails: the Editor shows the text.
	void GLTFImporter::Import(const ImportRequest& request, World::Scene& scene, JobContext& job)
	{
		const std::u8string path(request.Path.begin(), request.Path.end());
		job.Progress(0.0f, "Reading the file");
		Document file;
		file.Open(path);
		Builder(file, request, scene, job).Build();
		scene.Name = std::filesystem::path(path).stem().string();
	}
}

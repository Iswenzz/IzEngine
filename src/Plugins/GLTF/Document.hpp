#pragma once
#include "Engine/Core/Base.hpp"

#include <nlohmann/json.hpp>

namespace IzEngine::GLTF
{
	struct Table
	{
		size_t Count = 0;
		int Width = 0;
		std::vector<float> Values;

		const float* Row(size_t index) const;
	};

	class Read
	{
	public:
		static float Number(const nlohmann::json& object, const char* key, float fallback);
		static int64_t Whole(const nlohmann::json& object, const char* key, int64_t fallback);
		static std::string Text(const nlohmann::json& object, const char* key, const std::string& fallback = {});
		static bool Flag(const nlohmann::json& object, const char* key, bool fallback);
		static bool Numbers(const nlohmann::json& object, const char* key, std::span<float> values);
		static const nlohmann::json& Object(const nlohmann::json& object, const char* key);
		static const nlohmann::json& List(const nlohmann::json& object, const char* key);
		static const nlohmann::json& Extension(const nlohmann::json& object, const char* name);
	};

	// What it hands out has been checked against its buffers' sizes; what does not fit throws std::runtime_error.
	class Document
	{
	public:
		nlohmann::json Root;
		std::vector<std::string> Warnings;

		void Open(const std::filesystem::path& path);
		size_t Count(const char* list) const;
		const nlohmann::json& Item(const char* list, int64_t index) const;
		Table Numbers(int64_t accessor, int width) const;
		std::vector<uint32_t> Indices(int64_t accessor) const;
		std::vector<uint8_t> Picture(int64_t image) const;
		void Warn(const std::string& text);

	private:
		std::filesystem::path Folder;
		std::vector<std::vector<uint8_t>> Buffers;

		std::span<const uint8_t> View(int64_t index, size_t& stride) const;
		std::vector<uint8_t> Fetch(const std::string& uri) const;
		std::vector<double> Elements(const nlohmann::json& accessor, int width, bool whole) const;
	};
}

#pragma once
#include "Font.hpp"
#include "Textures.hpp"

#include "Engine/Core/Math/Canvas.hpp"
#include "Engine/Renderer/Camera/Camera.hpp"

// windows.h maps DrawText to DrawTextA, which renames the method below in any file that includes it first.
#undef DrawText

namespace IzEngine
{
	struct Draw2DStatistics
	{
		uint32_t DrawCalls = 0;
		uint32_t QuadCount = 0;
		uint32_t LineCount = 0;

		uint32_t GetTotalVertexCount() const;
		uint32_t GetTotalIndexCount() const;
	};

	// Draws into the targets that are set when it ends.
	class API Draw2D
	{
	public:
		static inline Canvas Screen;

		static bool Initialize(RHI::Device& device);
		static void Shutdown();
		static RHI::Device* Device();

		static void Begin(const vec2& size);
		static void Begin(const Camera& camera, const vec2& size);
		static void Begin(const mat4& viewProjection);
		static void End();
		static void Into(RHI::Texture& target, const std::function<void()>& draw);

		static void PushClip(const Rect2D& pixels);
		static void PopClip();

		static void DrawQuad(const vec3& position, const vec2& size, const vec4& color);
		static void DrawQuad(const vec3& position, const vec2& size, const Ref<RHI::Texture>& texture,
			const vec4& color);
		static void DrawQuad(const vec3& position, const vec2& size, float rotation, const vec4& color);
		static void DrawQuad(const vec3& position, const vec2& size, float rotation, const Ref<RHI::Texture>& texture,
			const vec4& color);

		static void DrawLine(const vec3& start, const vec3& end, const vec4& color);
		static void DrawRect(const vec3& position, const vec2& size, const vec4& color);
		static void DrawText(const std::string& text, const Ref<Font>& font, const vec3& position, const vec4& color,
			const vec2& skew = vec2(0.0f));
		static vec2 GetTextSize(const std::string& text, const Ref<Font>& font);

		static Draw2DStatistics GetStatistics();
		static void ResetStatistics();

	private:
		static void Flush();
	};
}

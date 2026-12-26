#pragma once
#include "Engine/Backend/ImGUI/UI/UIDesc.hpp"
#include "Engine/Core/Common.hpp"
#include "Engine/Renderer/Device/Device.hpp"

namespace IzEngine
{
	class Painter;

	class API Renderer
	{
	public:
		static inline bool Active = false;
		static inline bool VSync = false;
		static inline bool Restarts = true; // Makes another device when this one is gone, if resources can follow.
		static inline vec4 Background = vec4(0.0f, 0.0f, 0.0f, 1.0f);

		static bool Initialize(const RHI::DeviceDesc& desc = {}, const UIDesc& ui = {});
		static void Shutdown();
		static bool Restart();
		static RHI::Device* Device();

		static bool Ready();
		static void Begin();
		static void End();
		static void Frame();
		static void Build();
		static void Draw();
		static bool Picture(std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height);

		static void BeforeReset();
		static bool AfterReset();

	private:
		static Scope<RHI::Device> Create();
		static bool Prepare();
		static Ref<RHI::Texture> Target();
	};
}

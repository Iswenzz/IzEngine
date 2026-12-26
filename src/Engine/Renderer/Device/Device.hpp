#pragma once
#include "Buffer.hpp"
#include "Program.hpp"
#include "Readback.hpp"
#include "Texture.hpp"

namespace IzEngine::RHI
{
	constexpr uint32_t ConstantSlots = 4;
	// Registers a constant slot may hold, and where it starts in shader model 3's one flat file.
	constexpr uint32_t ConstantRegisters[ConstantSlots] = { 80, 48, 32, 60 };
	constexpr uint32_t ConstantBase[ConstantSlots] = { 0, 80, 128, 160 };
	constexpr uint32_t TextureSlots = 24;
	constexpr uint32_t SamplerSlots = 16;
	constexpr uint32_t StreamSlots = 3;

	// Every call comes from the thread that made it, except texture and buffer creation on DX11.
	// On a device of somebody else, BackBuffer is what its owner was drawing into when the frame began.
	// IsGone is lost for good: no Restore brings it back, only a new device.
	// BeforeReset and AfterReset are for the owner of a device this one is attached to, around its own reset.
	class API Device
	{
	public:
		RHI::Api Api = Api::DX11;
		RHI::Caps Caps;
		DeviceStats Stats;
		uint32_t Generation = 0; // Counts restores: what was drawn into a texture before one is gone.

		virtual ~Device() = default;
		static Scope<Device> Create(const DeviceDesc& desc);

		virtual Ref<Texture> CreateTexture(const TextureDesc& desc, std::span<const TextureData> data = {}) = 0;
		virtual Ref<Buffer> CreateBuffer(const BufferDesc& desc, const void* data = nullptr) = 0;
		virtual Ref<Program> CreateProgram(const ProgramDesc& desc) = 0;
		virtual void UpdateBuffer(Buffer& buffer, const void* data, uint32_t size) = 0;
		virtual void UpdateTexture(Texture& texture, uint32_t mip, uint32_t layer, const TextureData& data,
			const Rect* area = nullptr) = 0;
		virtual void GenerateMips(Texture& texture) = 0;
		virtual void Copy(Texture& target, Texture& source) = 0;
		virtual Ref<Readback> Read(Texture& texture, uint32_t mip = 0, uint32_t layer = 0) = 0;

		virtual void SetTargets(std::span<const TargetView> colors, const TargetView& depth = {}) = 0;
		virtual void ClearColor(uint32_t index, const vec4& color) = 0;
		virtual void ClearDepth(float depth) = 0;
		virtual void SetViewport(const Rect& rect) = 0;
		virtual void SetScissor(const Rect& rect) = 0;

		virtual void SetProgram(Program* program) = 0;
		virtual void SetState(const RenderState& state) = 0;
		virtual void SetTopology(Topology topology) = 0;
		virtual void SetVertexBuffer(uint32_t slot, Buffer* buffer, uint32_t offset = 0) = 0;
		virtual void SetIndexBuffer(Buffer* buffer) = 0;
		virtual void SetConstants(uint32_t slot, const void* data, uint32_t size) = 0;
		virtual void SetTexture(uint32_t slot, Texture* texture, const Sampler& sampler = {}) = 0;
		virtual void SetBuffer(uint32_t slot, Buffer* buffer) = 0;
		virtual void SetStorage(uint32_t slot, Texture* texture, uint32_t mip = 0) = 0;
		virtual void SetStorage(uint32_t slot, Buffer* buffer) = 0;

		virtual void Draw(uint32_t vertices, uint32_t first = 0) = 0;
		virtual void DrawIndexed(uint32_t indices, uint32_t first = 0, uint32_t instances = 1,
			uint32_t firstInstance = 0) = 0;
		virtual void Dispatch(uint32_t x, uint32_t y, uint32_t z) = 0;

		virtual void BeginFrame() = 0;
		virtual void EndFrame() = 0;
		virtual void BeginTimer(const std::string& name) = 0;
		virtual void EndTimer() = 0;
		virtual const std::vector<TimerResult>& Timers() const = 0;

		virtual Ref<Texture> BackBuffer() = 0;
		virtual void Resize(uint32_t width, uint32_t height) = 0;
		virtual void Present(bool vsync) = 0;

		virtual bool IsLost() const = 0;
		virtual bool IsGone() const = 0;
		virtual bool Restore(bool force = false) = 0;
		virtual void BeforeReset() = 0;
		virtual bool AfterReset() = 0;
		virtual std::vector<std::string> Messages() = 0;

		virtual void* NativeDevice() const = 0;
		virtual void* NativeContext() const = 0;
	};
}

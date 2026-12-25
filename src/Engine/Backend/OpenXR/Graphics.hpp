#pragma once
#include "Base.hpp"

namespace IzEngine
{
	// In the graphics API's own values, and whether BGRA pixels need their red and blue swapped.
	struct XRFormat
	{
		int64_t Format = 0;
		bool Swizzle = false;
	};

	// An image is handed over in 64 bits, which holds a pointer, and a Vulkan handle even in a 32-bit process.
	class API XRGraphics
	{
	public:
		virtual ~XRGraphics() = default;

		virtual const char* Extension() const = 0;
		virtual bool Initialize(XrInstance instance, XrSystemId system, std::string& error) = 0;
		virtual void Shutdown() = 0;
		virtual const void* Binding() const = 0;
		virtual std::span<const XRFormat> Formats() const = 0;
		virtual bool Images(XrSwapchain swapchain, std::vector<uint64_t>& images) = 0;
		virtual void Lock();
		virtual void Unlock();
	};
}

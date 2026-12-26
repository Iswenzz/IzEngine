#pragma once
#include "Types.hpp"

namespace IzEngine::RHI
{
	// IsAlive is false once the device it was made on is gone: it draws nothing any more.
	class API Texture
	{
	public:
		TextureDesc Desc;

		virtual ~Texture() = default;
		virtual void* Native() const = 0;
		virtual bool IsAlive() const = 0;
	};

	struct TargetView
	{
		RHI::Texture* Texture = nullptr;
		uint32_t Mip = 0;
		uint32_t Layer = 0;
	};
}

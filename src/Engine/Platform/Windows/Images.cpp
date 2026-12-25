#include "Base.hpp"

#include "Engine/Assets/Images.hpp"

#include <wincodec.h>
#include <wrl/client.h>

namespace IzEngine::Assets
{
	using Microsoft::WRL::ComPtr;

	class Codec
	{
	public:
		ComPtr<IWICImagingFactory> Factory;

		Codec()
		{
			Started = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
			CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&Factory));
		}

		~Codec()
		{
			Factory.Reset();
			if (Started)
				CoUninitialize();
		}

	private:
		bool Started = false;
	};

	bool Images::Unpack(std::span<const uint8_t> file, Texture& texture, std::string& error)
	{
		const Codec codec;
		ComPtr<IWICStream> stream;
		ComPtr<IWICBitmapDecoder> decoder;
		ComPtr<IWICBitmapFrameDecode> frame;

		if (!codec.Factory || file.empty() || file.size() > UINT32_MAX || FAILED(codec.Factory->CreateStream(&stream))
			|| FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(file.data()), static_cast<DWORD>(file.size())))
			|| FAILED(
				codec.Factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder))
			|| FAILED(decoder->GetFrame(0, &frame)))
		{
			error = "not a picture Windows can read";
			return false;
		}
		UINT width = 0;
		UINT height = 0;

		frame->GetSize(&width, &height);
		if (!width || !height || width > MaxSide || height > MaxSide)
		{
			error = std::format("a picture of {} x {} is not usable", width, height);
			return false;
		}
		ComPtr<IWICFormatConverter> converter;
		texture.Width = width;
		texture.Height = height;
		texture.Data.resize(static_cast<size_t>(width) * height * 4);

		if (FAILED(codec.Factory->CreateFormatConverter(&converter))
			|| FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr,
				0.0, WICBitmapPaletteTypeCustom))
			|| FAILED(
				converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(texture.Data.size()), texture.Data.data())))
		{
			error = "the picture is damaged";
			return false;
		}
		return true;
	}

	std::vector<uint8_t> Images::EncodePng(std::span<const uint8_t> rgba, uint32_t width, uint32_t height,
		std::string& error)
	{
		const Codec codec;
		ComPtr<IStream> stream;
		ComPtr<IWICBitmapEncoder> encoder;
		ComPtr<IWICBitmapFrameEncode> frame;
		ComPtr<IWICBitmap> bitmap;
		std::vector<uint8_t> out;

		// Windows writes a PNG as BGRA, so the picture goes through a bitmap that says what it is.
		if (!codec.Factory || rgba.size() < static_cast<size_t>(width) * height * 4 || !width || !height
			|| FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))
			|| FAILED(codec.Factory->CreateBitmapFromMemory(width, height, GUID_WICPixelFormat32bppRGBA, width * 4,
				width * height * 4, const_cast<BYTE*>(rgba.data()), &bitmap))
			|| FAILED(codec.Factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder))
			|| FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache))
			|| FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr))
			|| FAILED(frame->SetSize(width, height)) || FAILED(frame->WriteSource(bitmap.Get(), nullptr))
			|| FAILED(frame->Commit()) || FAILED(encoder->Commit()))
		{
			error = "Windows could not write the PNG";
			return out;
		}
		STATSTG info = {};
		HGLOBAL memory = nullptr;

		stream->Stat(&info, STATFLAG_NONAME);
		GetHGlobalFromStream(stream.Get(), &memory);

		if (const auto* bytes = static_cast<const uint8_t*>(GlobalLock(memory)))
		{
			out.assign(bytes, bytes + info.cbSize.QuadPart);
			GlobalUnlock(memory);
		}
		return out;
	}
}

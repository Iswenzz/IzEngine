#include "Example.hpp"

int APIENTRY WinMain(HINSTANCE, HINSTANCE, PSTR arguments, int)
{
	return Example({ .Api = RHI::Api::DX9, .VSync = true, .ReadableDepth = true }).Run(arguments);
}

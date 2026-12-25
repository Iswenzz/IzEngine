#include "Graphics.hpp"

namespace IzEngine
{
	// The runtime may submit to the graphics queue inside some of its calls, so a queue another thread
	// submits to has to be held for them.
	void XRGraphics::Lock() { }

	void XRGraphics::Unlock() { }
}

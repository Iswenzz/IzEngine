// The lighting in use stands here. A scene or a material that names another gets this file written anew, see Look.cpp.
namespace Physical
{
	#include "Physical.hlsli"
}
#define LIGHT_REACH Physical::Reach
#define LIGHT_DIRECT Physical::Direct
#define LIGHT_AMBIENT Physical::Ambient

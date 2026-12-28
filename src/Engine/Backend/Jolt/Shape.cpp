#include "Space.hpp"

#include "Convert.hpp"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/RegisterTypes.h>

namespace IzEngine::Physics
{
	constexpr float Thinnest = 0.005f;

	// Its tables stay until the program ends: shapes and spaces may go in any order.
	void JoltShape::Prepare()
	{
		static std::once_flag once;
		std::call_once(once,
			[]
			{
				JPH::RegisterDefaultAllocator();
				JPH::Factory::sInstance = new JPH::Factory();
				JPH::RegisterTypes();
			});
	}

	static JPH::Shape::ShapeResult Make(const ShapeDesc& desc)
	{
		const vec3 half = glm::max(glm::abs(desc.Size) * 0.5f, vec3(Thinnest));
		const float edge = std::min(0.02f, std::min({ half.x, half.y, half.z }) * 0.5f);
		const float around = std::max(half.x, half.z);

		switch (desc.Kind)
		{
		case ShapeKind::Box:
			return JPH::BoxShapeSettings(ToJolt(half), edge).Create();
		case ShapeKind::Sphere:
			return JPH::SphereShapeSettings(std::max({ half.x, half.y, half.z })).Create();
		case ShapeKind::Capsule:
			return half.y - around > Thinnest ? JPH::CapsuleShapeSettings(half.y - around, around).Create()
											  : JPH::SphereShapeSettings(std::max(half.y, around)).Create();
		case ShapeKind::Cylinder:
			return JPH::CylinderShapeSettings(half.y, around, edge).Create();
		case ShapeKind::Hull:
		{
			JPH::Array<JPH::Vec3> points;
			points.reserve(desc.Points.size());
			for (const vec3& point : desc.Points)
				points.push_back(ToJolt(point));
			return JPH::ConvexHullShapeSettings(points, 0.02f).Create();
		}
		case ShapeKind::Mesh:
		{
			JPH::VertexList points;
			JPH::IndexedTriangleList triangles;

			points.reserve(desc.Points.size());
			triangles.reserve(desc.Indices.size() / 3);
			for (const vec3& point : desc.Points)
				points.push_back(JPH::Float3(point.x, point.y, point.z));
			for (size_t i = 0; i + 2 < desc.Indices.size(); i += 3)
				triangles.push_back(JPH::IndexedTriangle(desc.Indices[i], desc.Indices[i + 1], desc.Indices[i + 2]));
			return JPH::MeshShapeSettings(std::move(points), std::move(triangles)).Create();
		}
		}
		return {};
	}

	static bool IsUsable(const ShapeDesc& desc)
	{
		const auto finite = [](const vec3& v)
		{ return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); };
		return finite(desc.Center) && finite(desc.Size) && std::ranges::all_of(desc.Points, finite)
			&& std::ranges::all_of(desc.Indices, [&](uint32_t index) { return index < desc.Points.size(); });
	}

	Ref<Shape> JoltShape::Build(const ShapeDesc& desc, std::string& error)
	{
		if (!IsUsable(desc))
		{
			error = "a point of the shape is not a number, or is missing";
			return nullptr;
		}
		Prepare();
		JPH::Shape::ShapeResult made = Make(desc);
		if (!made.IsEmpty() && !made.HasError() && desc.Center != vec3(0.0f))
			made =
				JPH::RotatedTranslatedShapeSettings(ToJolt(desc.Center), JPH::Quat::sIdentity(), made.Get()).Create();

		if (made.IsEmpty() || made.HasError())
		{
			error = made.IsEmpty() ? "there is no such shape" : std::string(made.GetError().c_str());
			return nullptr;
		}
		auto shape = CreateRef<JoltShape>();
		shape->Made = made.Get();
		return shape;
	}
}

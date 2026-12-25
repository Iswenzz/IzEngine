#pragma once
#include "Engine/Core/Common.hpp"
#include "Engine/Core/Math/Placement.hpp"

namespace IzEngine
{
	class Element2D;

	// A copy of an element belongs to nobody.
	struct ElementTree
	{
		Element2D* Parent = nullptr;
		std::vector<Element2D*> Children;

		ElementTree() = default;
		ElementTree(const ElementTree&) { }
		ElementTree& operator=(const ElementTree&) { return *this; }
	};

	struct ContentSize
	{
		vec2 Room = vec2(0.0f);
		vec2 Size = vec2(0.0f);
	};

	class API Element2D : public IObject, public Placement
	{
	public:
		vec4 Color = vec4(1.0f);
		// A hidden one takes no room either.
		bool Visible = true;
		// Reaches into the margins that the player keeps free, as a background should.
		bool IgnoreSafeArea = false;

		// Bounds are in units, the others in pixels.
		Rect2D Bounds;
		vec2 RenderPosition = vec2(0.0f);
		vec2 RenderSize = vec2(0.0f);

		Element2D(const Element2D&) = default;
		Element2D& operator=(const Element2D&) = default;
		virtual ~Element2D();

		Element2D* Parent() const;
		void Menu(const std::string& label, bool open = false);
		void Render();

		virtual vec2 Measure(const vec2& room);
		virtual void Arrange(const Rect2D& area, const vec2& room);
		virtual void Draw() = 0;

		virtual void Serialize(nlohmann::json& json) const;
		void Deserialize(const nlohmann::json& json) override;

	protected:
		ElementTree Tree;

		Element2D() = default;
		Element2D(const vec2& position, const vec2& size, const vec4& color);

		vec2 Extent(const Rect2D& area, const vec2& room);
		virtual void Properties();

	private:
		std::vector<ContentSize> Contents;
		uint64_t Measured = 0;

		vec2 Content(const vec2& room);
		void Drag(const Rect2D& area);

		friend class Group;
	};
}

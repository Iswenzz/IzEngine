#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Renderer/Camera/CameraController.hpp"

using namespace IzEngine;

static vec3 Seen(const Camera& camera, const vec3& point, float aspect = 2.0f)
{
	const vec4 clip = camera.ViewProjection(aspect) * vec4(point, 1.0f);
	return vec3(clip) / clip.w;
}

static void ExpectNear(const vec3& a, const vec3& b, float error = 1e-3f)
{
	EXPECT_LT(glm::distance(a, b), error) << a.x << " " << a.y << " " << a.z << " not " << b.x << " " << b.y << " " << b.z;
}

TEST(Camera, PutsPointsWhereTheyAreSeen)
{
	Camera camera;
	camera.Position = vec3(0.0f, 0.0f, 10.0f);
	camera.FieldOfView = 90.0f;
	camera.Near = 1.0f;
	camera.Far = 101.0f;
	ExpectNear(Seen(camera, vec3(0.0f, 0.0f, 9.0f)), vec3(0.0f, 0.0f, 1.0f));
	ExpectNear(Seen(camera, vec3(0.0f, 0.0f, -91.0f)), vec3(0.0f, 0.0f, 0.0f));
	EXPECT_NEAR(Seen(camera, vec3(0.0f, 10.0f, 0.0f)).y, 1.0f, 1e-3f);
	EXPECT_NEAR(Seen(camera, vec3(20.0f, 0.0f, 0.0f)).x, 1.0f, 1e-3f);

	camera.Mode = CameraMode::Orthographic;
	camera.Height = 4.0f;
	ExpectNear(Seen(camera, vec3(0.0f, 2.0f, 9.0f)), vec3(0.0f, 1.0f, 1.0f));
	ExpectNear(Seen(camera, vec3(4.0f, 0.0f, -91.0f)), vec3(1.0f, 0.0f, 0.0f));
}

TEST(Camera, LooksAtWhatItIsTold)
{
	Camera camera;
	camera.Position = vec3(3.0f, 4.0f, 5.0f);
	for (const vec3& target : { vec3(0.0f), vec3(3.0f, -10.0f, 5.0f), vec3(30.0f, 4.0f, 5.0f) })
	{
		camera.LookAt(target);
		const vec3 seen = Seen(camera, target);
		EXPECT_NEAR(seen.x, 0.0f, 1e-3f);
		EXPECT_NEAR(seen.y, 0.0f, 1e-3f);
		EXPECT_NEAR(glm::length(camera.Forward()), 1.0f, 1e-4f);
	}
}

TEST(Camera, LooksAlongTheAxisThatPointsUp)
{
	for (const vec3& up : { vec3(1.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f), vec3(0.0f, 0.0f, 1.0f) })
	{
		for (const float side : { -5.0f, 5.0f })
		{
			Camera camera;
			camera.LookAt(up * side, up);
			ExpectNear(camera.Forward(), up * glm::sign(side));
			EXPECT_NEAR(glm::length(camera.Right()), 1.0f, 1e-4f);
		}
	}
	Camera camera;
	camera.LookAt(vec3(1.0f, 0.0f, 0.0f));
	const glm::quat before = camera.Rotation;
	camera.LookAt(camera.Position);
	EXPECT_EQ(camera.Rotation, before) << "there is no way to look at where it stands";
}

TEST(CameraController, TurnsButNeverOverTheTop)
{
	Camera camera;
	CameraController controller;

	controller.Look(camera, vec2(90.0f / 0.15f, 0.0f));
	ExpectNear(camera.Forward(), vec3(1.0f, 0.0f, 0.0f));
	controller.Look(camera, vec2(0.0f, -100000.0f));
	EXPECT_NEAR(glm::degrees(std::asin(camera.Forward().y)), 89.5f, 0.05f);
	EXPECT_GT(camera.Up().y, 0.0f);
}

TEST(CameraController, OrbitsAtItsDistance)
{
	Camera camera;
	camera.Position = vec3(0.0f, 0.0f, 7.0f);
	CameraController controller;
	controller.Orbit(camera, vec2(400.0f, 120.0f));
	EXPECT_NEAR(glm::length(camera.Position), 7.0f, 1e-3f);
	ExpectNear(camera.Forward() * 7.0f, -camera.Position);
}

TEST(CameraController, OrbitsWithoutAJump)
{
	Camera camera;
	camera.Position = vec3(3.0f, 2.0f, 9.0f);
	CameraController controller;
	controller.Pivot = vec3(1.0f, 0.5f, -2.0f);

	const vec3 position = camera.Position;
	const vec3 seen = Seen(camera, controller.Pivot);
	controller.Orbit(camera, vec2(0.0f));
	ExpectNear(camera.Position, position);

	controller.Orbit(camera, vec2(300.0f, 80.0f));
	EXPECT_GT(glm::distance(camera.Position, position), 1.0f);
	ExpectNear(Seen(camera, controller.Pivot), seen);
}

TEST(CameraController, KeepsItsHeadingFromStraightAbove)
{
	for (const float side : { -1.0f, 1.0f })
	{
		for (const float turn : { 0.0f, 70.0f, 180.0f, -110.0f })
		{
			Camera camera;
			camera.Rotation = glm::angleAxis(glm::radians(-turn), vec3(0, 1, 0))
				* glm::angleAxis(glm::radians(90.0f * side), vec3(1, 0, 0));
			const vec3 right = camera.Right();

			CameraController controller;
			controller.Look(camera, vec2(0.0f, 0.0f));
			ExpectNear(camera.Right(), right);
			controller.Look(camera, vec2(0.0f, 300.0f * side));
			ExpectNear(camera.Right(), right);
		}
	}
}

TEST(CameraController, SlidesWithTheMouse)
{
	for (const CameraMode mode : { CameraMode::Perspective, CameraMode::Orthographic })
	{
		Camera camera;
		camera.Mode = mode;
		camera.Position = vec3(0.0f, 0.0f, 10.0f);

		CameraController controller;
		controller.Slide(camera, vec2(25.0f, 10.0f), 100.0f);
		const vec3 seen = Seen(camera, vec3(0.0f), 1.0f);
		EXPECT_NEAR(seen.x, 0.5f, 1e-3f);
		EXPECT_NEAR(seen.y, -0.2f, 1e-3f);
	}
}

TEST(CameraController, FliesEasedAndStops)
{
	Camera camera;
	CameraController controller;

	controller.Fly(camera, vec3(10.0f, 0.0f, 0.0f), 0.01f);
	EXPECT_GT(controller.Velocity.x, 0.0f);
	EXPECT_LT(controller.Velocity.x, 10.0f);

	for (int i = 0; i < 200; i++)
		controller.Fly(camera, vec3(10.0f, 0.0f, 0.0f), 0.01f);

	EXPECT_NEAR(controller.Velocity.x, 10.0f, 1e-3f);
	for (int i = 0; i < 200; i++)
		controller.Fly(camera, vec3(0.0f), 0.01f);
	EXPECT_EQ(controller.Velocity, vec3(0.0f));
}

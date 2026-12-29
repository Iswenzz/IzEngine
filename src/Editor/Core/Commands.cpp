#include "Commands.hpp"

#include "Engine/Assets/Shapes.hpp"
#include "Engine/Core/System/System.hpp"

namespace IzEngine::Editor
{
	using Arguments = std::vector<std::string>;

	void Commands::Add(Command command)
	{
		Registry::Add(Owner, std::move(command));
	}

	void Commands::Toggle(const std::string& name, const std::string& label, const std::string& shortcut,
		const std::string& help, bool& value)
	{
		Add({ name, label, help, "", shortcut, [&value](const Arguments& arguments)
			{ value = arguments.empty() ? !value : arguments[0] == "on" || arguments[0] == "true"; }, {},
			[&value] { return value; } });
	}

	void Commands::Register(Session& session)
	{
		RegisterFile(session);
		RegisterEdit(session);
		RegisterCreate(session);
		RegisterView(session);
		RegisterPlay(session);
		RegisterPackage(session);
	}

	void Commands::Remove()
	{
		Registry::RemovePlugin(Owner);
	}

	bool Commands::Run(Session& session, const std::string& name, const std::vector<std::string>& arguments)
	{
		const Command* command = Registry::Find<Command>(name);
		if (!command || (command->IsEnabled && !command->IsEnabled()))
			return false;

		session.RunCommand(name, arguments);
		return true;
	}

	void Commands::RegisterFile(Session& session)
	{
		const auto withFile = [&session](const char* question, std::function<void(const std::filesystem::path&)> action)
		{
			return [&session, question = std::string(question), action = std::move(action)](const Arguments& arguments)
			{
				if (!arguments.empty())
					action(arguments[0]);
				else if (session.AskFile)
					session.AskFile(question, action);
			};
		};
		const auto guarded = [&session](std::function<void()> action)
		{
			if (session.IsChanged() && session.AskUnsaved)
				session.AskUnsaved(std::move(action), {});
			else
				action();
		};
		Add({ "File.New", "New Scene", "Starts a scene with a small level to walk through", "file", "Ctrl+N",
			[&session, guarded](const Arguments&) { guarded([&session] { session.NewScene(); }); } });
		Add({ "File.NewEmpty", "New Empty Scene", "Starts a scene with a sky and a sun only", "file", "",
			[&session, guarded](const Arguments&) { guarded([&session] { session.NewEmptyScene(); }); } });
		Add({ "File.Open", "Open...", "Opens a scene, a model or anything a plugin can read", "folder-open", "Ctrl+O",
			withFile("Open", [&session, guarded](const std::filesystem::path& path)
				{ guarded([&session, path] { session.Open(path); }); }) });
		Add({ "File.Add", "Add to Scene...", "Brings a file's contents into the open scene", "file-import", "Ctrl+I",
			withFile("Add", [&session](const std::filesystem::path& path) { session.Open(path, true); }) });
		Add({ "File.Reload", "Reload", "Reads the open scene again and drops every change", "rotate", "",
			[&session, guarded](const Arguments&) { guarded([&session] { session.Reload(); }); },
			[&session] { return session.CanReload(); } });

		const auto saveAs = withFile("Save", [&session](const std::filesystem::path& path) { session.Save(path); });
		Add({ "File.Save", "Save", "Saves the scene", "floppy-disk", "Ctrl+S",
			[&session, saveAs](const Arguments& arguments)
			{
				if (arguments.empty() && !session.File.empty())
					session.Save(session.File);
				else
					saveAs(arguments);
			} });
		Add({ "File.SaveAs", "Save As...", "Saves the scene under another name", "", "Ctrl+Shift+S", saveAs });
		Add({ "File.SavePrefab", "Save Selection as Prefab...", "Makes a file that game code can spawn", "box", "",
			withFile("Save",
				[&session](const std::filesystem::path& path) { session.SavePrefab(path, session.Selection()); }),
			[&session] { return !session.Selection().empty(); } });
	}

	void Commands::RegisterEdit(Session& session)
	{
		const auto selected = [&session] { return !session.Selection().empty(); };
		const auto simple = [](std::function<void()> action)
		{ return [action = std::move(action)](const Arguments&) { action(); }; };

		Add({ "Edit.Undo", "Undo", "Takes back the last change", "rotate-left", "Ctrl+Z",
			simple([&session] { session.Undo(); }), [&session] { return session.Past().CanUndo(); } });
		Add({ "Edit.Redo", "Redo", "Does again what was taken back", "rotate-right", "Ctrl+Y",
			simple([&session] { session.Redo(); }), [&session] { return session.Past().CanRedo(); } });
		Add({ "Edit.Cut", "Cut", "Copies the selection and deletes it", "", "Ctrl+X",
			simple(
				[&session]
				{
					session.CopySelected();
					session.DeleteSelected();
				}),
			selected });
		Add({ "Edit.Copy", "Copy", "Copies the selection", "copy", "Ctrl+C",
			simple([&session] { session.CopySelected(); }), selected });
		Add({ "Edit.Paste", "Paste", "Adds what was copied", "paste", "Ctrl+V", simple([&session] { session.Paste(); }),
			[&session] { return session.CanPaste(); } });
		Add({ "Edit.Duplicate", "Duplicate", "Copies the selection in place", "", "Ctrl+D",
			simple([&session] { session.DuplicateSelected(); }), selected });
		Add({ "Edit.Delete", "Delete", "Removes the selection", "trash", "Delete",
			simple([&session] { session.DeleteSelected(); }), selected });
		Add({ "Edit.SelectAll", "Select All", "Selects every entity that can be seen", "", "Ctrl+A",
			simple(
				[&session]
				{
					std::vector<World::EntityId> all;
					session.Scene().Each(
						[&all](World::Entity& entity)
						{
							if (entity.IsShown() && !entity.Locked)
								all.push_back(entity.Id);
						});
					session.Select(all);
				}) });
		Add({ "Edit.SelectNone", "Deselect", "Selects nothing", "", "Escape",
			simple([&session] { session.Select({}); }), selected });
		Add({ "Edit.Invert", "Invert Selection", "Selects what is not selected", "", "Ctrl+Shift+I",
			simple(
				[&session]
				{
					std::vector<World::EntityId> others;
					session.Scene().Each(
						[&](World::Entity& entity)
						{
							if (entity.IsShown() && !entity.Locked && !session.IsSelected(entity.Id))
								others.push_back(entity.Id);
						});
					session.Select(others);
				}) });
		Add({ "Edit.SelectSame", "Select All with Same Mesh", "Selects every copy of the selected mesh", "", "Shift+E",
			simple(
				[&session]
				{
					const World::Entity* active = session.Active();
					const auto* mesh = active ? active->Get<World::MeshComponent>() : nullptr;

					if (!mesh)
						return;

					std::vector<World::EntityId> same;
					session.Scene().Each(
						[&](World::Entity& entity)
						{
							const auto* other = entity.Get<World::MeshComponent>();
							const bool open = &entity == active || (entity.IsShown() && !entity.Locked);

							if (open && other && other->Mesh == mesh->Mesh)
								same.push_back(entity.Id);
						});
					session.Select(same);
				}),
			selected });
		Add({ "Edit.Group", "Group", "Puts the selection under one new entity", "object-group", "Ctrl+G",
			simple([&session] { session.GroupSelected(); }), selected });
		Add({ "Edit.Hide", "Hide Selected", "Hides the selection", "eye-slash", "H",
			simple([&session] { session.SetVisible(session.Selection(), false); }), selected });

		const auto show = [&session](bool onlySelected)
		{
			std::vector<World::EntityId> on;
			std::vector<World::EntityId> off;
			const std::vector<World::EntityId> kept = session.WithChildren(session.Selection());
			std::unordered_set<World::EntityId> chosen(kept.begin(), kept.end());

			for (const World::EntityId id : session.Selection())
			{
				for (const World::Entity* at = session.Scene().Find(id); at; at = at->Parent())
					chosen.insert(at->Id);
			}
			session.Scene().Each(
				[&](World::Entity& entity)
				{
					if (!onlySelected || chosen.contains(entity.Id) || entity.Get<World::EnvironmentComponent>())
						on.push_back(entity.Id);
					else
						off.push_back(entity.Id);
				});
			session.BeginEdit(onlySelected ? "Isolate" : "Show All", {});
			session.SetVisible(on, true);
			session.SetVisible(off, false);
			session.EndEdit();
		};
		Add({ "Edit.Isolate", "Show Only Selected", "Hides everything else", "", "Alt+H",
			simple([show] { show(true); }), selected });
		Add({ "Edit.ShowAll", "Show All", "Shows everything that was hidden", "eye", "Ctrl+H",
			simple([show] { show(false); }) });
		Add({ "Edit.Lock", "Lock", "Keeps the selection from being moved or picked", "lock", "",
			simple([&session] { session.SetLocked(session.Selection(), true); }), selected });
		Add({ "Edit.Unlock", "Unlock", "Lets the selection be moved again", "lock-open", "",
			simple([&session] { session.SetLocked(session.Selection(), false); }), selected });
		Add({ "Edit.DropToFloor", "Snap to Floor", "Sets the selection down on what is below it", "download", "End",
			simple([&session] { session.DropToFloor(); }), selected });
	}

	void Commands::RegisterCreate(Session& session)
	{
		Add({ "Create.Empty", "Empty Entity", "A place in the scene with nothing on it", "location-dot", "",
			[&session](const Arguments&) { session.Create("Entity"); } });
		for (const char* shape : { "Cube", "Sphere", "Cylinder", "Ramp", "Plane" })
			Add({ std::format("Create.{}", shape), shape, std::format("Adds a {}", shape), "cube", "",
				[&session, shape](const Arguments&) { session.CreateShape(shape); } });

		for (const auto& [kind, label] : { std::pair("Point", "Point Light"), std::pair("Spot", "Spot Light"),
				 std::pair("Directional", "Directional Light") })
		{
			const int number = label[0] == 'P' ? 0 : label[0] == 'S' ? 1 : 2;
			Add({ std::format("Create.{}Light", kind), label, std::format("Adds a {}", label), "lightbulb", "",
				[&session, number, label](const Arguments&)
				{
					session.BeginEdit(std::format("Add {}", label), {});
					World::Entity& entity = session.Create(label, World::LightComponent::TypeName);
					entity.Get<World::LightComponent>()->Kind = number;
					session.Scene().Changed(*entity.Find(World::LightComponent::TypeName));
					session.EndEdit();
				} });
		}
		for (const World::ComponentType* type : World::ComponentTypes::All())
		{
			const std::string name = type->Name;
			if (!type->Plugin.empty() || name == World::MeshComponent::TypeName
				|| name == World::LightComponent::TypeName || name == World::TerrainComponent::TypeName)
				continue;

			Add({ std::format("Create.{}", name), type->Label, type->Help, type->Icon, "",
				[&session, name, label = type->Label](const Arguments&) { session.Create(label, name); } });
		}
	}

	void Commands::RegisterPlay(Session& session)
	{
		const auto plays = [&session] { return session.Game() != nullptr; };
		Add({ "Play.Start", "Play", "Walks through the scene. What happens there does not change it", "play", "Alt+P",
			[&session](const Arguments&)
			{
				if (session.Game())
					session.Paused = false;
				else
					session.BuildAndStart();
			},
			[&session] { return (!session.Game() || session.Paused) && !session.Code.IsBuilding(); } });
		Add({ "Play.Here", "Play from Here", "Begins where the camera is", "", "Alt+Shift+P",
			[&session](const Arguments&) { session.BuildAndStart(session.View); },
			[&session] { return !session.Code.IsBuilding(); } });
		Add({ "Play.Pause", "Pause", "Lets the game stand still", "pause", "", [&session](const Arguments&)
			{ session.Paused = !session.Paused; }, plays, [&session] { return session.Paused; } });
		Add({ "Play.Stop", "Stop", "Goes back to the scene as it was. Escape in the viewport does it too", "stop", "",
			[&session](const Arguments&) { session.StopGame(); }, plays });

		const auto coded = [&session] { return session.Code.Exists(); };
		Add({ "Code.New", "New C++ Code", "Makes a Code folder beside the scene, with an example in it", "code", "",
			[&session](const Arguments&)
			{
				session.Code.Create();
				if (session.Code.Exists())
					session.Code.Build();
			},
			[&session] { return !session.Code.Exists(); } });
		Add({ "Code.Build", "Build Code", "Compiles the game's code and loads it. Play does it too", "hammer", "F7",
			[&session](const Arguments&) { session.Code.Build(); },
			[&session, coded] { return coded() && !session.Code.IsBuilding(); } });
		Add({ "Code.Show", "Show Code", "Opens the folder with the game's code", "", "",
			[&session](const Arguments&) { System::Open(session.Code.Folder()); }, coded });
	}

	void Commands::RegisterPackage(Session& session)
	{
		const auto made = [&session] { return !session.Package.Last().empty(); };
		Add({ "Package.Make", "Package Project...", "Makes a program of this game, which needs no Editor", "box", "",
			[&session](const Arguments& arguments)
			{
				const auto ask = [&session](const std::filesystem::path& folder) { session.Package.Ask(folder); };
				if (!arguments.empty())
					ask(arguments[0]);
				else if (session.AskFile)
					session.AskFile("Package", ask);
			},
			[&session] { return !session.Package.IsMaking() && !session.Code.IsBuilding(); } });
		Add({ "Package.Start", "Start the Last One", "Starts the program that was packaged last", "play", "",
			[&session](const Arguments&) { System::Open(session.Package.Last()); }, made });
		Add({ "Package.Show", "Show the Last One", "Opens the folder with the program that was packaged last",
			"folder-open", "", [&session](const Arguments&) { System::Open(session.Package.Last().parent_path()); },
			made });
		Add({ "Package.Settings", "Packaging Settings...", "Title, first scene and window of a packaged game", "gear",
			"", [&session](const Arguments&) { session.ShowPanel("Packaging Settings"); } });
	}

	void Commands::RegisterView(Session& session)
	{
		const auto simple = [](std::function<void()> action)
		{ return [action = std::move(action)](const Arguments&) { action(); }; };
		const auto selected = [&session] { return !session.Selection().empty(); };

		Add({ "View.Frame", "Focus Selected", "Moves the camera to show the selection", "maximize", "F",
			simple(
				[&session]
				{
					if (session.Selection().empty())
						session.Frame(session.Scene().Bounds());
					else
						session.FrameSelection();
				}) });
		Add({ "View.FrameAll", "Focus Scene", "Moves the camera to show the whole scene", "", "Home",
			simple([&session] { session.Frame(session.Scene().Bounds()); }) });
		Add({ "View.Start", "Go to Start", "Puts the camera where the scene begins", "", "",
			simple([&session] { session.FrameStart(); }) });

		struct Mode
		{
			Render::ViewMode Value;
			const char* Name;
			const char* Label;
			const char* Shortcut;
		};
		static constexpr Mode modes[] = {
			{ Render::ViewMode::Lit, "Lit", "Lit", "Alt+4" },
			{ Render::ViewMode::Unlit, "Unlit", "Unlit", "Alt+3" },
			{ Render::ViewMode::Wireframe, "Wireframe", "Wireframe", "Alt+2" },
			{ Render::ViewMode::BakedLight, "BakedLight", "Baked Lighting", "Alt+6" },
			{ Render::ViewMode::Collision, "CollisionOnly", "Collision", "Alt+C" },
			{ Render::ViewMode::Color, "Color", "Base Color", "" },
			{ Render::ViewMode::Normal, "Normal", "World Normal", "" },
			{ Render::ViewMode::Roughness, "Roughness", "Roughness", "" },
			{ Render::ViewMode::Metallic, "Metallic", "Metallic", "" },
			{ Render::ViewMode::Reflectance, "Reflectance", "Specular", "" },
			{ Render::ViewMode::Occlusion, "OcclusionOnly", "Ambient Occlusion", "" },
			{ Render::ViewMode::Depth, "Depth", "Scene Depth", "" },
		};
		for (const Mode& mode : modes)
			Add({ std::format("View.Mode.{}", mode.Name), mode.Label, "What the viewport shows", "", mode.Shortcut,
				simple([&session, value = mode.Value] { session.Look.Mode = value; }), {},
				[&session, value = mode.Value] { return session.Look.Mode == value; } });

		Toggle("View.Fog", "Fog", "F1", "Shows the map's fog", session.Look.Fog);
		Toggle("View.Shadows", "Shadows", "F2", "Shows the sun's and the lights' shadows", session.Look.Shadows);
		Toggle("View.Water", "Water", "F3", "Shows the water", session.Look.Water);
		Toggle("View.IgnoreBake", "Engine Lighting", "F4",
			"Lights everything anew instead of using the light the game baked", session.Look.IgnoreBake);
		Toggle("View.Collision", "Collision Overlay", "F5", "Shows what is solid over the picture",
			session.Look.Collision);
		Toggle("View.Occlusion", "Ambient Occlusion", "", "Darkens corners and creases", session.Look.Occlusion);
		Toggle("View.Bloom", "Bloom", "", "Lets bright things glow", session.Look.Bloom);
		Toggle("View.Decals", "Decals", "", "Shows decals", session.Look.Decals);
		Toggle("View.Effects", "Effect Markers", "", "Marks where effects and sounds are", session.Look.Effects);
		Toggle("View.SkyMap", "Map Sky", "", "Shows the map's own sky rather than a plain one", session.Look.SkyMap);
		Toggle("View.Grid", "Grid", "", "Shows the ground grid", session.Look.Grid);
		Toggle("View.ToneMap", "Tone Curve", "", "Shows bright light as a camera would", session.Look.ToneMap);
		Toggle("View.GameView", "Game View", "G", "Shows the scene without the Editor's marks", session.GameView);
		Toggle("View.Statistics", "Statistics", "", "Shows what the picture costs", session.ShowStatistics);
		Toggle("View.Gizmo", "Transform Handles", "", "Shows the handles on the selection", session.ShowHandles);

		static constexpr std::pair<Render::AntiAliasing, const char*> smooth[] = { { Render::AntiAliasing::Off, "Off" },
			{ Render::AntiAliasing::FXAA, "FXAA" }, { Render::AntiAliasing::TAA, "TAA" } };
		for (const auto& [value, label] : smooth)
			Add({ std::format("View.Smooth.{}", label), label, "How edges are smoothed", "", "",
				simple([&session, value] { session.Look.Smooth = value; }), {},
				[&session, value] { return session.Look.Smooth == value; } });

		struct Side
		{
			const char* Name;
			vec3 From;
			const char* Shortcut;
		};
		static const Side sides[] = { { "Top", vec3(0, 1, 0), "Alt+J" }, { "Bottom", vec3(0, -1, 0), "Alt+Shift+J" },
			{ "Left", vec3(-1, 0, 0), "Alt+K" }, { "Right", vec3(1, 0, 0), "Alt+Shift+K" },
			{ "Front", vec3(0, 0, 1), "" }, { "Back", vec3(0, 0, -1), "Alt+Shift+H" } };

		for (const Side& side : sides)
			Add({ std::format("View.{}", side.Name), side.Name, "Looks along one axis", "", side.Shortcut,
				simple([&session, from = side.From] { session.LookFrom(from); }) });

		static constexpr std::tuple<GizmoTool, const char*, const char*, const char*> tools[] = {
			{ GizmoTool::Select, "Select", "Q", "crosshairs" }, { GizmoTool::Move, "Move", "W", "up-down-left-right" },
			{ GizmoTool::Rotate, "Rotate", "E", "rotate" },
			{ GizmoTool::Scale, "Scale", "R", "up-right-and-down-left-from-center" }
		};
		for (const auto& [value, label, key, icon] : tools)
			Add({ std::format("Tool.{}", label), label,
				value == GizmoTool::Select ? "Selects without handles"
										   : "Drag a handle, or press X, Y or Z while dragging",
				icon, key, simple([&session, value] { session.Handles.Tool = value; }), {},
				[&session, value] { return session.Handles.Tool == value; } });

		static constexpr std::tuple<GizmoTool, const char*, const char*, const char*> carries[] = {
			{ GizmoTool::Move, "CarryMove", "Move with the Mouse", "Shift+G" },
			{ GizmoTool::Rotate, "CarryRotate", "Rotate with the Mouse", "Shift+R" },
			{ GizmoTool::Scale, "CarryScale", "Scale with the Mouse", "Shift+S" }
		};
		for (const auto& [value, name, label, key] : carries)
			Add({ std::format("Edit.{}", name), label,
				"Follows the mouse until a click or Enter; X, Y and Z keep to one axis, Escape puts it back", "", key,
				simple([&session, value] { session.Handles.Tool = session.Handles.Carry = value; }), selected });

		Toggle("Tool.Local", "Local Axes", "Ctrl+`", "Moves along the entity's own axes instead of the world's",
			session.Handles.Local);
		Toggle("Tool.SnapMove", "Snap Movement", "", "Moves in whole steps", session.Handles.SnapMove);
		Toggle("Tool.SnapRotate", "Snap Rotation", "", "Turns in whole steps", session.Handles.SnapRotate);
		Toggle("Tool.SnapScale", "Snap Scale", "", "Scales in whole steps", session.Handles.SnapScale);
		Add({ "View.RefreshProbes", "Capture Reflections", "Takes every reflection probe's picture again", "camera", "",
			simple([&session] { session.Renderer().RefreshProbes(); }) });
	}
}

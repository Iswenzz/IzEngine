#include "Tools.hpp"

#include "Editor/Core/Session.hpp"
#include "Engine/Assets/Images.hpp"
#include "Engine/Assets/ShaderPart.hpp"
#include "Engine/Core/System/Jobs.hpp"
#include "Engine/Core/Utils/StringUtils.hpp"
#include "Engine/Plugins/Registry.hpp"
#include "Engine/Renderer/3D/Look.hpp"
#include "Engine/Renderer/3D/Pass.hpp"

namespace IzEngine::Editor
{
	using nlohmann::json;
	using World::Entity;
	using World::EntityId;

	static json Text(const std::string& help)
	{
		return { { "type", "string" }, { "description", help } };
	}

	static json Flag(const std::string& help)
	{
		return { { "type", "boolean" }, { "description", help } };
	}

	static json Number(const std::string& help, int64_t low, int64_t high)
	{
		return { { "type", "integer" }, { "description", help }, { "minimum", low }, { "maximum", high } };
	}

	static json Vector(const std::string& help)
	{
		return { { "type", "array" }, { "items", { { "type", "number" } } }, { "minItems", 3 }, { "maxItems", 3 },
			{ "description", help } };
	}

	static json Pair(const std::string& help)
	{
		json pair = Vector(help);
		pair["minItems"] = pair["maxItems"] = 2;
		return pair;
	}

	static json Values(const std::string& help)
	{
		return { { "type", "object" }, { "description", help } };
	}

	static json Arguments(json properties, std::vector<std::string> required = {})
	{
		return { { "type", "object" }, { "properties", std::move(properties) }, { "required", std::move(required) } };
	}

	static json Id()
	{
		return Number("An entity's id", 1, INT64_MAX);
	}

	static json Ids()
	{
		return { { "type", "array" }, { "items", Id() }, { "minItems", 1 }, { "maxItems", 1000 } };
	}

	static json From(const vec3& value)
	{
		return { value.x, value.y, value.z };
	}

	static bool Matches(const std::string& text, const std::string& filter)
	{
		return filter.empty() || StringUtils::ToLower(text).contains(StringUtils::ToLower(filter));
	}

	static json Page(const std::vector<json>& items, const json& arguments)
	{
		const size_t from = std::min(arguments.value("from", size_t{ 0 }), items.size());
		const size_t count = std::min(items.size() - from, Tools::MaxListed);
		const auto first = items.begin() + static_cast<std::ptrdiff_t>(from);
		return { { "total", items.size() }, { "from", from },
			{ "items", json(std::vector(first, first + static_cast<std::ptrdiff_t>(count))) } };
	}

	// In an open Editor the user may be dragging something just now.
	static void CheckSettled(const Session& session)
	{
		if (session.Past().IsOpen())
			throw std::runtime_error("the user is in the middle of a change; try again");
	}

	static void CheckAnswered(const Session& session)
	{
		if (session.IsAsking && session.IsAsking())
			throw std::runtime_error(
				"the Editor has asked the user something, and nothing is opened until they answer");
	}

	class Edit
	{
	public:
		Edit(Session& session, const std::string& label, const std::vector<EntityId>& entities) : Work(session)
		{
			CheckSettled(Work);
			Work.BeginEdit(label, entities);
		}

		~Edit()
		{
			if (Kept)
				Work.EndEdit();
			else
				Work.CancelEdit();
		}

		Edit(const Edit&) = delete;
		Edit& operator=(const Edit&) = delete;

		void Keep()
		{
			Kept = true;
		}

	private:
		Session& Work;
		bool Kept = false;
	};

	Tools::Tools(Session& session, MCP::Access access, App* app)
		: Work(session), Files(std::move(access)), Steps(session, Files.Folders().front(), app),
		  Watched(app && !Window::IsHidden)
	{
	}

	std::string Tools::Instructions()
	{
		return "The IzEngine Editor with one open scene. Metres, Y up, right handed; angles are degrees about x, y and "
			   "z; colours are 0 to 1. A scene is a tree of entities, and components give them what they do. Ask "
			   "list_components for the properties each has before setting any. Look at what you made with "
			   "render_view, and walk through it with play and act. What a game does is C++ in the Code folder beside "
			   "the scene; build_code compiles it. "
			   "Every change can be undone. Files are written only below the folders scene_info names; a relative path "
			   "starts in the first. Tools with a plugin's name in front come from that plugin.";
	}

	void Tools::Register(MCP::Server& server)
	{
		RegisterScene(server);
		RegisterEntities(server);
		RegisterMaterials(server);
		RegisterLooks(server);
		RegisterFiles(server);
		RegisterView(server);
		RegisterPlay(server);
	}

	void Tools::KeepWork(const json& arguments) const
	{
		CheckSettled(Work);
		CheckAnswered(Work);

		if (!Work.IsChanged() || arguments.value("add", false))
			return;
		if (Watched)
			throw std::runtime_error("the open scene has unsaved changes; save it first");
		if (!arguments.value("discard", false))
			throw std::runtime_error("the open scene has unsaved changes; save it, or set discard");
	}

	void Tools::Follow(MCP::Tool& tool, std::function<json()> answer)
	{
		tool.Run = [this, run = std::move(tool.Run)](const json& arguments)
		{
			Noticed = Work.Noticed;
			MCP::ToolAnswer started = run(arguments);
			Cancelled = Work.Cancelled;
			return started;
		};
		tool.Finish = [this, answer = std::move(answer)]() -> std::optional<MCP::ToolAnswer>
		{
			if (Jobs::IsBusy() || Work.IsBusy())
				return {};
			if (const std::string error = Work.ErrorSince(Noticed); !error.empty())
				throw std::runtime_error(error);
			if (Work.Cancelled != Cancelled)
				throw std::runtime_error("it was cancelled in the Editor");
			return MCP::ToolAnswer{ answer(), {} };
		};
	}

	Entity& Tools::Find(const json& id) const
	{
		Entity* entity = Work.Scene().Find(id.get<EntityId>());
		if (!entity)
			throw std::runtime_error(std::format("there is no entity {}", id.dump()));
		return *entity;
	}

	json Tools::Summary() const
	{
		const World::Scene& scene = Work.Scene();
		std::map<std::string, size_t> components;

		scene.Each(
			[&](const Entity& entity)
			{
				for (const World::ComponentPtr& component : entity.Components())
					components[component->Type()]++;
			});
		json sources = json::array();
		for (const World::SceneSource& source : scene.Sources)
			sources.push_back(
				{ { "importer", source.Importer }, { "path", source.Path }, { "options", source.Options } });

		json folders = json::array();
		for (const std::filesystem::path& folder : Files.Folders())
			folders.push_back(folder.string());

		json info = { { "name", scene.Name }, { "file", Work.File.string() }, { "unsaved", Work.IsChanged() },
			{ "entities", scene.Count() }, { "components", components }, { "sources", sources },
			{ "canWriteBelow", folders }, { "selected", Work.Selection() }, { "playing", Work.Game() != nullptr },
			{ "camera", { { "position", From(Work.View.Position) }, { "forward", From(Work.View.Forward()) } } } };
		for (const char* kind : { "Mesh", "Material", "Texture", "Sound" })
			info["assets"][kind] = scene.Library.Ids(kind).size();

		const Assets::Bounds bounds = scene.Bounds();
		if (Assets::BoundsMath::Valid(bounds))
			info["bounds"] = { { "min", From(bounds.Min) }, { "max", From(bounds.Max) } };
		return info;
	}

	json Tools::Brief(const Entity& entity) const
	{
		json types = json::array();
		for (const World::ComponentPtr& component : entity.Components())
			types.push_back(component->Type());
		return { { "id", entity.Id }, { "name", entity.Name }, { "parent", entity.Parent() ? entity.Parent()->Id : 0 },
			{ "position", From(vec3(entity.World()[3])) }, { "components", types } };
	}

	json Tools::Full(const Entity& entity) const
	{
		json out = Brief(entity);
		const World::Transform& local = entity.Local();

		out["local"] = { { "position", From(local.Position) },
			{ "angles", From(glm::degrees(glm::eulerAngles(local.Rotation))) }, { "scale", From(local.Scale) } };
		out["visible"] = entity.Visible;
		out["locked"] = entity.Locked;
		out["children"] = entity.Children().size();
		out["components"] = json::object();

		for (const World::ComponentPtr& component : entity.Components())
		{
			const World::ComponentType* type = World::ComponentTypes::Find(component->Type());
			json values = json::object();

			if (type)
				values = Properties::ReadAll(type->Properties, component->Object());
			else if (const auto* unknown = dynamic_cast<const World::UnknownComponent*>(component.get()))
				values = unknown->Values;
			out["components"][component->Type()] = values;
		}
		const Assets::Bounds bounds = Work.Scene().BoundsOf(entity);
		if (Assets::BoundsMath::Valid(bounds))
			out["bounds"] = { { "min", From(bounds.Min) }, { "max", From(bounds.Max) } };
		return out;
	}

	json Tools::Schema(std::span<const Property> properties)
	{
		static constexpr const char* Names[] = { "true or false", "whole number", "number", "[x, y]", "[x, y, z]",
			"[x, y, z, w]", "colour [r, g, b]", "colour [r, g, b, a]", "quaternion", "text", "choice", "flags",
			"asset id", "object of texts", "name, or { Name, Values }; list_looks has the values of each",
			"list of { Name, Values }" };
		json list = json::object();

		for (const Property& property : properties)
		{
			json item = { { "type", Names[static_cast<size_t>(property.Type)] } };
			if (!property.Help.empty())
				item["help"] = property.Help;
			if (!property.Options.empty())
				item["options"] = property.Options;
			if (property.Names)
				item["options"] = property.Names();
			if (!property.Asset.empty())
				item["asset"] = property.Asset;
			if (property.Min < property.Max)
				item["range"] = { property.Min, property.Max };
			if (property.ReadOnly)
				item["readOnly"] = true;
			list[property.Name] = item;
		}
		return list;
	}

	json Tools::Schema(std::span<const Parameter> parameters)
	{
		std::vector<Property> values;
		for (const Parameter& parameter : parameters)
			values.push_back(parameter.About);

		json list = Schema(std::span<const Property>(values));
		for (const Parameter& parameter : parameters)
			list[parameter.About.Name]["default"] = parameter.Default;
		return list;
	}

	void Tools::Place(Entity& entity, const json& arguments)
	{
		World::Transform place = entity.Local();
		if (arguments.contains("position"))
			place.Position = Batch::VectorFrom(arguments["position"]);
		if (arguments.contains("angles"))
			place.Rotation = glm::quat(glm::radians(Batch::VectorFrom(arguments["angles"])));
		if (arguments.contains("scale"))
			place.Scale = Batch::VectorFrom(arguments["scale"]);
		entity.SetLocal(place);
	}

	void Tools::Fill(World::Scene& scene, Entity& entity, const json& components)
	{
		for (const auto& [name, values] : components.items())
		{
			const World::ComponentType* type = World::ComponentTypes::Find(name);
			if (!type)
				throw std::runtime_error(std::format("there is no component {}", name));
			if (!values.is_object())
				throw std::runtime_error(std::format("{} takes an object of properties", name));

			World::Component* component = entity.Find(name);
			if (!component)
				component = entity.Add(name);

			for (const auto& [key, value] : values.items())
			{
				const Property* property = Properties::Find(type->Properties, key);
				if (!property)
					throw std::runtime_error(std::format("{} has no property {}", name, key));
				if (const std::string refusal = Properties::Refusal(*property, value); !refusal.empty())
					throw std::runtime_error(std::format("{}: {}", property->Name, refusal));
				if (property->Type == PropertyType::Asset && value.is_string()
					&& !value.get_ref<const std::string&>().empty()
					&& !scene.Library.Contains(value.get_ref<const std::string&>()))
					throw std::runtime_error(std::format("there is no asset {}", value.dump()));
				if (property->ReadOnly || !Properties::Write(*property, component->Object(), value))
					throw std::runtime_error(std::format("{}.{} does not take {}", name, key, value.dump()));
			}
			scene.Changed(*component);
		}
	}

	void Tools::RegisterScene(MCP::Server& server)
	{
		server.Add({ .Name = "scene_info",
			.Help = "What is open: counts, bounds, sources, camera, and the folders that may be written to.",
			.ReadOnly = true,
			.Run = [this](const json&) { return MCP::ToolAnswer{ Summary(), {} }; } });

		server.Add({ .Name = "new_scene",
			.Help = "Starts an empty scene with an Environment. The open one is dropped, so save it first.",
			.Arguments = Arguments({ { "discard", Flag("Drop changes that are not saved") },
				{ "level", Flag("With a small level to walk through, its floor at 0") } }),
			.Run = [this](const json& arguments)
			{
				KeepWork(arguments);
				arguments.value("level", false) ? Work.NewScene() : Work.NewEmptyScene();
				return MCP::ToolAnswer{ Summary(), {} };
			} });

		const auto step = [this](bool back)
		{
			return [this, back](const json& arguments)
			{
				CheckSettled(Work);
				int done = 0;
				for (const int times = arguments.value("times", 1); done < times; done++)
				{
					if (!(back ? Work.Past().CanUndo() : Work.Past().CanRedo()))
						break;

					back ? Work.Undo() : Work.Redo();
				}
				return MCP::ToolAnswer{ { { "steps", done } }, {} };
			};
		};
		const json times = Arguments({ { "times", Number("How many steps", 1, 500) } });

		server.Add({ .Name = "undo", .Help = "Takes back the last changes.", .Arguments = times, .Run = step(true) });
		server.Add(
			{ .Name = "redo", .Help = "Does again what was taken back.", .Arguments = times, .Run = step(false) });

		server.Add({ .Name = "list_components",
			.Help = "Every kind of component with its properties: type, choices and range.",
			.Arguments = Arguments({ { "name", Text("Only this one") } }),
			.ReadOnly = true,
			.Run = [](const json& arguments)
			{
				const std::string wanted = arguments.value("name", "");
				json out = json::object();

				for (const World::ComponentType* type : World::ComponentTypes::All())
				{
					if (wanted.empty() || type->Name == wanted)
						out[type->Name] = { { "help", type->Help }, { "properties", Schema(type->Properties) } };
				}
				if (out.empty())
					throw std::runtime_error(std::format("there is no component {}", wanted));
				return MCP::ToolAnswer{ out, {} };
			} });

		server.Add({ .Name = "list_assets",
			.Help = "Ids of what the scene can show. Shapes made by the Editor are engine/Cube, engine/Sphere, "
					"engine/Cylinder, engine/Ramp and engine/Plane.",
			.Arguments =
				Arguments({ { "kind",
								{ { "type", "string" },
									{ "enum", { "Mesh", "Material", "Texture", "Sound", "Bake", "Attachment" } } } },
					{ "filter", Text("Text in the id") }, { "from", Number("Skips this many", 0, INT32_MAX) } }),
			.ReadOnly = true,
			.Run = [this](const json& arguments)
			{
				std::vector<std::string> ids = Work.Scene().Library.Ids(arguments.value("kind", ""));
				std::ranges::sort(ids);
				std::vector<json> items;
				for (const std::string& id : ids)
				{
					if (Matches(id, arguments.value("filter", "")))
						items.emplace_back(id);
				}
				return MCP::ToolAnswer{ Page(items, arguments), {} };
			} });
	}

	void Tools::RegisterEntities(MCP::Server& server)
	{
		server.Add({ .Name = "list_entities",
			.Help = std::format("The entities, at most {} a call, by name, component, parent or distance.", MaxListed),
			.Arguments = Arguments({ { "filter", Text("Text in the name") }, { "component", Text("Having this one") },
				{ "parent", Number("Children of this id, or 0 for those at the top", 0, INT64_MAX) },
				{ "near", Vector("Only those around this point") },
				{ "distance",
					{ { "type", "number" }, { "minimum", 0 }, { "description", "How far; 10 if left out" } } },
				{ "from", Number("Skips this many", 0, INT32_MAX) } }),
			.ReadOnly = true,
			.Run = [this](const json& arguments)
			{
				const std::string filter = arguments.value("filter", "");
				const std::string component = arguments.value("component", "");
				std::vector<const Entity*> found;

				Work.Scene().Each(
					[&](const Entity& entity)
					{
						const EntityId parent = entity.Parent() ? entity.Parent()->Id : 0;
						if (!Matches(entity.Name, filter) || (!component.empty() && !entity.Find(component))
							|| (arguments.contains("parent") && arguments["parent"].get<EntityId>() != parent)
							|| (arguments.contains("near")
								&& glm::distance(Batch::VectorFrom(arguments["near"]), vec3(entity.World()[3]))
									> arguments.value("distance", 10.0f)))
							return;

						found.push_back(&entity);
					});
				std::ranges::sort(found, {}, &Entity::Id);

				std::vector<json> items;
				const size_t from = arguments.value("from", size_t{ 0 });

				for (size_t i = 0; i < found.size(); i++)
					items.push_back(i >= from && i < from + MaxListed ? Brief(*found[i]) : json());
				return MCP::ToolAnswer{ Page(items, arguments), {} };
			} });

		server.Add({ .Name = "get_entity",
			.Help = "One entity with its transform and every property of its components.",
			.Arguments = Arguments({ { "id", Id() } }, { "id" }),
			.ReadOnly = true,
			.Run = [this](const json& arguments) { return MCP::ToolAnswer{ Full(Find(arguments["id"])), {} }; } });

		const json name = Text("Its name");
		const json position = Vector("Relative to the parent, in metres");
		const json angles = Vector("Degrees about x, y and z");
		const json scale = Vector("1, 1, 1 for its own size");
		const json components =
			Values("Properties by component, for example {\"Light\": {\"Intensity\": 5}}; those missing are added");
		const json parent = Number("The entity it belongs to, or 0 for none", 0, INT64_MAX);

		server.Add({ .Name = "create_entity",
			.Help = "Makes an entity. With shape it shows a cube, sphere or plane one metre across.",
			.Arguments = Arguments({ { "name", name }, { "parent", parent }, { "position", position },
				{ "angles", angles }, { "scale", scale }, { "components", components },
				{ "shape", { { "type", "string" }, { "enum", { "Cube", "Sphere", "Cylinder", "Ramp", "Plane" } } } } }),
			.Run = [this](const json& arguments)
			{
				const std::string shape = arguments.value("shape", "");
				Entity* parent = arguments.value("parent", EntityId{ 0 }) ? &Find(arguments["parent"]) : nullptr;
				Edit edit(Work, "Create", {});
				Entity& entity = shape.empty() ? Work.Create("Entity") : Work.CreateShape(shape);

				if (parent && !Work.Scene().Reparent(entity, parent))
					throw std::runtime_error("it cannot stand below that parent");

				entity.Name = arguments.value("name", entity.Name);
				entity.SetLocal({});
				Place(entity, arguments);
				Fill(Work.Scene(), entity, arguments.value("components", json::object()));
				edit.Keep();
				return MCP::ToolAnswer{ Full(entity), {} };
			} });

		server.Add({ .Name = "change_entity",
			.Help = "Changes only what is given: name, parent, place, visibility, properties of its components.",
			.Arguments = Arguments({ { "id", Id() }, { "name", name }, { "parent", parent }, { "position", position },
									   { "angles", angles }, { "scale", scale }, { "components", components },
									   { "visible", Flag("Shown or not") },
									   { "remove",
										   { { "type", "array" }, { "items", { { "type", "string" } } },
											   { "description", "Components to take away" } } } },
				{ "id" }),
			.Run = [this](const json& arguments)
			{
				Entity& entity = Find(arguments["id"]);
				Edit edit(Work, "Change", { entity.Id });

				entity.Name = arguments.value("name", entity.Name);
				entity.Visible = arguments.value("visible", entity.Visible);

				if (arguments.contains("parent"))
				{
					Entity* parent = arguments["parent"].get<EntityId>() ? &Find(arguments["parent"]) : nullptr;
					if (!Work.Scene().Reparent(entity, parent))
						throw std::runtime_error("it cannot stand below that parent");
				}
				Place(entity, arguments);
				for (const json& type : arguments.value("remove", json::array()))
				{
					if (!entity.Remove(entity.Find(type.get<std::string>())))
						throw std::runtime_error(std::format("it has no component {}", type.dump()));
				}
				Fill(Work.Scene(), entity, arguments.value("components", json::object()));
				edit.Keep();
				return MCP::ToolAnswer{ Full(entity), {} };
			} });

		const auto chosen = [this](const json& arguments)
		{
			CheckSettled(Work);
			std::vector<EntityId> ids;
			for (const json& id : arguments["ids"])
				ids.push_back(Find(id).Id);
			Work.Select(ids);
		};
		server.Add({ .Name = "delete_entities",
			.Help = "Deletes entities and everything below them.",
			.Arguments = Arguments({ { "ids", Ids() } }, { "ids" }),
			.Run = [this, chosen](const json& arguments)
			{
				chosen(arguments);
				const size_t before = Work.Scene().Count();
				Work.DeleteSelected();
				return MCP::ToolAnswer{ { { "deleted", before - Work.Scene().Count() } }, {} };
			} });
		server.Add({ .Name = "duplicate_entities",
			.Help = "Copies entities with everything below them, in place, and gives the copies' ids.",
			.Arguments = Arguments({ { "ids", Ids() } }, { "ids" }),
			.Run = [this, chosen](const json& arguments)
			{
				chosen(arguments);
				Work.DuplicateSelected();
				return MCP::ToolAnswer{ { { "ids", Work.Selection() } }, {} };
			} });
		server.Add({ .Name = "select_entities",
			.Help = "Selects entities, which render_view can outline and the user sees.",
			.Arguments = Arguments({ { "ids", Ids() } }, { "ids" }),
			.Run = [this, chosen](const json& arguments)
			{
				chosen(arguments);
				return MCP::ToolAnswer{ { { "selected", Work.Selection() } }, {} };
			} });
		server.Add({ .Name = "trace",
			.Help = "The first surface along a line: what stands there and how far. Straight down, it finds the "
					"ground to put something on.",
			.Arguments = Arguments({ { "from", Vector("Where it starts") }, { "direction", Vector("Which way") } },
				{ "from", "direction" }),
			.ReadOnly = true,
			.Run = [this](const json& arguments)
			{
				const vec3 direction = Batch::VectorFrom(arguments["direction"]);
				if (glm::length(direction) < 1e-6f)
					throw std::runtime_error("direction has no length");

				const vec3 from = Batch::VectorFrom(arguments["from"]);
				const std::optional<Hit> hit = Work.Trace(from, glm::normalize(direction));

				if (!hit)
					return MCP::ToolAnswer{ { { "hit", false } }, {} };
				return MCP::ToolAnswer{ { { "hit", true }, { "distance", hit->Distance },
									   { "position", From(from + glm::normalize(direction) * hit->Distance) },
									   { "entity", hit->Id } },
					{} };
			} });
	}

	void Tools::RegisterMaterials(MCP::Server& server)
	{
		const json values = Values("Properties by name; null puts one back as it was");
		const auto write = [this](const std::string& id, const json& changes)
		{
			const Ref<Assets::Material> scratch = Assets::Material::Create();
			for (const auto& [name, value] : changes.items())
			{
				const Property* property = Properties::Find(Assets::Material::Describe(), name);
				if (!property)
					throw std::runtime_error(std::format("a material has no property {}", name));
				if (!value.is_null() && !Properties::Write(*property, scratch.get(), value))
					throw std::runtime_error(std::format("{} does not take {}", name, value.dump()));
				if (const std::string refusal = Properties::Refusal(*property, value); !refusal.empty())
					throw std::runtime_error(std::format("{}: {}", property->Name, refusal));
				if (property->Type == PropertyType::Asset && value.is_string()
					&& !value.get_ref<const std::string&>().empty()
					&& !Work.Scene().Library.Contains(value.get_ref<const std::string&>()))
					throw std::runtime_error(std::format("there is no asset {}", value.dump()));
			}
			for (const auto& [name, value] : changes.items())
				Work.EditMaterial(id, name, value);
		};
		const auto read = [this](const std::string& id) -> json
		{
			const Ref<Assets::Material> material = Work.Scene().Library.FindMaterial(id);
			if (!material)
				throw std::runtime_error(std::format("there is no material {}", id));
			return { { "id", id }, { "name", material->Name },
				{ "values", Properties::ReadAll(Assets::Material::Describe(), material.get()) } };
		};
		server.Add({ .Name = "get_material",
			.Help = "A material's values, and with schema what each property takes.",
			.Arguments = Arguments({ { "id", Text("Its asset id") }, { "schema", Flag("Adds the properties' types") } },
				{ "id" }),
			.ReadOnly = true,
			.Run = [read](const json& arguments)
			{
				json out = read(arguments["id"].get<std::string>());
				if (arguments.value("schema", false))
					out["properties"] = Schema(Assets::Material::Describe());
				return MCP::ToolAnswer{ out, {} };
			} });
		server.Add({ .Name = "create_material",
			.Help = "Makes a material of the scene's own, plain or like another, for a Mesh's or Decal's Material.",
			.Arguments = Arguments({ { "like", Text("A material to start from") }, { "values", values } }),
			.Run = [this, read, write](const json& arguments)
			{
				const std::string like = arguments.value("like", "");
				if (!like.empty())
					read(like);

				Edit edit(Work, "New material", {});
				const std::string id = Work.NewMaterial(like);

				write(id, arguments.value("values", json::object()));
				edit.Keep();
				return MCP::ToolAnswer{ read(id), {} };
			} });
		server.Add({ .Name = "change_material",
			.Help = "Changes a material everywhere it is used, imported ones included; the import's files stay as they "
					"are.",
			.Arguments = Arguments({ { "id", Text("Its asset id") }, { "values", values } }, { "id", "values" }),
			.Run = [this, read, write](const json& arguments)
			{
				const std::string id = arguments["id"].get<std::string>();
				read(id);
				Edit edit(Work, "Edit material", {});
				write(id, arguments["values"]);
				edit.Keep();
				return MCP::ToolAnswer{ read(id), {} };
			} });
	}

	void Tools::RegisterLooks(MCP::Server& server)
	{
		server.Add({ .Name = "list_looks",
			.Help = "How a frame can be made to look: the pipelines with their passes, and the shaders a scene's "
					"Environment or a material can pick, with the values of each. Reads the shader files that changed "
					"since, and says what is wrong with those that do not work.",
			.Arguments = Arguments({ { "check", Flag("Also compiles every shader, not only those in use") } }),
			.ReadOnly = true,
			.Run = [this](const json& arguments)
			{
				Work.WatchShaders(true);
				json out = { { "folder", Work.ShaderFolder().string() }, { "pipelines", json::object() },
					{ "shaders", json::object() } };

				for (const std::string& name : Render::Pipelines::Names())
				{
					const Render::Pipeline* pipeline = Render::Pipelines::Find(name);
					Render::PassList list;
					pipeline->Build(list);
					json passes = json::array();
					for (const Scope<Render::Pass>& pass : list.Passes)
						passes.push_back(
							{ { "name", pass->Name }, { "reads", pass->Reads }, { "writes", pass->Writes } });
					out["pipelines"][name] = { { "help", pipeline->Help }, { "passes", passes } };
				}
				std::map<std::string, std::string> faults = Assets::ShaderParts::Faults();
				for (const Registered<Assets::ShaderPart>& entry : Assets::ShaderParts::All())
				{
					const Assets::ShaderPart& part = *entry.Item;
					json item = { { "kind", Assets::ShaderParts::SlotName(part.Slot) }, { "help", part.Help },
						{ "functions", part.Functions } };

					item["values"] = Schema(std::span<const Parameter>(part.Parameters));
					if (!entry.Plugin.empty())
						item["from"] = entry.Plugin;
					if (arguments.value("check", false))
					{
						if (const std::string fault = Render::Look::Fault(part, Work.Renderer().Device().Api);
							!fault.empty())
							faults[part.Name + ".hlsli"] = fault;
					}
					out["shaders"][part.Name] = item;
				}
				out["faults"] = faults;
				return MCP::ToolAnswer{ out, {} };
			} });
	}

	void Tools::RegisterFiles(MCP::Server& server)
	{
		const json path = Text("The file, absolute or from the first folder scene_info names");
		const json options = Values("Options of that importer or exporter");
		const json add = Flag("Adds to the open scene instead of replacing it");
		const json discard = Flag("Drop changes that are not saved");

		server.Add({ .Name = "list_formats",
			.Help = "What can be imported and exported, by the plugins that are loaded.",
			.ReadOnly = true,
			.Run = [](const json&)
			{
				json out = { { "importers", json::array() }, { "exporters", json::array() } };
				for (const Registered<Importer>& entry : Registry::All<Importer>())
					out["importers"].push_back({ { "name", entry.Item->Name }, { "label", entry.Item->Label },
						{ "extensions", entry.Item->Extensions }, { "plugin", entry.Plugin } });

				for (const Registered<Exporter>& entry : Registry::All<Exporter>())
					out["exporters"].push_back({ { "name", entry.Item->Name }, { "label", entry.Item->Label },
						{ "extension", entry.Item->Extension }, { "plugin", entry.Plugin },
						{ "options", Schema(std::span<const Parameter>(entry.Item->Options())) } });
				return MCP::ToolAnswer{ out, {} };
			} });

		MCP::Tool open{ .Name = "open_file",
			.Help = "Opens a scene, a model, or anything an importer takes by its extension.",
			.Arguments = Arguments({ { "path", path }, { "add", add }, { "discard", discard } }, { "path" }),
			.Run = [this](const json& arguments)
			{
				KeepWork(arguments);
				const std::filesystem::path file = Files.Readable(arguments["path"].get<std::string>());
				if (!std::filesystem::is_regular_file(file))
					throw std::runtime_error(std::format("there is no file {}", file.string()));

				Work.Open(file, arguments.value("add", false));
				return MCP::ToolAnswer{};
			} };
		const auto opened = [this]
		{
			CheckAnswered(Work);
			return Summary();
		};
		Follow(open, opened);
		server.Add(std::move(open));

		MCP::Tool import{ .Name = "import",
			.Help = "Runs one importer by name, for those that need options or are not opened by a file.",
			.Arguments = Arguments({ { "importer", Text("From list_formats") }, { "path", path },
									   { "options", options }, { "add", add }, { "discard", discard } },
				{ "importer" }),
			.Run = [this](const json& arguments)
			{
				KeepWork(arguments);
				ImportRequest request;
				request.Options = arguments.value("options", json::object());
				MCP::Access::CheckOptions(request.Options);

				if (arguments.contains("path"))
					request.Path = Files.Readable(arguments["path"].get<std::string>()).string();

				Work.Import(arguments["importer"].get<std::string>(), request, arguments.value("add", false));
				return MCP::ToolAnswer{};
			} };
		Follow(import, opened);
		server.Add(std::move(import));

		server.Add({ .Name = "save_scene",
			.Help = "Saves the scene as an .iz file. It keeps where imports came from, not copies of them.",
			.Arguments = Arguments({ { "path", path } }),
			.Run = [this](const json& arguments)
			{
				if (!arguments.contains("path") && Work.File.empty())
					throw std::runtime_error("the scene has no file yet; give a path");

				const std::filesystem::path file = Files.Writable(arguments.value("path", Work.File.string()), ".iz");
				const size_t noticed = Work.Noticed;

				if (!Work.Save(file))
				{
					const std::string error = Work.ErrorSince(noticed);
					throw std::runtime_error(error.empty() ? "it could not be saved" : error);
				}
				return MCP::ToolAnswer{ { { "saved", file.string() } }, {} };
			} });

		server.Add({ .Name = "save_prefab",
			.Help = "Saves entities, with all below them, as an .iz file of their own. Beside the scene, game code can "
					"spawn it by its name.",
			.Arguments = Arguments({ { "ids", Ids() }, { "path", path } }, { "ids", "path" }),
			.Run = [this](const json& arguments)
			{
				std::vector<EntityId> ids;
				for (const json& id : arguments["ids"])
					ids.push_back(Find(id).Id);

				const std::filesystem::path file = Files.Writable(arguments["path"].get<std::string>(), ".iz");
				const size_t noticed = Work.Noticed;
				if (!Work.SavePrefab(file, ids))
					throw std::runtime_error(Work.ErrorSince(noticed));
				return MCP::ToolAnswer{ { { "saved", file.string() } }, {} };
			} });

		MCP::Tool exported{ .Name = "export",
			.Help = "Writes the open scene with one exporter: to a file of its extension, or below a folder.",
			.Arguments =
				Arguments({ { "exporter", Text("From list_formats") }, { "path", path }, { "options", options } },
					{ "exporter", "path" }),
			.Run = [this](const json& arguments)
			{
				const Exporter* exporter = Registry::Find<Exporter>(arguments["exporter"].get<std::string>());
				if (!exporter)
					throw std::runtime_error("there is no such exporter; ask list_formats");

				ExportRequest request;
				request.Path =
					Files.Writable(arguments["path"].get<std::string>(), StringUtils::ToLower(exporter->Extension));
				request.Options = arguments.value("options", json::object());
				MCP::Access::CheckOptions(request.Options);
				Work.Export(exporter->Name, request);
				return MCP::ToolAnswer{};
			} };
		Follow(exported, [] { return json{ { "exported", true } }; });
		server.Add(std::move(exported));

		MCP::Tool packaged{ .Name = "package_game",
			.Help =
				std::format("Makes a program for {} of the open game, which needs no Editor: below that folder, in one "
							"with the game's title. Its code has to be built. What is not given is as the user set "
							"it: {}",
					GamePackage::Platform, Schema(std::span<const Parameter>(GamePackage::Options())).dump()),
			.Arguments = Arguments({ { "path", path }, { "options", Values("Title, Start, Fullscreen and so on") } },
				{ "path" }),
			.Run = [this](const json& arguments)
			{
				const std::filesystem::path folder = Files.Writable(arguments["path"].get<std::string>(), "");
				Work.Package.Make(folder, arguments.value("options", json::object()));
				return MCP::ToolAnswer{};
			} };
		Follow(packaged, [this] { return json{ { "program", Work.Package.Last().string() } }; });
		server.Add(std::move(packaged));
	}

	void Tools::RegisterPlay(MCP::Server& server)
	{
		const auto free = [this]
		{
			if (Watched && Work.Game() && !Work.Paused)
				throw std::runtime_error("the user is playing");
		};
		server.Add({ .Name = "play",
			.Help = "Plays a copy of the scene, with physics and a player that walks. It stands still until act. "
					"Nothing in it changes the scene.",
			.Arguments = Arguments({ { "position", Vector("Where to begin, instead of at the scene's own start") },
				{ "target", Vector("What to look at there") } }),
			.Run = [this, free](const json& arguments)
			{
				free();
				CheckSettled(Work);
				return MCP::ToolAnswer{
					Steps.Play(arguments.empty() ? json::object() : json{ { "camera", arguments } }), {}
				};
			} });
		server.Add({ .Name = "act",
			.Help = "Lets time go on in the game while the player does this, then says where the player is, what is in "
					"front, which sounds are heard, and whether there is ground below. The turn comes first.",
			.Arguments = Arguments({ { "move", Pair("To the right and ahead, -1 to 1") },
				{ "look", Pair("Degrees to turn right and up") }, { "jump", Flag("Jumps") },
				{ "crouch", Flag("Stays low") }, { "sprint", Flag("Runs") },
				{ "actions",
					{ { "type", "array" }, { "items", { { "type", "string" }, { "enum", Play::Actions::Names() } } },
						{ "description", "Held all the while" } } },
				{ "seconds",
					{ { "type", "number" }, { "description", "0.5 if left out" }, { "minimum", 0 },
						{ "maximum", 60 } } } }),
			.Run = [this, free](const json& arguments)
			{
				free();
				return MCP::ToolAnswer{ Steps.Act(arguments), {} };
			} });
		server.Add({ .Name = "build_code",
			.Help = "Compiles the C++ code of the game, which is the Code folder beside the open scene, and loads it. "
					"Makes the folder with an example if there is none. Says where it is, every error, and the "
					"components that the code adds. Write its files as you write any other. The code runs with all "
					"rights of the user.",
			.Run =
				[this, free](const json&)
			{
				free();
				CheckSettled(Work);
				if (Work.File.empty())
					throw std::runtime_error("the scene has no file yet; save it first");

				// Code can do all that the user can, so it has to lie where this program may write.
				[[maybe_unused]] const std::filesystem::path allowed =
					Files.Writable((Work.Code.Folder().parent_path() / "Code.iz").string(), ".iz");
				if (Watched && Work.Code.Exists() && !Work.Code.IsTrusted())
					throw std::runtime_error(
						"this code came with the scene; the user has to build it once, with "
						"Play > Build Code");
				Steps.BuildCode();
				return MCP::ToolAnswer{};
			},
			.Finish = [this]() -> std::optional<MCP::ToolAnswer>
			{
				if (Work.Code.IsBuilding())
					return {};
				return MCP::ToolAnswer{ Steps.Coded(), {} };
			} });
		server.Add({ .Name = "stop_playing",
			.Help = "Ends the game. The scene is as it was before.",
			.Run = [this, free](const json&)
			{
				free();
				Work.StopGame();
				return MCP::ToolAnswer{ Summary(), {} };
			} });
	}

	void Tools::RegisterView(MCP::Server& server)
	{
		const json position = Vector("Where the camera stands");
		const json target = Vector("What it looks at");

		server.Add({ .Name = "set_camera",
			.Help = "Moves the Editor's camera: to a place, or so that entities fill the view.",
			.Arguments = Arguments({ { "position", position }, { "target", target }, { "ids", Ids() },
				{ "fov", { { "type", "number" }, { "minimum", 5 }, { "maximum", 150 } } } }),
			.Run = [this](const json& arguments)
			{
				Work.View = Steps.CameraFrom({ { "camera", arguments } });
				if (arguments.contains("ids"))
				{
					Assets::Bounds box;
					for (const json& id : arguments["ids"])
					{
						const Assets::Bounds part = Work.Scene().BoundsOf(Find(id));
						Assets::BoundsMath::Add(box,
							Assets::BoundsMath::Valid(part)
								? part
								: Assets::Bounds{ vec3(Find(id).World()[3]) - 1.0f, vec3(Find(id).World()[3]) + 1.0f });
					}
					Work.Frame(box);
				}
				return MCP::ToolAnswer{
					{ { "position", From(Work.View.Position) }, { "forward", From(Work.View.Forward()) } }, {}
				};
			} });

		json modes = json::array();
		if (const Property* mode = Properties::Find(Render::RenderSettings::Describe(), "Mode"))
			modes = mode->Options;
		server.Add({ .Name = "render_view",
			.Help = "A picture of the scene from the Editor's camera, or from the place given. While it is played, of "
					"what the player sees.",
			.Arguments = Arguments({ { "position", position }, { "target", target },
				{ "fov", { { "type", "number" }, { "minimum", 5 }, { "maximum", 150 } } },
				{ "width", Number("960 if left out", 64, 1920) }, { "height", Number("540 if left out", 64, 1080) },
				{ "mode", { { "type", "string" }, { "enum", modes } } },
				{ "selected", Flag("Outlines what is selected") } }),
			.ReadOnly = true,
			.Run = [this](const json& arguments)
			{
				json step = { { "camera", arguments }, { "width", arguments.value("width", 960) },
					{ "height", arguments.value("height", 540) }, { "selected", arguments.value("selected", false) } };
				if (arguments.contains("mode"))
					step["settings"]["Mode"] = arguments["mode"];

				MCP::ToolAnswer answer;
				std::vector<uint8_t> pixels;

				Steps.Draw(step, pixels, answer.Data);
				answer.Data.erase("settings");

				std::string error;
				answer.Picture = Assets::Images::EncodePng(pixels, answer.Data["width"], answer.Data["height"], error);
				if (answer.Picture.empty())
					throw std::runtime_error(error);
				return answer;
			} });
	}
}

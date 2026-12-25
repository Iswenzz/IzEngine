#include "Document.hpp"

namespace IzEngine::GLTF
{
	using nlohmann::json;

	constexpr uint32_t GlbMagic = 0x46546C67;
	constexpr uint32_t GlbJson = 0x4E4F534A;
	constexpr uint32_t GlbBinary = 0x004E4942;
	// Zeros need no bytes in the file, so their number has to be limited by itself.
	constexpr int64_t MostZeros = 1 << 24;

	const float* Table::Row(size_t index) const
	{
		return Values.data() + index * static_cast<size_t>(Width);
	}

	static std::runtime_error Wrong(const std::string& text)
	{
		return std::runtime_error("the glTF file is damaged: " + text);
	}

	float Read::Number(const json& object, const char* key, float fallback)
	{
		const auto it = object.find(key);
		if (it == object.end())
			return fallback;
		if (!it->is_number())
			throw Wrong(std::format("\"{}\" is not a number", key));

		const auto value = it->get<float>();
		if (!std::isfinite(value))
			throw Wrong(std::format("\"{}\" is too large", key));
		return value;
	}

	// Fallback when the member is missing; throws when it is no whole number from 0 up.
	int64_t Read::Whole(const json& object, const char* key, int64_t fallback)
	{
		const auto it = object.find(key);
		if (it == object.end())
			return fallback;

		constexpr double Most = 1ll << 40;
		const double value = it->is_number() ? it->get<double>() : -1.0;

		if (!(value >= 0.0) || value > Most || value != std::floor(value))
			throw Wrong(std::format("\"{}\" is not a whole number", key));
		return static_cast<int64_t>(value);
	}

	std::string Read::Text(const json& object, const char* key, const std::string& fallback)
	{
		const auto it = object.find(key);
		return it != object.end() && it->is_string() ? it->get<std::string>() : fallback;
	}

	bool Read::Flag(const json& object, const char* key, bool fallback)
	{
		const auto it = object.find(key);
		return it != object.end() && it->is_boolean() ? it->get<bool>() : fallback;
	}

	bool Read::Numbers(const json& object, const char* key, std::span<float> values)
	{
		const auto it = object.find(key);
		if (it == object.end())
			return false;
		if (!it->is_array() || it->size() != values.size())
			throw Wrong(std::format("\"{}\" does not hold {} numbers", key, values.size()));

		for (size_t i = 0; i < values.size(); i++)
		{
			const json& item = (*it)[i];
			if (!item.is_number() || !std::isfinite(item.get<float>()))
				throw Wrong(std::format("\"{}\" holds something that is not a number", key));

			values[i] = item.get<float>();
		}
		return true;
	}

	const json& Read::Object(const json& object, const char* key)
	{
		static const json empty = json::object();
		const auto it = object.find(key);
		return it != object.end() && it->is_object() ? *it : empty;
	}

	const json& Read::List(const json& object, const char* key)
	{
		static const json empty = json::array();
		const auto it = object.find(key);
		return it != object.end() && it->is_array() ? *it : empty;
	}

	const json& Read::Extension(const json& object, const char* name)
	{
		return Object(Object(object, "extensions"), name);
	}

	static std::vector<uint8_t> ReadFile(const std::filesystem::path& path)
	{
		std::ifstream file(path, std::ios::binary | std::ios::ate);
		if (!file)
			throw std::runtime_error("cannot open " + path.string());

		const std::streamoff size = file.tellg();
		std::vector<uint8_t> data(static_cast<size_t>(std::max<std::streamoff>(size, 0)));

		file.seekg(0);
		file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));

		if (!file)
			throw std::runtime_error("cannot read " + path.string());
		return data;
	}

	static std::vector<uint8_t> FromBase64(std::string_view text)
	{
		std::vector<uint8_t> data;
		data.reserve(text.size() / 4 * 3);
		uint32_t bits = 0;
		int count = 0;

		for (const char c : text)
		{
			int value;
			if (c >= 'A' && c <= 'Z')
				value = c - 'A';
			else if (c >= 'a' && c <= 'z')
				value = c - 'a' + 26;
			else if (c >= '0' && c <= '9')
				value = c - '0' + 52;
			else if (c == '+' || c == '-')
				value = 62;
			else if (c == '/' || c == '_')
				value = 63;
			else if (c == '=')
				break;
			else
				throw Wrong("base64 text with other characters in it");

			bits = bits << 6 | static_cast<uint32_t>(value);
			count += 6;

			if (count >= 8)
			{
				count -= 8;
				data.push_back(static_cast<uint8_t>(bits >> count));
			}
		}
		return data;
	}

	static std::string Unescape(const std::string& uri)
	{
		std::string text;
		for (size_t i = 0; i < uri.size(); i++)
		{
			unsigned value = 0;
			if (uri[i] == '%' && i + 2 < uri.size()
				&& std::from_chars(uri.data() + i + 1, uri.data() + i + 3, value, 16).ptr == uri.data() + i + 3)
			{
				text += static_cast<char>(value);
				i += 2;
			}
			else
				text += uri[i];
		}
		return text;
	}

	// A link may only lead to files near this one: a drive, a share or a web address is refused.
	std::vector<uint8_t> Document::Fetch(const std::string& uri) const
	{
		if (uri.starts_with("data:"))
		{
			const size_t comma = uri.find(',');
			if (comma == std::string::npos || !std::string_view(uri).substr(0, comma).ends_with(";base64"))
				throw Wrong("a data link that is not base64");
			return FromBase64(std::string_view(uri).substr(comma + 1));
		}
		std::string text = Unescape(uri);
		std::ranges::replace(text, '\\', '/');
		if (text.empty() || text.front() == '/' || text.contains(':') || text.contains('\0'))
			throw std::runtime_error("the glTF file links to \"" + uri + "\", which is not beside it");
		return ReadFile(Folder / std::filesystem::path(std::u8string(text.begin(), text.end())));
	}

	void Document::Open(const std::filesystem::path& path)
	{
		Folder = path.parent_path();
		const std::vector<uint8_t> file = ReadFile(path);
		std::span<const uint8_t> text = file;
		std::vector<uint8_t> binary;
		const auto word = [&](size_t at)
		{
			uint32_t value = 0;
			if (at + 4 > file.size())
				throw Wrong("it ends too early");

			std::memcpy(&value, file.data() + at, 4);
			return value;
		};
		if (file.size() >= 4 && word(0) == GlbMagic)
		{
			if (word(4) != 2)
				throw std::runtime_error(std::format("glTF binary version {} is not supported", word(4)));

			text = {};
			size_t at = 12;
			while (at + 8 <= file.size())
			{
				const size_t length = word(at);
				const uint32_t kind = word(at + 4);

				at += 8;
				if (length > file.size() - at)
					throw Wrong("a chunk is longer than the file");
				if (kind == GlbJson && text.empty())
					text = std::span(file).subspan(at, length);
				else if (kind == GlbBinary && binary.empty())
					binary.assign(file.begin() + static_cast<std::ptrdiff_t>(at),
						file.begin() + static_cast<std::ptrdiff_t>(at + length));
				at += (length + 3) & ~size_t(3);
			}
		}
		Root = json::parse(text.begin(), text.end(), nullptr, false);
		if (!Root.is_object())
			throw Wrong("its text is not JSON");

		const json& asset = Read::Object(Root, "asset");
		if (!Read::Text(asset, "version").starts_with("2."))
			throw std::runtime_error("only glTF 2 is supported, and this is \"" + Read::Text(asset, "version") + "\"");

		static const std::set<std::string> known = { "KHR_lights_punctual", "KHR_texture_transform",
			"KHR_mesh_quantization", "KHR_materials_unlit", "KHR_materials_emissive_strength", "KHR_materials_ior",
			"KHR_materials_specular" };
		for (const json& name : Read::List(Root, "extensionsRequired"))
		{
			if (!name.is_string() || !known.contains(name.get<std::string>()))
				throw std::runtime_error(
					"the file needs the glTF extension " + name.dump() + ", which is not supported");
		}
		for (const json& name : Read::List(Root, "extensionsUsed"))
		{
			if (name.is_string() && !known.contains(name.get<std::string>()))
				Warn("The extension " + name.get<std::string>() + " was left out");
		}
		const size_t count = Count("buffers");
		for (size_t i = 0; i < count; i++)
		{
			const json& buffer = Item("buffers", static_cast<int64_t>(i));
			const std::string uri = Read::Text(buffer, "uri");

			if (uri.empty() && i)
				throw Wrong(std::format("buffer {} is nowhere", i));

			std::vector<uint8_t> data = uri.empty() ? std::move(binary) : Fetch(uri);
			const auto length = static_cast<size_t>(Read::Whole(buffer, "byteLength", 0));

			if (data.size() < length)
				throw Wrong(std::format("buffer {} has {} bytes where {} are named", i, data.size(), length));

			data.resize(length);
			Buffers.push_back(std::move(data));
		}
	}

	size_t Document::Count(const char* list) const
	{
		return Read::List(Root, list).size();
	}

	const json& Document::Item(const char* list, int64_t index) const
	{
		const json& items = Read::List(Root, list);
		if (index < 0 || index >= static_cast<int64_t>(items.size()) || !items[static_cast<size_t>(index)].is_object())
			throw Wrong(std::format("number {} of its {} is missing", index, list));
		return items[static_cast<size_t>(index)];
	}

	std::span<const uint8_t> Document::View(int64_t index, size_t& stride) const
	{
		const json& view = Item("bufferViews", index);
		const int64_t buffer = Read::Whole(view, "buffer", -1);

		if (buffer < 0 || buffer >= static_cast<int64_t>(Buffers.size()))
			throw Wrong(std::format("view {} reads buffer {}", index, buffer));

		const std::vector<uint8_t>& data = Buffers[static_cast<size_t>(buffer)];
		const auto offset = static_cast<size_t>(Read::Whole(view, "byteOffset", 0));
		const auto length = static_cast<size_t>(Read::Whole(view, "byteLength", 0));

		stride = static_cast<size_t>(Read::Whole(view, "byteStride", 0));
		if (offset > data.size() || length > data.size() - offset)
			throw Wrong(std::format("view {} reads past its buffer", index));
		return std::span(data).subspan(offset, length);
	}

	static size_t ComponentSize(int64_t type)
	{
		switch (type)
		{
		case 5120:
		case 5121:
			return 1;
		case 5122:
		case 5123:
			return 2;
		case 5125:
		case 5126:
			return 4;
		default:
			throw Wrong(std::format("numbers of kind {}", type));
		}
	}

	static double Component(const uint8_t* at, int64_t type, bool normalized)
	{
		const auto read = [&]<typename T>(T value)
		{
			std::memcpy(&value, at, sizeof(T));
			if (!normalized)
				return static_cast<double>(value);
			return std::max(static_cast<double>(value) / static_cast<double>(std::numeric_limits<T>::max()), -1.0);
		};
		switch (type)
		{
		case 5120:
			return read(int8_t());
		case 5121:
			return read(uint8_t());
		case 5122:
			return read(int16_t());
		case 5123:
			return read(uint16_t());
		case 5125:
			return read(uint32_t());
		default:
			float value;
			std::memcpy(&value, at, sizeof(value));
			return value;
		}
	}

	std::vector<double> Document::Elements(const json& accessor, int width, bool whole) const
	{
		static const std::map<std::string, int> widths = { { "SCALAR", 1 }, { "VEC2", 2 }, { "VEC3", 3 }, { "VEC4", 4 },
			{ "MAT4", 16 } };
		const std::string kind = Read::Text(accessor, "type");
		const auto found = widths.find(kind);

		if (found == widths.end() || (width && found->second != width))
			throw Wrong(std::format("an accessor of kind \"{}\" where {} numbers are needed", kind, width));

		width = found->second;
		const int64_t type = Read::Whole(accessor, "componentType", 0);
		const bool normalized = !whole && Read::Flag(accessor, "normalized", false);
		const size_t size = ComponentSize(type) * static_cast<size_t>(width);
		const int64_t count = Read::Whole(accessor, "count", 0);

		if (whole && (type == 5126 || type == 5120 || type == 5122))
			throw Wrong("indices that are not whole numbers from 0 up");

		const auto copy = [&](int64_t view, size_t offset, int64_t rows, int64_t of, size_t bytes, int across,
							  bool scaled, const auto& take)
		{
			size_t stride = 0;
			const std::span<const uint8_t> data = View(view, stride);

			stride = stride ? stride : bytes;
			if (stride < bytes)
				throw Wrong("rows that lie over each other");
			if (rows
				&& (offset > data.size() || data.size() - offset < bytes
					|| static_cast<uint64_t>(rows - 1) > (data.size() - offset - bytes) / stride))
				throw Wrong(std::format("an accessor reads past view {}", view));

			const size_t part = ComponentSize(of);
			for (size_t row = 0; row < static_cast<size_t>(rows); row++)
			{
				for (int column = 0; column < across; column++)
					take(row, column,
						Component(data.data() + offset + row * stride + static_cast<size_t>(column) * part, of,
							scaled));
			}
		};

		std::vector<double> values;
		const auto put = [&](size_t row, int column, double value)
		{
			if (!std::isfinite(value))
				throw Wrong("a number that is not finite");

			values[row * static_cast<size_t>(width) + static_cast<size_t>(column)] = value;
		};
		if (accessor.contains("bufferView"))
		{
			const int64_t view = Read::Whole(accessor, "bufferView", 0);
			size_t stride = 0;

			if (static_cast<uint64_t>(count) > View(view, stride).size())
				throw Wrong(std::format("an accessor reads past view {}", view));

			values.resize(static_cast<size_t>(count) * static_cast<size_t>(width));
			copy(view, static_cast<size_t>(Read::Whole(accessor, "byteOffset", 0)), count, type, size, width,
				normalized, put);
		}
		else if (count > MostZeros)
			throw Wrong(std::format("{} zeros", count));
		else
			values.resize(static_cast<size_t>(count) * static_cast<size_t>(width));

		const json& sparse = Read::Object(accessor, "sparse");
		const int64_t changed = Read::Whole(sparse, "count", 0);

		if (changed > count)
			throw Wrong("an accessor changes more than it has");
		if (changed)
		{
			const json& places = Read::Object(sparse, "indices");
			const json& news = Read::Object(sparse, "values");
			const int64_t of = Read::Whole(places, "componentType", 0);

			if (of != 5121 && of != 5123 && of != 5125)
				throw Wrong("indices that are not whole numbers from 0 up");

			std::vector<size_t> rows(static_cast<size_t>(changed));
			copy(Read::Whole(places, "bufferView", -1), static_cast<size_t>(Read::Whole(places, "byteOffset", 0)),
				changed, of, ComponentSize(of), 1, false,
				[&](size_t row, int, double value)
				{
					if (value >= static_cast<double>(count))
						throw Wrong("an accessor changes what it does not have");

					rows[row] = static_cast<size_t>(value);
				});
			copy(Read::Whole(news, "bufferView", -1), static_cast<size_t>(Read::Whole(news, "byteOffset", 0)), changed,
				type, size, width, normalized,
				[&](size_t row, int column, double value) { put(rows[row], column, value); });
		}
		return values;
	}

	Table Document::Numbers(int64_t accessor, int width) const
	{
		const std::vector<double> values = Elements(Item("accessors", accessor), width, false);
		Table table;

		table.Width = width;
		table.Count = values.size() / static_cast<size_t>(width);
		table.Values.resize(values.size());
		std::ranges::transform(values, table.Values.begin(), [](double value) { return static_cast<float>(value); });
		return table;
	}

	std::vector<uint32_t> Document::Indices(int64_t accessor) const
	{
		const std::vector<double> values = Elements(Item("accessors", accessor), 1, true);
		std::vector<uint32_t> indices(values.size());

		std::ranges::transform(values, indices.begin(), [](double value) { return static_cast<uint32_t>(value); });
		return indices;
	}

	std::vector<uint8_t> Document::Picture(int64_t image) const
	{
		const json& item = Item("images", image);
		if (const std::string uri = Read::Text(item, "uri"); !uri.empty())
			return Fetch(uri);

		size_t stride = 0;
		const std::span<const uint8_t> data = View(Read::Whole(item, "bufferView", -1), stride);
		return { data.begin(), data.end() };
	}

	void Document::Warn(const std::string& text)
	{
		if (std::ranges::find(Warnings, text) == Warnings.end() && Warnings.size() < 100)
			Warnings.push_back(text);
	}
}

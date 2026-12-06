#include "text/FontRegistry.h"
#include "text/FontMatcher.h"
#include "core/Logger.h"
#include "text/HarfbuzzUtils.h"
#include "utils/ScopedProfiler.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <utility>

namespace mocca::mtext
{
	struct FontRegistry::LoadedFaces
	{
		std::mutex Mutex;
		std::unordered_map<FontFaceId, detail::FacePtr> Faces;
	};

	FontRegistry::FontRegistry() : _loaded(std::make_unique<LoadedFaces>())
	{
	}

	FontRegistry::~FontRegistry() = default;

	auto FontRegistry::Face(FontFaceId id) -> hb_face_t*
	{
		std::unique_lock lock{_loaded->Mutex};

		if (auto it = _loaded->Faces.find(id); it != _loaded->Faces.end())
		{
			return it->second.get();
		}

		if (id >= _entries.size())
		{
			lock.unlock();
			mc_error(
				ErrorCode::InvalidArgument,
				"font face id {} is not registered",
				id
			);
			return nullptr;
		}

		const auto& entry = _entries[id];

		detail::BlobPtr blob = detail::makeBlob(entry.Source);
		if ((blob == nullptr) || (hb_blob_get_length(blob.get()) == 0))
		{
			lock.unlock();
			mc_error(
				ErrorCode::InvalidArgument,
				"font {} contains no readable data",
				entry.Desc.Family
			);
			return nullptr;
		}

		auto face = detail::FacePtr{
			hb_face_create(blob.get(), entry.Desc.FaceIndex),
			hb_face_destroy
		};
		if (face == nullptr)
		{
			lock.unlock();
			mc_error(
				ErrorCode::InvalidArgument,
				"could not create face {} (index {})",
				entry.Desc.Family,
				entry.Desc.FaceIndex
			);
			return nullptr;
		}

		auto it = _loaded->Faces.emplace(id, std::move(face)).first;
		return it->second.get();
	}

	auto FontRegistry::Normalize(std::string_view s) -> std::string
	{
		std::string out(s);
		std::transform(
			out.begin(),
			out.end(),
			out.begin(),
			[](unsigned char c) -> char { return char(std::tolower(c)); }
		);
		return out;
	}

	void FontRegistry::RegisterFile(
		const std::string& path,
		const FontDescriptorOverrides& overrides
	)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file)
		{
			mc_error(
				ErrorCode::InvalidArgument,
				"font file {} either does not exist or cant be read from",
				path
			);
			return;
		}

		_registerSource(
			FontSource{path},
			std::filesystem::path(path).stem().string(),
			path,
			overrides
		);
	}

	void FontRegistry::RegisterMemory(
		std::span<const std::byte> data,
		bool copy,
		const FontDescriptorOverrides& overrides
	)
	{
		if (data.empty())
		{
			mc_error(ErrorCode::InvalidArgument, "font memory buffer is empty");
			return;
		}

		_registerSource(
			FontSource{FontMemorySource{.Data = data, .Copy = copy}},
			overrides.Family.value_or("<memory>"),
			"<memory>",
			overrides
		);
	}

	void FontRegistry::_registerSource(
		const FontSource& source,
		std::string_view fallbackFamily,
		std::string_view label,
		const FontDescriptorOverrides& overrides
	)
	{
		mc_profileFunction();
		auto faces = detail::loadFaces(
			source,
			static_cast<int32_t>(overrides.FaceSelector.value_or(-1)),
			fallbackFamily
		);

		if (faces.empty())
		{
			mc_error(
				ErrorCode::InvalidArgument,
				"font {} contains no readable faces",
				label
			);
			return;
		}

		for (auto& loaded : faces)
		{
			FontDescriptor& descr = loaded.Desc;

#undef mc_fontProperty
#define mc_fontProperty(name, type)                                            \
	if (overrides.name)                                                        \
	{                                                                          \
		descr.name = overrides.name.value();                                   \
	}
			mc_fontProperties
#undef mc_fontProperty

				if (overrides.Family)
			{
				descr.Family = overrides.Family.value();
			}

			auto& family = _families[Normalize(descr.Family)];

			bool duplicate = std::any_of(
				family.begin(),
				family.end(),
				[&](auto id) -> auto { return _entries[id].Desc == descr; }
			);
			if (duplicate)
			{
				mc_error(
					ErrorCode::InvalidArgument,
					"font face {} (index {}) from {} is already registered",
					descr.Family,
					descr.FaceIndex,
					label
				);
				continue;
			}

			FontEntry entry;
			entry.Id = _entries.size();
			entry.Desc = std::move(descr);
			entry.Source = source;

			family.push_back(entry.Id);
			_entries.push_back(std::move(entry));

			{
				std::lock_guard lock{_loaded->Mutex};
				_loaded->Faces.emplace(
					_entries.back().Id,
					std::move(loaded.Face)
				);
			}

			mc_debug(
				"added entry ({}) to font family {} from file",
				_entries.back().Id,
				_entries.back().Desc.Family
			);
		}
	}

	auto FontRegistry::MatchIn(
		std::span<const FontFaceId> ids,
		const FontRequest& q
	) const -> FontMatch
	{
		mc_profileFunction();
		std::vector<const FontDescriptor*> candidates;
		candidates.reserve(ids.size());
		for (auto id : ids)
		{
			candidates.push_back(&_entries[id].Desc);
		}

		auto best = FontMatcher::Best(candidates, q);
		if (!best)
		{
			return {};
		}

		FontMatch m;
		m.Id = ids[best.Index];
		m.Weight = best.Weight;
		m.Stretch = best.Stretch;
		m.Slant = best.Slant;
		return m;
	}

	auto FontRegistry::MatchStack(
		std::span<const std::string> families,
		const FontRequest& q
	) const -> FontStack
	{
		mc_profileFunction();

		FontStack out;
		out.Request = q;
		out.Entries.reserve(families.size());

		for (const auto& name : families)
		{
			FontStackEntry e;
			e.Requested = name;
			e.Resolved = Normalize(name);

			if (auto a = _aliases.find(e.Resolved); a != _aliases.end())
			{
				e.Resolved = a->second;
				e.ViaAlias = true;
			}

			if (auto it = _families.find(e.Resolved); it != _families.end())
			{
				e.Match = MatchIn(it->second, q);
			}

			out.Entries.push_back(std::move(e));
		}
		return out;
	}

	auto FontRegistry::Match(
		std::string_view family,
		const FontRequest& q
	) const -> FontMatch
	{
		std::string one(family);
		auto stack = MatchStack(std::span<const std::string>(&one, 1), q);
		return stack.Entries[0].Match;
	}

	void FontRegistry::SetAlias(std::string_view alias, std::string_view family)
	{
		_aliases[Normalize(alias)] = Normalize(family);
	}

	void FontRegistry::DumpStack(const FontStack& s) const
	{
#ifdef DEBUG
		for (const auto& e : s.Entries)
		{
			if (!e.Match)
			{
				mc_debug("  {:<14} -> not registered", e.Requested);
				continue;
			}
			const auto& d = _entries[e.Match.Id].Desc;
			mc_debug(
				"  {:<14} -> #{} {} w{:g} s{:g} {}{}",
				e.Requested,
				e.Match.Id,
				d.Family,
				e.Match.Weight,
				e.Match.Stretch,
				d.Style == styles::FontStyleEnum::Normal   ? "normal"
				: d.Style == styles::FontStyleEnum::Italic ? "italic"
														   : "oblique",
				e.ViaAlias ? "  (alias)" : ""
			);
		}
#else
		mc_error(ErrorCode::InvalidState, "DumpStack is debug only");
#endif
	}
}

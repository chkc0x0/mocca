#include "text/FontRegistry.h"
#include "core/Logger.h"
#include "core/async/Mailbox.h"
#include "core/async/ThreadPool.h"
#include "text/EmbeddedFont.h"
#include "text/FontMatcher.h"
#include "text/HarfbuzzUtils.h"
#include "text/TextLayoutBuilder.h"
#include "text/TextShaper.h"
#include "utils/Metrics.h"
#include "utils/ScopedProfiler.h"
#include "utils/ThreadGuard.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace mocca::mtext
{
	using Bytes = std::vector<std::byte>;

	auto readFileBytes(const std::string& path) -> std::shared_ptr<const Bytes>
	{
		std::ifstream file(path, std::ios::binary | std::ios::ate);
		if (!file)
		{
			return nullptr;
		}

		auto size = file.tellg();
		if (size <= 0)
		{
			return nullptr;
		}

		file.seekg(0);
		auto bytes = std::make_shared<Bytes>(static_cast<size_t>(size));
		if (!file.read(
				reinterpret_cast<char*>(bytes->data()),
				static_cast<std::streamsize>(size)
			))
		{
			return nullptr;
		}

		return bytes;
	}

	auto appendRange(std::string& out, const mocca::Range<float>& range) -> void
	{
		out += '[';
		out += std::to_string(range.Lo);
		out += ',';
		out += std::to_string(range.Hi);
		out += ']';
	}

	struct FontRegistry::LoadedFaces
	{
		std::mutex Mutex;
		std::unordered_map<FontFaceId, detail::FacePtr> Faces;
	};

	struct FontRegistry::Lifetime
	{
		FontRegistry* Owner = nullptr;
	};

	struct FontRegistry::ParsedFaces
	{
		std::vector<detail::LoadedFace> Faces;
	};

	FontRegistry::FontRegistry()
		: _loaded(std::make_unique<LoadedFaces>()),
		  _lifetime(std::make_shared<Lifetime>())
	{
		_lifetime->Owner = this;

		RegisterMemory(
			detail::embeddedInterFont(),
			false,
			FontDescriptorOverrides{
				.Family = std::string(DefaultFamilyName),
				.Weight = {{100, 900}},
			}
		);

		SetAlias("sans-serif", DefaultFamilyName);

		if (auto match = Match(DefaultFamilyName, FontRequest{}))
		{
			_defaultFace = match.Id;
		}
	}

	FontRegistry::~FontRegistry()
	{
		if (_lifetime != nullptr)
		{
			_lifetime->Owner = nullptr;
		}
	}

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
			[](unsigned char c) -> char
			{ return static_cast<char>(std::tolower(c)); }
		);
		return out;
	}

	auto FontRegistry::ExpectedFamily(
		const std::string& path,
		const FontDescriptorOverrides& overrides
	) -> std::string
	{
		if (overrides.Family)
		{
			return overrides.Family.value();
		}

		return std::filesystem::path(path).stem().string();
	}

	auto FontRegistry::AsyncKey(
		const std::string& path,
		const FontDescriptorOverrides& overrides
	) -> std::string
	{
		std::string key = path;
		key += '\x1f';

		if (overrides.Family)
		{
			key += overrides.Family.value();
		}

		key += '\x1f';
		key += std::to_string(overrides.FaceSelector.value_or(~uint32_t{0}));

		if (overrides.Weight)
		{
			key += '\x1f';
			appendRange(key, overrides.Weight.value());
		}

		if (overrides.Stretch)
		{
			key += '\x1f';
			appendRange(key, overrides.Stretch.value());
		}

		if (overrides.Slant)
		{
			key += '\x1f';
			appendRange(key, overrides.Slant.value());
		}

		if (overrides.Style)
		{
			key += '\x1f';
			key += std::to_string(
				static_cast<uint32_t>(overrides.Style.value())
			);
		}

		return key;
	}

	void FontRegistry::RegisterFile(
		const std::string& path,
		const FontDescriptorOverrides& overrides
	)
	{
		mc_assertUiThread("FontRegistry::RegisterFile");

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
			ExpectedFamily(path, overrides),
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
		mc_assertUiThread("FontRegistry::RegisterMemory");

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

	void FontRegistry::RegisterMemory(
		const std::shared_ptr<const std::vector<std::byte>>& data,
		const FontDescriptorOverrides& overrides
	)
	{
		mc_assertUiThread("FontRegistry::RegisterMemory");

		if ((data == nullptr) || data->empty())
		{
			mc_error(ErrorCode::InvalidArgument, "font memory buffer is empty");
			return;
		}

		_registerSource(
			FontSource{
				FontMemorySource{
					.Data = std::span<const std::byte>(*data),
					.Copy = false,
				},
			},
			overrides.Family.value_or("<memory>"),
			"<memory>",
			overrides,
			data
		);
	}

	void FontRegistry::_registerSource(
		const FontSource& source,
		std::string_view fallbackFamily,
		std::string_view label,
		const FontDescriptorOverrides& overrides,
		std::shared_ptr<const std::vector<std::byte>> owner
	)
	{
		mc_profileFunction();
		mocca::detail::Metrics::Scoped stage{
			mocca::detail::Metrics::Stage::FontLoad
		};

		auto faces = ParseFaces(source, overrides, fallbackFamily);

		_registerLoaded(source, std::move(owner), faces, overrides, label);
	}

	auto FontRegistry::ParseFaces(
		const FontSource& source,
		const FontDescriptorOverrides& overrides,
		std::string_view fallbackFamily
	) -> std::shared_ptr<ParsedFaces>
	{
		auto parsed = std::make_shared<ParsedFaces>();
		parsed->Faces = detail::loadFaces(
			source,
			static_cast<int32_t>(overrides.FaceSelector.value_or(-1)),
			fallbackFamily
		);

		if (parsed->Faces.empty())
		{
			return nullptr;
		}

		return parsed;
	}

	auto FontRegistry::_registerLoaded(
		const FontSource& source,
		std::shared_ptr<const std::vector<std::byte>> owner,
		const std::shared_ptr<ParsedFaces>& faces,
		const FontDescriptorOverrides& overrides,
		std::string_view label
	) -> FontFaceIds
	{
		mc_assertUiThread("FontRegistry::_registerLoaded");

		if ((faces == nullptr) || faces->Faces.empty())
		{
			mc_error(
				ErrorCode::InvalidArgument,
				"font {} contains no readable faces",
				label
			);
			return {};
		}

		FontFaceIds ids;
		ids.reserve(faces->Faces.size());

		for (auto& loaded : faces->Faces)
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
			ids.push_back(_entries.back().Id);

			{
				std::scoped_lock lock{_loaded->Mutex};
				_loaded->Faces.emplace(
					_entries.back().Id,
					std::move(loaded.Face)
				);
			}

			mc_debug(
				"added entry ({}) to font family {}",
				_entries.back().Id,
				_entries.back().Desc.Family
			);
		}

		if (ids.empty())
		{
			return ids;
		}

		if (owner != nullptr)
		{
			_buffers.push_back(std::move(owner));
		}

		_invalidate();
		return ids;
	}

	auto FontRegistry::RegisterFileAsync(
		const std::string& path,
		const FontDescriptorOverrides& overrides
	) -> Promise<FontFaceIds>
	{
		mc_assertUiThread("FontRegistry::RegisterFileAsync");

		auto key = AsyncKey(path, overrides);
		return _submitAsync(
			key,
			path,
			ExpectedFamily(path, overrides),
			[path](const async::CancelToken&) -> std::shared_ptr<const Bytes>
			{ return readFileBytes(path); },
			overrides
		);
	}

	auto FontRegistry::RegisterMemoryAsync(
		const std::shared_ptr<const std::vector<std::byte>>& data,
		const FontDescriptorOverrides& overrides
	) -> Promise<FontFaceIds>
	{
		mc_assertUiThread("FontRegistry::RegisterMemoryAsync");

		if ((data == nullptr) || data->empty())
		{
			return Promise<FontFaceIds>::Rejected(
				std::make_exception_ptr(
					std::runtime_error("font memory buffer is empty")
				)
			);
		}

		auto key = std::string{"<memory>"} + '\x1f' +
				   std::to_string(reinterpret_cast<uintptr_t>(data.get()));

		return _submitAsync(
			key,
			"<memory>",
			overrides.Family.value_or("<memory>"),
			[data](const async::CancelToken&) -> std::shared_ptr<const Bytes>
			{ return data; },
			overrides
		);
	}

	struct FontRegistry::FontLoadJob
	{
	public:
		std::shared_ptr<Lifetime> Guard;
		FontDescriptorOverrides Overrides;
		std::function<std::shared_ptr<const std::vector<std::byte>>(
			const async::CancelToken&
		)>
			Fetch;
		std::string Name;
		std::string Fallback;
		async::CancelToken Token;
		Promise<FontFaceIds>::Resolve Resolve;
		Promise<FontFaceIds>::Reject Reject;

		std::shared_ptr<const std::vector<std::byte>> Bytes;
		std::shared_ptr<ParsedFaces> Faces;
	};

	void FontRegistry::PostReject(const FontLoadJob& job, std::string reason)
	{
		async::postToMain(
			[guard = job.Guard,
			 reject = job.Reject,
			 reason = std::move(reason)]() -> void
			{
				if (guard->Owner == nullptr)
				{
					return;
				}

				reject(std::make_exception_ptr(std::runtime_error(reason)));
			}
		);
	}

	void
	FontRegistry::PostError(const FontLoadJob& job, const std::exception_ptr& error)
	{
		async::postToMain(
			[guard = job.Guard, reject = job.Reject, error]() -> void
			{
				if (guard->Owner == nullptr)
				{
					return;
				}

				reject(error);
			}
		);
	}

	auto FontRegistry::LoadFaces(
		FontLoadJob& job,
		const async::CancelToken& jobToken
	) -> bool
	{
		mocca::detail::Metrics::Scoped stage{
			mocca::detail::Metrics::Stage::FontLoad
		};

		try
		{
			job.Bytes = job.Fetch(jobToken);

			if (job.Bytes != nullptr && !job.Bytes->empty())
			{
				job.Faces = FontRegistry::ParseFaces(
					FontSource{
						FontMemorySource{
							.Data = std::span<const std::byte>(*job.Bytes),
							.Copy = false,
						},
					},
					job.Overrides,
					job.Fallback
				);
			}
		}
		catch (...)
		{
			PostError(job, std::current_exception());
			return false;
		}

		return true;
	}

	void FontRegistry::FinishLoad(const FontLoadJob& job)
	{
		async::postToMain(
			[job]() mutable -> void
			{
				auto* self = job.Guard->Owner;
				if (self == nullptr)
				{
					return;
				}

				if (job.Token.Cancelled())
				{
					job.Reject(
						std::make_exception_ptr(async::CancelledError{})
					);
					return;
				}

				auto ids = self->_registerLoaded(
					FontSource{
						FontMemorySource{
							.Data = std::span<const std::byte>(*job.Bytes),
							.Copy = false,
						},
					},
					job.Bytes,
					job.Faces,
					job.Overrides,
					job.Name
				);

				if (ids.empty())
				{
					job.Reject(
						std::make_exception_ptr(
							std::runtime_error(
								"font " + job.Name +
								" adds no new faces (already registered?)"
							)
						)
					);
					return;
				}

				job.Resolve(std::move(ids));
			}
		);
	}

	void
	FontRegistry::RunLoad(FontLoadJob job, const async::CancelToken& token)
	{
		if (job.Token.Cancelled() || token.Cancelled())
		{
			return;
		}

		if (!LoadFaces(job, token))
		{
			return;
		}

		if (job.Bytes == nullptr || job.Bytes->empty())
		{
			PostReject(job, "font " + job.Name + " could not be read");
			return;
		}

		if (job.Faces == nullptr)
		{
			PostReject(
				job,
				"font " + job.Name + " contains no readable faces"
			);
			return;
		}

		FinishLoad(job);
	}

	auto FontRegistry::_submitAsync(
		const std::string& key,
		std::string_view label,
		std::string_view family,
		std::function<std::shared_ptr<
			const std::vector<std::byte>>(const async::CancelToken&)> fetch,
		const FontDescriptorOverrides& overrides
	) -> Promise<FontFaceIds>
	{
		mc_assertUiThread("FontRegistry::_submitAsync");

		if (auto it = _inflight.find(key); it != _inflight.end())
		{
			return it->second;
		}

		_addPending(family);

		auto guard = _lifetime;
		std::string name{label};
		std::string fallback{family};

		auto promise = Promise<FontFaceIds>::New(
			[guard, fallback, overrides, fetch = std::move(fetch), name](
				const Promise<FontFaceIds>::Resolve& resolve,
				const Promise<FontFaceIds>::Reject& reject,
				const async::CancelToken& token
			) -> void
			{
				FontLoadJob job{
					.Guard = guard,
					.Overrides = overrides,
					.Fetch = fetch,
					.Name = name,
					.Fallback = fallback,
					.Token = token,
					.Resolve = resolve,
					.Reject = reject,
				};

				auto* pool = async::defaultPool();
				if (pool != nullptr && !pool->Inline())
				{
					pool->Submit(
							async::ThreadPool::Lane::Background,
							[job = std::move(job)](
								const async::CancelToken& jobToken
							) mutable -> void
							{ RunLoad(std::move(job), jobToken); }
					)
						.Catch(
							[reject](std::exception_ptr error) -> void
							{ reject(std::move(error)); }
						);
					return;
				}

				RunLoad(std::move(job), async::CancelToken{});
			}
		);

		_inflight.emplace(key, promise);

		promise
			.Finally(
				[guard, key, pending = std::string(family)]() -> void
				{
					auto* self = guard->Owner;
					if (self == nullptr)
					{
						return;
					}

					self->_dropPending(pending);
					self->_inflight.erase(key);
				}
			)
			.Catch([](const std::exception_ptr&) -> void {});

		return promise;
	}

	auto FontRegistry::Pending(std::string_view family) const -> bool
	{
		return _pending.contains(Normalize(family));
	}

	auto FontRegistry::PendingFamilies() const -> std::vector<std::string>
	{
		std::vector<std::string> out;
		out.reserve(_pending.size());
		for (const auto& [Family, Count] : _pending)
		{
			out.push_back(Family);
		}

		std::sort(out.begin(), out.end());
		return out;
	}

	void FontRegistry::SetInvalidateHook(std::function<void()> hook)
	{
		mc_assertUiThread("FontRegistry::SetInvalidateHook");
		_hook = std::move(hook);
	}

	void FontRegistry::_addPending(std::string_view family)
	{
		_pending[Normalize(family)]++;
	}

	void FontRegistry::_dropPending(std::string_view family)
	{
		auto it = _pending.find(Normalize(family));
		if (it == _pending.end())
		{
			return;
		}

		if (--it->second == 0)
		{
			_pending.erase(it);
		}
	}

	void FontRegistry::_invalidate()
	{
		mc_assertUiThread("FontRegistry::_invalidate");

		_generation.fetch_add(1, std::memory_order_acq_rel);

		detail::TextShaper::PurgeCache();
		detail::TextLayoutBuilder::PurgeCache();

		if (_hook != nullptr)
		{
			_hook();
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
			else
			{
				e.PendingLoading = _pending.contains(e.Resolved);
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
		mc_assertUiThread("FontRegistry::SetAlias");
		_aliases[Normalize(alias)] = Normalize(family);
	}

	void FontRegistry::DumpStack(const FontStack& s) const
	{
#ifdef DEBUG
		for (const auto& e : s.Entries)
		{
			if (!e.Match)
			{
				mc_debug(
					"  {:<14} -> {}",
					e.Requested,
					e.PendingLoading ? "still loading" : "not registered"
				);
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

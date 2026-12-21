#pragma once
#include "core/async/CancelToken.h"
#include "core/async/Promise.h"
#include "text/FontTypes.h"
#include <atomic>
#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct hb_face_t;

namespace mocca::mtext
{
	class FontRegistry
	{
	public:
		using FontFaceIds = std::vector<FontFaceId>;

		static constexpr std::string_view DefaultFamilyName = "Inter-fallback";

		FontRegistry();
		~FontRegistry();

		struct FontEntry
		{
			FontFaceId Id;
			FontDescriptor Desc;
			FontSource Source;
		};

		void RegisterFile(
			const std::string& path,
			const FontDescriptorOverrides& overrides = {}
		);

		void RegisterMemory(
			std::span<const std::byte> data,
			bool copy = false,
			const FontDescriptorOverrides& overrides = {}
		);

		void RegisterMemory(
			const std::shared_ptr<const std::vector<std::byte>>& data,
			const FontDescriptorOverrides& overrides = {}
		);

		auto RegisterFileAsync(
			const std::string& path,
			const FontDescriptorOverrides& overrides = {}
		) -> Promise<FontFaceIds>;

		auto RegisterMemoryAsync(
			const std::shared_ptr<const std::vector<std::byte>>& data,
			const FontDescriptorOverrides& overrides = {}
		) -> Promise<FontFaceIds>;

		[[nodiscard]] auto Pending(std::string_view family) const -> bool;

		[[nodiscard]] auto PendingFamilies() const -> std::vector<std::string>;

		[[nodiscard]] auto Generation() const -> uint32_t
		{
			return _generation.load(std::memory_order_acquire);
		}

		[[nodiscard]] auto DefaultFace() const -> FontFaceId
		{
			return _defaultFace;
		}

		void SetInvalidateHook(std::function<void()> hook);

		void SetAlias(std::string_view alias, std::string_view family);

		auto MatchIn(
			std::span<const FontFaceId> ids,
			const FontRequest& q
		) const -> FontMatch;

		auto MatchStack(
			std::span<const std::string> families,
			const FontRequest& q
		) const -> FontStack;

		auto Match(std::string_view family, const FontRequest& q) const
			-> FontMatch;

		void DumpStack(const FontStack& s) const;

		[[nodiscard]] auto Face(FontFaceId id) -> hb_face_t*;

		[[nodiscard]] auto Entry(FontFaceId id) const -> const FontEntry&
		{
			return _entries[id];
		}

	private:
		struct Lifetime;
		struct ParsedFaces;
		struct FontLoadJob;

		static void PostReject(const FontLoadJob& job, std::string reason);
		static void PostError(const FontLoadJob& job, const std::exception_ptr& error);
		[[nodiscard]] static auto
		LoadFaces(FontLoadJob& job, const async::CancelToken& jobToken) -> bool;
		static void FinishLoad(const FontLoadJob& job);
		static void RunLoad(FontLoadJob job, const async::CancelToken& token);

		static auto Normalize(std::string_view s) -> std::string;

		static auto ExpectedFamily(
			const std::string& path,
			const FontDescriptorOverrides& overrides
		) -> std::string;

		static auto AsyncKey(
			const std::string& path,
			const FontDescriptorOverrides& overrides
		) -> std::string;

		void _registerSource(
			const FontSource& source,
			std::string_view fallbackFamily,
			std::string_view label,
			const FontDescriptorOverrides& overrides,
			std::shared_ptr<const std::vector<std::byte>> owner = {}
		);

		auto _registerLoaded(
			const FontSource& source,
			std::shared_ptr<const std::vector<std::byte>> owner,
			const std::shared_ptr<ParsedFaces>& faces,
			const FontDescriptorOverrides& overrides,
			std::string_view label
		) -> FontFaceIds;

		static auto ParseFaces(
			const FontSource& source,
			const FontDescriptorOverrides& overrides,
			std::string_view fallbackFamily
		) -> std::shared_ptr<ParsedFaces>;

		auto _submitAsync(
			const std::string& key,
			std::string_view label,
			std::string_view family,
			std::function<std::shared_ptr<
				const std::vector<std::byte>>(const async::CancelToken&)> fetch,
			const FontDescriptorOverrides& overrides
		) -> Promise<FontFaceIds>;

		void _addPending(std::string_view family);
		void _dropPending(std::string_view family);
		void _invalidate();

		struct LoadedFaces;

		std::vector<FontEntry> _entries;
		std::unordered_map<std::string, std::vector<FontFaceId>> _families;
		std::unordered_map<std::string, std::string> _aliases;
		std::unique_ptr<LoadedFaces> _loaded;

		std::vector<std::shared_ptr<const std::vector<std::byte>>> _buffers;
		std::unordered_map<std::string, uint32_t> _pending;
		std::unordered_map<std::string, Promise<FontFaceIds>> _inflight;
		std::function<void()> _hook;
		FontFaceId _defaultFace = SIZE_MAX;
		std::atomic<uint32_t> _generation{0};
		std::shared_ptr<Lifetime> _lifetime;
	};
}

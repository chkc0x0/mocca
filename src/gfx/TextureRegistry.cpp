#include "gfx/TextureRegistry.h"
#include "core/Logger.h"
#include "core/async/ThreadPool.h"
#include "gfx/ImageDecoder.h"
#include "gfx/ImageDecoderRegistry.h"
#include "utils/ScopedProfiler.h"
#include "utils/ThreadGuard.h"
#include <algorithm>
#include <fstream>

namespace mocca::gfx
{
	auto readFileBytes(const std::string& path)
		-> std::shared_ptr<const std::vector<std::byte>>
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

		auto bytes = std::make_shared<std::vector<std::byte>>(
			static_cast<std::size_t>(size)
		);
		file.seekg(0);
		file.read(reinterpret_cast<char*>(bytes->data()), size);
		if (!file)
		{
			return nullptr;
		}

		return bytes;
	}

	auto expectedSize(const TextureDesc& desc) -> std::size_t
	{
		return static_cast<std::size_t>(desc.Width) * desc.Height *
			   bytesPerPixel(desc.Format);
	}

	auto servesAny(
		const std::vector<mocca::Surface*>& served,
		const std::vector<mocca::Surface*>& consumers
	) -> bool
	{
		return std::ranges::any_of(
			served,
			[&consumers](mocca::Surface* s) -> auto
			{ return std::ranges::contains(consumers, s); }
		);
	}

	TextureRegistry::TextureRegistry() : _lifetime(std::make_shared<Lifetime>())
	{
		_lifetime->Owner = this;
	}

	TextureRegistry::~TextureRegistry()
	{
		_lifetime->Owner = nullptr;

		for (auto& s : _slots)
		{
			if (s.Alive)
			{
				s.Decode.Cancel();
			}
		}
	}

	auto TextureRegistry::_slot(TextureId id) -> Slot*
	{
		if (id.Id >= _slots.size())
		{
			return nullptr;
		}

		auto& s = _slots[id.Id];
		if (!s.Alive || s.Destroying || s.Gen != id.Gen)
		{
			return nullptr;
		}

		return &s;
	}

	auto TextureRegistry::_anySlot(TextureId id) -> Slot*
	{
		if (id.Id >= _slots.size())
		{
			return nullptr;
		}

		auto& s = _slots[id.Id];
		if (!s.Alive || s.Gen != id.Gen)
		{
			return nullptr;
		}

		return &s;
	}

	auto TextureRegistry::Create(
		const TextureDesc& desc,
		std::span<const std::byte> pixels,
		Source source
	) -> TextureId
	{
		return Create(desc, PixelBuffer::Copy(pixels), std::move(source));
	}

	auto TextureRegistry::Create(
		const TextureDesc& desc,
		PixelBuffer pixels,
		Source source
	) -> TextureId
	{
		mc_profileFunction();

		auto wanted = expectedSize(desc);
		if (!pixels.Empty() && pixels.Size() != wanted)
		{
			mc_error(
				ErrorCode::InvalidArgument,
				"texture {}x{} expects {} bytes, got {}",
				desc.Width,
				desc.Height,
				wanted,
				pixels.Size()
			);
			return {};
		}

		uint32_t index = 0;
		if (_free.empty())
		{
			index = static_cast<uint32_t>(_slots.size());
			_slots.emplace_back();
		}
		else
		{
			index = _free.back();
			_free.pop_back();
		}

		auto& s = _slots[index];
		s.Alive = true;
		s.Owned = true;
		s.Destroying = false;
		s.Src = std::move(source);
		s.HydrateFailedRev = 0;
		s.Decode = async::CancelToken{};
		s.Consumers.clear();
		s.Acked.clear();
		s.Data.Id = {.Id = index, .Gen = s.Gen};
		s.Data.Desc = desc;
		s.Data.Revision = 1;
		s.Data.State = pixels.Empty() ? TextureState::Pending
									  : TextureState::Ready;
		s.Data.Pixels = std::move(pixels);

		return s.Data.Id;
	}

	auto TextureRegistry::CreatePending(const TextureDesc& desc, uint32_t flags)
		-> PendingTexture
	{
		mc_assertUiThread("TextureRegistry::CreatePending");

		auto wanted = desc;
		wanted.Flags = flags;

		auto id = Create(wanted, PixelBuffer{}, Source{});
		if (auto* s = _slot(id); s != nullptr)
		{
			s->Data.Revision = 0;
			s->Data.State = TextureState::Pending;

			return PendingTexture{.Id = id, .Token = s->Decode};
		}

		return {};
	}

	auto TextureRegistry::ApplyChunk(TextureId id, ImageChunk chunk) -> bool
	{
		mc_assertUiThread("TextureRegistry::ApplyChunk");

		auto* s = _slot(id);
		if (s == nullptr)
		{
			return false;
		}

		if (chunk.Pixels.Empty())
		{
			s->Data.State = TextureState::Failed;
			s->HydrateFailedRev = s->Data.Revision;
			return false;
		}

		TextureDesc next = s->Data.Desc;
		next.Width = chunk.Width;
		next.Height = chunk.Height;
		next.Format = chunk.Format;

		if (chunk.Pixels.Size() != expectedSize(next))
		{
			mc_error(
				ErrorCode::InvalidArgument,
				"image chunk {}x{} expects {} bytes, got {}",
				chunk.Width,
				chunk.Height,
				expectedSize(next),
				chunk.Pixels.Size()
			);
			s->Data.State = TextureState::Failed;
			return false;
		}

		if (!chunk.Final && _awaitingUpload(*s))
		{
			_dropped.fetch_add(1, std::memory_order_relaxed);
			return true;
		}

		auto retired = std::move(s->Data.Pixels);

		s->Data.Desc = next;
		s->Data.Pixels = std::move(chunk.Pixels);
		s->Data.Revision++;
		s->Data.State = chunk.Final ? TextureState::Ready
									: TextureState::Loading;
		s->HydrateFailedRev = 0;

		Retire(std::move(retired));

		return true;
	}

	void TextureRegistry::Retire(PixelBuffer buffer)
	{
		if (buffer.Empty())
		{
			return;
		}

		auto* pool = async::defaultPool();
		if (pool == nullptr || pool->Inline())
		{
			return;
		}

		pool->Submit(
				async::ThreadPool::Lane::Background,
				[buffer = std::move(buffer)](const async::CancelToken&)
					-> void {}
		).Catch([](const std::exception_ptr&) -> void {});
	}

	auto TextureRegistry::_awaitingUpload(const Slot& s) const -> bool
	{
		if (s.Data.Revision == 0)
		{
			return false;
		}

		bool shared = (s.Data.Desc.Flags & TextureFlags::Shared) != 0;

		return std::ranges::any_of(
			_subs,
			[&](const auto& pair) -> auto
			{
				const auto& [Sub, Subscriber] = pair;

				if (!shared && !servesAny(Subscriber.Served, s.Consumers))
				{
					return false;
				}

				auto ack = s.Acked.find(Sub);
				return ack == s.Acked.end() || ack->second != s.Data.Revision;
			}
		);

		return false;
	}

	auto TextureRegistry::Update(
		TextureId id,
		std::span<const std::byte> pixels,
		std::optional<TextureDesc> desc
	) -> bool
	{
		auto* s = _slot(id);
		if (s == nullptr)
		{
			return false;
		}

		auto next = desc.value_or(s->Data.Desc);
		if (pixels.size() != expectedSize(next))
		{
			mc_error(
				ErrorCode::InvalidArgument,
				"texture {}x{} expects {} bytes, got {}",
				next.Width,
				next.Height,
				expectedSize(next),
				pixels.size()
			);
			return false;
		}

		s->Data.Desc = next;
		s->Data.Pixels = PixelBuffer::Copy(pixels);
		s->Data.Revision++;
		s->Data.State = TextureState::Ready;
		s->HydrateFailedRev = 0;

		return true;
	}

	void TextureRegistry::Destroy(TextureId id)
	{
		auto* s = _slot(id);
		if (s == nullptr)
		{
			return;
		}

		s->Owned = false;
		s->Decode.Cancel();
		CheckDestroy(*s);
	}

	void TextureRegistry::SetSource(TextureId id, Source source, void* user)
	{
		auto* s = _slot(id);
		if (s == nullptr)
		{
			return;
		}

		s->Src = std::move(source);
		s->HydrateFailedRev = 0;
		s->User = user;
	}

	auto TextureRegistry::Get(TextureId id) -> Texture*
	{
		auto* s = _slot(id);
		return s != nullptr ? &s->Data : nullptr;
	}

	auto TextureRegistry::Get(TextureId id) const -> const Texture*
	{
		if (id.Id >= _slots.size())
		{
			return nullptr;
		}

		const auto& s = _slots[id.Id];
		if (!s.Alive || s.Destroying || s.Gen != id.Gen)
		{
			return nullptr;
		}

		return &s.Data;
	}

	auto TextureRegistry::IsShared(TextureId id) const -> bool
	{
		if (id.Id >= _slots.size())
		{
			return false;
		}

		const auto& s = _slots[id.Id];
		if (!s.Alive || s.Destroying || s.Gen != id.Gen)
		{
			return false;
		}

		return (s.Data.Desc.Flags & TextureFlags::Shared) != 0;
	}

	void TextureRegistry::Acquire(TextureId id, Surface* consumer)
	{
		auto* s = _slot(id);
		if (s == nullptr || consumer == nullptr)
		{
			return;
		}

		if (!std::ranges::contains(s->Consumers, consumer))
		{
			s->Consumers.push_back(consumer);
			s->HydrateFailedRev = 0;
		}
	}

	void TextureRegistry::Release(TextureId id, Surface* consumer)
	{
		auto* s = _slot(id);
		if (s == nullptr)
		{
			return;
		}

		std::erase(s->Consumers, consumer);
		CheckDestroy(*s);
		_maybeDropCPU(*s);
	}

	void TextureRegistry::ReleaseConsumerSurface(Surface* surface)
	{
		for (auto& s : _slots)
		{
			if (!s.Alive || std::erase(s.Consumers, surface) == 0)
			{
				continue;
			}

			CheckDestroy(s);
			_maybeDropCPU(s);
		}
	}

	void TextureRegistry::SetRetainCPU(TextureId id, bool retain)
	{
		auto* s = _slot(id);
		if (s == nullptr)
		{
			return;
		}

		if (retain)
		{
			s->Data.Desc.Flags |= TextureFlags::RetainCPU;
			return;
		}

		s->Data.Desc.Flags &= ~TextureFlags::RetainCPU;
		_maybeDropCPU(*s);
	}

	void TextureRegistry::DropCPU(TextureId id)
	{
		auto* s = _slot(id);
		if (s == nullptr)
		{
			return;
		}

		s->Data.Pixels.Reset();
	}

	auto TextureRegistry::Subscribe(std::span<Surface* const> served)
		-> SubscriberId
	{
		auto id = _nextSub++;
		_subs[id].Served.assign(served.begin(), served.end());
		return id;
	}

	void TextureRegistry::Unsubscribe(SubscriberId sub)
	{
		_subs.erase(sub);

		for (auto& s : _slots)
		{
			if (!s.Alive)
			{
				continue;
			}

			s.Acked.erase(sub);
			_maybeDropCPU(s);
		}
	}

	void TextureRegistry::Acknowledge(
		SubscriberId sub,
		TextureId id,
		uint32_t revision
	)
	{
		auto* s = _anySlot(id);
		if (s == nullptr)
		{
			return;
		}

		s->Acked[sub] = revision;
		_maybeDropCPU(*s);
	}

	void TextureRegistry::AcknowledgeRemoved(SubscriberId sub, TextureId id)
	{
		auto* s = _anySlot(id);
		if (s == nullptr)
		{
			return;
		}

		s->Acked.erase(sub);
	}

	void TextureRegistry::CollectFor(
		Surface* surface,
		std::vector<const Texture*>& out
	)
	{
		for (auto& s : _slots)
		{
			if (!s.Alive || s.Destroying)
			{
				continue;
			}

			bool shared = (s.Data.Desc.Flags & TextureFlags::Shared) != 0;
			if (!shared && !std::ranges::contains(s.Consumers, surface))
			{
				continue;
			}

			if (_needsPixels(s, surface))
			{
				Hydrate(s);
			}

			out.push_back(&s.Data);
		}
	}

	void TextureRegistry::FlushReleases()
	{
		for (uint32_t i = 0; i < _slots.size(); i++)
		{
			auto& s = _slots[i];
			if (!s.Alive || !s.Destroying || !s.Acked.empty())
			{
				continue;
			}

			s.Alive = false;
			s.Owned = false;
			s.Destroying = false;
			s.Src = {};
			s.HydrateFailedRev = 0;
			s.Consumers.clear();
			s.Acked.clear();
			s.Data = {};
			s.Decode.Cancel();
			s.Decode = async::CancelToken{};
			s.Gen++;
			_free.push_back(i);
		}
	}

	void TextureRegistry::CheckDestroy(Slot& s)
	{
		if (s.Destroying || s.Owned)
		{
			return;
		}

		bool shared = (s.Data.Desc.Flags & TextureFlags::Shared) != 0;
		if (!shared && !s.Consumers.empty())
		{
			return;
		}

		s.Destroying = true;
	}

	void TextureRegistry::_maybeDropCPU(Slot& s)
	{
		if (!s.Alive || s.Destroying || s.Data.Pixels.Empty())
		{
			return;
		}

		if ((s.Data.Desc.Flags & TextureFlags::RetainCPU) != 0)
		{
			return;
		}

		bool shared = (s.Data.Desc.Flags & TextureFlags::Shared) != 0;
		bool relevant = false;

		for (auto& [Sub, subscriber] : _subs)
		{
			if (!shared && !servesAny(subscriber.Served, s.Consumers))
			{
				continue;
			}

			relevant = true;

			auto ack = s.Acked.find(Sub);
			if (ack == s.Acked.end() || ack->second != s.Data.Revision)
			{
				return;
			}
		}

		if (!relevant)
		{
			return;
		}

		s.Data.Pixels.Reset();
	}

	auto TextureRegistry::_needsPixels(const Slot& s, Surface* surface) const
		-> bool
	{
		if (!s.Data.Pixels.Empty() || s.Src == nullptr)
		{
			return false;
		}

		return std::ranges::any_of(
			_subs,
			[&](const auto& pair) -> auto
			{
				const auto& [Sub, Subscriber] = pair;

				if (!std::ranges::contains(Subscriber.Served, surface))
				{
					return false;
				}

				auto ack = s.Acked.find(Sub);
				return ack == s.Acked.end() || ack->second != s.Data.Revision;
			}
		);

		return false;
	}

	auto TextureRegistry::Hydrate(Slot& s) -> bool
	{
		if (s.Src == nullptr || s.HydrateFailedRev == s.Data.Revision)
		{
			return false;
		}

		auto wanted = expectedSize(s.Data.Desc);
		PixelBuffer pixels;

		if (!s.Src(s.Data.Desc, pixels, s.User) || pixels.Size() != wanted)
		{
			s.HydrateFailedRev = s.Data.Revision;
			mc_warning(
				"texture source failed to regenerate {}x{} rev {}",
				s.Data.Desc.Width,
				s.Data.Desc.Height,
				s.Data.Revision
			);
			return false;
		}

		s.Data.Pixels = std::move(pixels);
		s.Data.State = TextureState::Ready;
		return true;
	}

	auto TextureRegistry::Load(std::span<const std::byte> data, uint32_t flags)
		-> gfx::TextureId
	{
		gfx::DecodedImage image;
		if (!ImageDecoderRegistry::Decode(data, image))
		{
			return {};
		}

		gfx::TextureDesc desc{
			.Width = image.Width,
			.Height = image.Height,
			.Format = image.Format,
			.Flags = flags,
		};

		auto bytes = std::make_shared<const std::vector<std::byte>>(
			data.begin(),
			data.end()
		);
		auto encodedSize = bytes->size();
		auto source =
			[bytes](const gfx::TextureDesc& wanted, PixelBuffer& out, void*)
			-> bool
		{
			gfx::DecodedImage decoded;
			if (!ImageDecoderRegistry::Decode(*bytes, decoded))
			{
				return false;
			}
			if (decoded.Width != wanted.Width ||
				decoded.Height != wanted.Height)
			{
				return false;
			}
			out = std::move(decoded.Pixels);
			return true;
		};

		auto id = Create(desc, std::move(image.Pixels), std::move(source));
		mc_debug(
			"created texture {} (gen {}) from data ({} bytes)",
			id.Id,
			id.Gen,
			encodedSize
		);

		return id;
	}

	auto TextureRegistry::Load(const std::string& path, uint32_t flags)
		-> gfx::TextureId
	{
		gfx::DecodedImage image;
		if (!ImageDecoderRegistry::DecodeFile(path, image))
		{
			return {};
		}

		gfx::TextureDesc desc{
			.Width = image.Width,
			.Height = image.Height,
			.Format = image.Format,
			.Flags = flags,
		};

		auto source =
			[path](const gfx::TextureDesc& wanted, PixelBuffer& out, void*)
			-> bool
		{
			gfx::DecodedImage decoded;
			if (!ImageDecoderRegistry::DecodeFile(path, decoded))
			{
				return false;
			}
			if (decoded.Width != wanted.Width ||
				decoded.Height != wanted.Height)
			{
				return false;
			}
			out = std::move(decoded.Pixels);
			return true;
		};

		auto id = Create(desc, std::move(image.Pixels), std::move(source));
		mc_debug(
			"created texture {} (gen {}) from file {}",
			id.Id,
			id.Gen,
			path
		);

		return id;
	}

	auto TextureRegistry::LoadNamed(
		const std::string& key,
		const std::string& path,
		uint32_t flags
	) -> gfx::TextureId
	{
		if (auto it = _named.find(key); it != _named.end() &&
										it->second.Flags == flags &&
										_anySlot(it->second.Id) != nullptr)
		{
			return it->second.Id;
		}

		auto id = Load(path, flags);
		if (_anySlot(id) != nullptr)
		{
			_named[key] = Named{.Id = id, .Flags = flags};
		}

		return id;
	}

	auto TextureRegistry::LoadNamed(
		const std::string& key,
		std::span<const std::byte> data,
		uint32_t flags
	) -> gfx::TextureId
	{
		if (auto it = _named.find(key); it != _named.end() &&
										it->second.Flags == flags &&
										_anySlot(it->second.Id) != nullptr)
		{
			return it->second.Id;
		}

		auto id = Load(data, flags);
		if (_anySlot(id) != nullptr)
		{
			_named[key] = Named{.Id = id, .Flags = flags};
		}

		return id;
	}

	auto TextureRegistry::LoadAsync(
		const std::string& key,
		std::span<const std::byte> probePrefix,
		FetchBytes fetch,
		uint32_t flags
	) -> gfx::TextureId
	{
		mc_assertUiThread("TextureRegistry::LoadAsync");

		if (auto it = _named.find(key); it != _named.end() &&
										it->second.Flags == flags &&
										_anySlot(it->second.Id) != nullptr)
		{
			return it->second.Id;
		}

		ImageInfo info;
		auto known = !probePrefix.empty() &&
					 ImageDecoderRegistry::Probe(probePrefix, info);

		auto pending = CreatePending(
			TextureDesc{
				.Width = info.Width,
				.Height = info.Height,
				.Format = TextureFormat::RGBA8,
			},
			flags
		);
		if (_anySlot(pending.Id) == nullptr)
		{
			return {};
		}

		_named[key] = Named{.Id = pending.Id, .Flags = flags};

		auto again = std::make_shared<FetchBytes>(fetch);
		if (auto* slot = _slot(pending.Id); slot != nullptr)
		{
			slot->Src =
				[again](const TextureDesc& wanted, PixelBuffer& out, void*)
				-> bool
			{
				auto bytes = (*again)(async::CancelToken{});
				if (bytes == nullptr || bytes->empty())
				{
					return false;
				}

				DecodedImage image;
				if (!ImageDecoderRegistry::Decode(*bytes, image))
				{
					return false;
				}

				if (image.Width != wanted.Width ||
					image.Height != wanted.Height)
				{
					return false;
				}

				out = std::move(image.Pixels);
				return true;
			};
		}

		_startDecode(pending, std::move(fetch), key);

		if (!known)
		{
			mc_debug(
				"image {} has no usable header, its size lands with the first "
				"chunk",
				key
			);
		}

		return pending.Id;
	}

	auto TextureRegistry::LoadNamedAsync(
		const std::string& key,
		const std::string& path,
		uint32_t flags
	) -> gfx::TextureId
	{
		mc_assertUiThread("TextureRegistry::LoadNamedAsync");

		if (auto it = _named.find(key); it != _named.end() &&
										it->second.Flags == flags &&
										_anySlot(it->second.Id) != nullptr)
		{
			return it->second.Id;
		}

		auto prefix = ImageDecoderRegistry::ReadFilePrefix(path);

		return LoadAsync(
			key,
			prefix,
			[path](const async::CancelToken&)
				-> std::shared_ptr<const std::vector<std::byte>>
			{ return readFileBytes(path); },
			flags
		);
	}

	auto TextureRegistry::LoadNamedAsync(
		const std::string& key,
		std::span<const std::byte> data,
		uint32_t flags
	) -> gfx::TextureId
	{
		mc_assertUiThread("TextureRegistry::LoadNamedAsync");

		auto bytes = std::make_shared<const std::vector<std::byte>>(
			data.begin(),
			data.end()
		);

		return LoadAsync(
			key,
			data,
			[bytes](const async::CancelToken&)
				-> std::shared_ptr<const std::vector<std::byte>>
			{ return bytes; },
			flags
		);
	}

	void TextureRegistry::_startDecode(
		const PendingTexture& pending,
		FetchBytes source,
		std::string label
	)
	{
		auto id = pending.Id;
		auto token = pending.Token;
		std::weak_ptr<Lifetime> guard = _lifetime;

		auto body = [token, source = std::move(source), guard, id](
						const async::CancelToken& job
					) -> void
		{
			auto dead = [token, job]() -> bool
			{ return job.Cancelled() || token.Cancelled(); };

			auto fail = [guard, id]() -> void
			{
				async::postToMain(
					[guard, id]() -> void
					{
						auto keep = guard.lock();
						if (keep == nullptr || keep->Owner == nullptr)
						{
							return;
						}

						keep->Owner->ApplyChunk(id, ImageChunk{.Final = true});
					}
				);
			};

			if (dead())
			{
				return;
			}

			auto bytes = source(job);
			if (bytes == nullptr || bytes->empty())
			{
				fail();
				return;
			}

			auto last = std::make_shared<ImageChunk>();
			auto sawFinal = std::make_shared<bool>(false);

			auto sink =
				[guard, id, dead, last, sawFinal](ImageChunk&& chunk) -> bool
			{
				if (dead())
				{
					return false;
				}

				if (chunk.Final)
				{
					*sawFinal = true;
				}
				else
				{
					*last = chunk;
				}

				async::postToMain(
					[guard, id, chunk = std::move(chunk)]() mutable -> void
					{
						auto keep = guard.lock();
						if (keep == nullptr || keep->Owner == nullptr)
						{
							return;
						}

						keep->Owner->ApplyChunk(id, std::move(chunk));
					}
				);

				return true;
			};

			if (!ImageDecoderRegistry::DecodeProgressive(*bytes, sink) ||
				!*sawFinal)
			{
				if (!last->Pixels.Empty())
				{
					last->Final = true;
					last->Quality = 0;
					sink(std::move(*last));
				}
				else
				{
					fail();
				}
			}
		};

		std::string name = std::move(label);

		auto reject = [name](const std::exception_ptr&) -> void
		{ mc_warning("image decode failed: {}", name); };

		auto* pool = async::defaultPool();
		if (pool != nullptr && !pool->Inline())
		{
			pool->Submit(async::ThreadPool::Lane::Background, body)
				.Catch(reject);
			return;
		}

		body(token);
	}
}

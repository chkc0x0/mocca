#pragma once
#include "gfx/DrawCommands.h"
#include "gfx/Texture.h"
#include "utils/Math.h"
#include <memory>
#include <span>
#include <vector>

namespace mocca::gfx
{
	class RenderTarget;

	struct FramePacket
	{
	public:
		FramePacket() = default;

		FramePacket(
			RenderTarget& target,
			std::span<const cmds::DrawCommand> commands,
			std::span<const Texture* const> textures,
			Vector2 viewport,
			Vector2 scale
		)
			: Target(&target), Commands(commands), Textures(textures),
			  ViewportSize(viewport), Scale(scale)
		{
		}

		RenderTarget* Target = nullptr;
		std::uint64_t Generation = 0;
		std::span<const cmds::DrawCommand> Commands;
		std::span<const Texture* const> Textures;
		Vector2 ViewportSize{};
		Vector2 Scale{.X = 1.0F, .Y = 1.0F};

		[[nodiscard]] auto Detached() const -> bool
		{
			return _owned != nullptr;
		}

		auto Detach() -> void;

	private:
		struct Owned
		{
			std::vector<cmds::DrawCommand> Commands;
			std::vector<Texture> Textures;
			std::vector<const Texture*> Refs;
		};

		std::unique_ptr<Owned> _owned;
	};

	inline auto FramePacket::Detach() -> void
	{
		if (Detached())
		{
			return;
		}

		_owned = std::make_unique<Owned>();

		_owned->Commands.assign(Commands.begin(), Commands.end());
		Commands = _owned->Commands;

		_owned->Textures.reserve(Textures.size());
		for (const auto* tex : Textures)
		{
			if (tex != nullptr)
			{
				_owned->Textures.push_back(*tex);
			}
		}

		_owned->Refs.reserve(_owned->Textures.size());
		for (const auto& tex : _owned->Textures)
		{
			_owned->Refs.push_back(&tex);
		}
		Textures = _owned->Refs;
	}
}

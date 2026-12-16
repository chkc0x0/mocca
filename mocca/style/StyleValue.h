#pragma once
#include "Length.h"
#include "style/BackgroundImageTypes.h"
#include "style/FontStyleTypes.h"
#include "style/TransitionType.h"
#include "utils/Math.h"
#include <cstdint>
#include <span>
#include <string_view>
#include <variant>

namespace mocca::styles
{
	namespace
	{
		inline constexpr uint8_t Auto = 0;
		inline constexpr uint8_t MaxContent = 1;
		inline constexpr uint8_t FitContent = 2;
		inline constexpr uint8_t Stretch = 3;
		inline constexpr uint8_t Normal = 4;
		inline constexpr uint8_t CurrentColor = 5;
	}

	template <typename T> using EnumValue = std::variant<T, uint8_t>;

	using SizingValue = EnumValue<Length>;
	using LineHeightType = std::variant<Length, float, uint8_t>;

	namespace detail
	{
		auto internTransition(const TransitionList& list) -> uint32_t;
		auto resolveTransition(uint32_t ref) -> const TransitionList&;

		auto internFontFamily(const FontFamilyType& family) -> uint32_t;
		auto resolveFontFamily(uint32_t ref) -> const FontFamilyType&;

		auto internFontVariations(const FontVariationsType& variations)
			-> uint32_t;
		auto resolveFontVariations(uint32_t ref) -> const FontVariationsType&;

		auto internFontFeatures(const FontFeaturesType& features) -> uint32_t;
		auto resolveFontFeatures(uint32_t ref) -> const FontFeaturesType&;

		auto internBackgroundImage(const BackgroundImageType& image)
			-> uint32_t;
		auto resolveBackgroundImage(uint32_t ref) -> const BackgroundImageType&;

		auto internVector2Length(const Vector2Length& value) -> uint32_t;
		auto resolveVector2Length(uint32_t ref) -> const Vector2Length&;

		auto loadImageFile(std::string_view path, uint32_t flags)
			-> gfx::TextureId;
		auto loadImageMemory(
			std::string_view name,
			std::span<const std::byte> data,
			uint32_t flags
		) -> gfx::TextureId;
	}
}

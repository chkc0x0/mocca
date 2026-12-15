#include "sdl3/SDL3PlatformInterface.h"
#include "core/Application.h"
#include "core/Element.h"
#include "skia/SkiaRenderDevice.h"
#include <cstdlib>
#include <iostream>
#include "style/StyleBuilder.h"
#include "style/StyleHelpers.h"
#include "utils/StartupTrace.h"
#include "widgets/Button.h"
#include "widgets/Headings.h"
#include "widgets/ScrollArea.h"
#include "widgets/Separator.h"
#include "widgets/Switch.h"

using namespace mocca::widgets;
using namespace mocca;

namespace sandbox::detail
{
	auto jetBrainsMonoFont() -> std::span<const std::byte>;
}

auto buttonShowcase() -> Element
{
	using namespace mocca::styles;

	std::vector<widgets::ButtonProps> buttons = {
		{.Variant = widgets::ButtonVariant::Default},
		{.Variant = widgets::ButtonVariant::Secondary},
		{.Variant = widgets::ButtonVariant::Outline},
		{.Variant = widgets::ButtonVariant::Ghost},
		{.Variant = widgets::ButtonVariant::Destructive},
	};

	auto press = [](auto& ev) -> auto {};

	std::vector<Element> childrenNormal;
	std::vector<Element> disabledChildren;

	childrenNormal.reserve(buttons.size());

	for (auto& btn : buttons)
	{
		childrenNormal.push_back(Button({
			.Variant = btn.Variant,
			.OnPress = press,
			.Children = {
				text("Click me!"),
			},
		}));
	}

	disabledChildren.reserve(buttons.size());
	for (auto& btn : buttons)
	{
		disabledChildren.push_back(Button({
			.Variant = btn.Variant,
			.Disabled = true,
			.OnPress = press,
			.Children = {
				text("Click me!"),
			},
		}));
	}

	return box({
		.Style =
			{
				GapVertical(px(16)),
				FlexDirection(FlexDirections::Column),
			},
		.Children = {
			box({
				.Style =
					{
						FlexDirection(FlexDirections::Row),
						GapHorizontal(px(16)),
					},
				.Children = childrenNormal,
			}),
			box({
				.Style =
					{
						FlexDirection(FlexDirections::Row),
						GapHorizontal(px(16)),
					},
				.Children = disabledChildren,
			}),
		},
	});
}

auto Sandbox() -> Element
{
	using namespace mocca::styles;

	return box({
		.Style =
			{
				BackgroundColor(Color(0x191919)),
				Padding(px(16)),
				GapVertical(px(16)),
				FlexDirection(FlexDirections::Column),
			},
		.Children = {
			buttonShowcase(),
			widgets::Switch(),
			widgets::Separator(),
			sandbox::h1("Hello"),
			sandbox::h2("Hello"),
			sandbox::h3("Hello"),
			widgets::ScrollArea({
				.Style =
					{
						Height(px(320)),
						BackgroundColor(Color(0x1e1e1e)),
						BorderRadius(px(8)),
					},
				.Type = ScrollAreaType::Auto,
				.Children = {
					ScrollArea.Viewport({
						.Style = {Padding(px(12))},
						.Children =
							{
								ScrollArea.Content({
									.Children = mapElements(
										100,
										[](auto& i) -> auto
										{ return sandbox::h3("hello"); }
									),
								}),
							},
					}),
					ScrollArea.Scrollbar({
						.Children = {
							ScrollArea.Thumb(),
						},
					}),
				},
			}),
		},
	});
}

void logCallback(const LogMessage& message, void* user)
{
	std::cout << message.Message << "\n";
}

auto main(int argc, const char** argv) -> int
{
	mocca::detail::StartupTrace::Mark("main.enter");

	auto app = Application("com.mocca.sandbox");

	mocca::backends::SkiaDeviceDesc gfxDesc{};
	if (std::getenv("MC_RASTER") != nullptr)
	{
		gfxDesc.Surface = mocca::backends::SkiaSurfaceKind::Raster;
	}
	app.SetRenderDevice(mocca::backends::createSkiaRenderDevice(gfxDesc));
	app.SetPlatformInterface(mocca::backends::createSDL3PlatformInterface());

	mocca::Logger::SetLogCallback(logCallback);

	app.RegisterSurface({
		.Width = 1024,
		.Height = 720,
		.Title = "Sandbox",
		.Flags = SurfaceFlags::External | SurfaceFlags::NoResize,
		.Root = Sandbox,
	});

	app.Fonts().RegisterMemory(
		sandbox::detail::jetBrainsMonoFont(),
		false,
		{
			.Family = "JetBrains Mono",
			.Weight = Range<float>{100, 900},
		}
	);

	app.Fonts().SetAlias("monospace", "JetBrains Mono");

	while (app.IsRunning())
	{
		app.Tick();
		app.Render();
	}

	return 0;
}

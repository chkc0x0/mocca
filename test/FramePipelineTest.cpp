#include "TestSupport.h"
#include "core/FramePipeline.h"
#include "gfx/RenderTarget.h"
#include <vector>

namespace mtest
{
	struct FakeRenderer;

	struct FakeDevice : mocca::gfx::RenderDevice
	{
		explicit FakeDevice(bool renderThread = false)
			: Features(
				  renderThread
					  ? mocca::gfx::bits(mocca::gfx::Feature::RenderThread)
					  : 0
			  )
		{
		}

		[[nodiscard]] auto Requirements() const
			-> mocca::gfx::GraphicsRequirements override
		{
			return {};
		}

		[[nodiscard]] auto Capabilities() const
			-> mocca::gfx::Capabilities override
		{
			return {.Features = Features};
		}

		auto CreateRenderer(mocca::gfx::RenderTarget& target)
			-> std::unique_ptr<mocca::gfx::Renderer> override;

		std::uint64_t Features = 0;
		int Created = 0;
		int Destroyed = 0;
		FakeRenderer* Last = nullptr;
	};

	struct FakeRenderer : mocca::gfx::Renderer
	{
		explicit FakeRenderer(FakeDevice& owner) : Owner(&owner)
		{
		}

		~FakeRenderer() override
		{
			++Owner->Destroyed;
		}

		[[nodiscard]] auto Capabilities() const
			-> const mocca::gfx::Capabilities& override
		{
			static const mocca::gfx::Capabilities Caps{
				.Features = ~0ULL,
				.MaxTextureSize = 4096,
				.MaxPathPoints = 0,
				.TextureFormats = ~0U,
			};
			return Caps;
		}

		void Render(const mocca::gfx::FramePacket& frame) override
		{
			++Calls;
			CommandCount = frame.Commands.size();
			TextureCount = frame.Textures.size();
			Viewport = frame.ViewportSize;
			Scale = frame.Scale;
		}

		FakeDevice* Owner;
		int Calls = 0;
		std::size_t CommandCount = 0;
		std::size_t TextureCount = 0;
		mocca::Vector2 Viewport{};
		mocca::Vector2 Scale{};
	};

	auto FakeDevice::CreateRenderer(mocca::gfx::RenderTarget&)
		-> std::unique_ptr<mocca::gfx::Renderer>
	{
		++Created;
		auto renderer = std::make_unique<FakeRenderer>(*this);
		Last = renderer.get();
		return renderer;
	}

	struct FakePlatformSurface : mocca::PlatformSurface
	{
		explicit FakePlatformSurface(const mocca::SurfaceDesc& desc)
			: SizePx{
				  .X = static_cast<int>(desc.Width),
				  .Y = static_cast<int>(desc.Height),
			  }
		{
		}

		void CollectEvents(mocca::InputBatch& /**/) override
		{
		}

		auto ShouldClose() -> bool override
		{
			return false;
		}

		auto Size() -> mocca::IVec2 override
		{
			return SizePx;
		}

		auto FramebufferSize() -> mocca::IVec2 override
		{
			return SizePx;
		}

		auto Scale() -> mocca::Vector2 override
		{
			return ScaleFactor;
		}

		void BeginFrame() override
		{
			++BeginFrames;
		}

		void EndFrame() override
		{
			++EndFrames;
		}

		auto GfxHandle() -> mocca::gfx::GraphicsHandle override
		{
			return {};
		}

		mocca::IVec2 SizePx{};
		mocca::Vector2 ScaleFactor{.X = 1.0F, .Y = 1.0F};
		int BeginFrames = 0;
		int EndFrames = 0;
	};

	struct FakePlatform : mocca::platform::PlatformInterface
	{
		auto CreateSurface(
			const mocca::SurfaceDesc& desc,
			const mocca::gfx::GraphicsRequirements& /**/
		) -> std::unique_ptr<mocca::PlatformSurface> override
		{
			auto surface = std::make_unique<FakePlatformSurface>(desc);
			Last = surface.get();
			return surface;
		}

		void PumpEvents() override
		{
		}

		void WaitEvents(std::uint32_t /**/) override
		{
		}

		void Wake() override
		{
		}

		FakePlatformSurface* Last = nullptr;
	};

	struct WindowRig
	{
		mocca::gfx::TextureRegistry Textures;
		mocca::Surface Window{{.Width = 64, .Height = 32, .Title = "rig"}};
		FakePlatformSurface Platform{
			{.Width = 64, .Height = 32, .Title = "rig"}
		};
		mocca::gfx::RenderTarget Target{Window, Platform, Textures};
	};

	struct Parts
	{
		std::vector<mocca::gfx::cmds::DrawCommand> Commands;
		std::vector<mocca::gfx::Texture> Textures;
		std::vector<const mocca::gfx::Texture*> Refs;

		auto Packet(mocca::gfx::RenderTarget& target) -> mocca::gfx::FramePacket
		{
			Refs.clear();
			for (auto& tex : Textures)
			{
				Refs.push_back(&tex);
			}

			return {
				target,
				Commands,
				Refs,
				{.X = 64, .Y = 32},
				{.X = 1, .Y = 1},
			};
		}
	};

	inline auto rect(float w = 10, float h = 10)
		-> mocca::gfx::cmds::DrawCommand
	{
		return mocca::gfx::cmds::DrawRectCmd{
			.Rect = {.X = 0, .Y = 0, .Width = w, .Height = h},
			.Paint = mocca::gfx::Paint::Fill(mocca::colors::Red),
		};
	}

	inline auto texture(std::uint32_t revision) -> mocca::gfx::Texture
	{
		mocca::gfx::Texture tex;
		tex.Id = {.Id = 1, .Gen = 1};
		tex.Desc = {.Width = 4, .Height = 4};
		tex.Revision = revision;
		return tex;
	}

	struct PipelineProbe
	{
		int Calls = 0;
		bool Detached = false;
		std::uint64_t Generation = 0;
		std::size_t CommandCount = 0;
		std::size_t TextureCount = 0;
		std::uint32_t TextureRevision = 0;
		float FirstRectWidth = 0;

		void operator()(mocca::gfx::FramePacket& packet)
		{
			++Calls;
			Detached = packet.Detached();
			Generation = packet.Generation;
			CommandCount = packet.Commands.size();
			TextureCount = packet.Textures.size();
			TextureRevision = packet.Textures.empty()
								  ? 0
								  : packet.Textures.front()->Revision;

			if (!packet.Commands.empty())
			{
				if (const auto* r = std::get_if<mocca::gfx::cmds::DrawRectCmd>(
						&packet.Commands.front()
					))
				{
					FirstRectWidth = r->Rect.Width;
				}
			}
		}
	};

	class PipelineTest : public ::testing::Test
	{
	public:
		auto Probe() -> mocca::FramePipeline&
		{
			return _pipeline;
		}

		auto Seen() -> PipelineProbe&
		{
			return _seen;
		}

		auto Target() -> mocca::gfx::RenderTarget&
		{
			return _rig.Target;
		}

	private:
		WindowRig _rig;
		PipelineProbe _seen;
		mocca::FramePipeline _pipeline{
			[this](mocca::gfx::FramePacket& p) -> void { _seen(p); }
		};
	};

	TEST_F(PipelineTest, InlineConsumesInsideSubmit)
	{
		Parts parts;
		parts.Commands.push_back(rect());

		auto packet = parts.Packet(Target());
		const auto* borrowed = packet.Commands.data();

		Probe().Submit(std::move(packet));

		EXPECT_EQ(Seen().Calls, 1);
		EXPECT_FALSE(Seen().Detached);
		EXPECT_EQ(Seen().CommandCount, 1U);
		EXPECT_EQ(Probe().Submitted(), 1U);
		EXPECT_EQ(Probe().Consumed(), 1U);
		EXPECT_EQ(Probe().Dropped(), 0U);
		EXPECT_EQ(borrowed, parts.Commands.data());
	}

	TEST_F(PipelineTest, OffThreadKeepsSlotAndDropsStale)
	{
		Probe().SetInline(false);

		Parts parts;
		parts.Commands.push_back(rect());

		Probe().Submit(parts.Packet(Target()));
		Probe().Submit(parts.Packet(Target()));

		EXPECT_EQ(Seen().Calls, 0);
		EXPECT_EQ(Probe().Dropped(), 1U);
		EXPECT_EQ(Probe().Consumed(), 0U);

		EXPECT_TRUE(Probe().ConsumePending());
		EXPECT_FALSE(Probe().ConsumePending());

		EXPECT_EQ(Seen().Calls, 1);
		EXPECT_EQ(Seen().Generation, 2U);
		EXPECT_EQ(Probe().Consumed(), 1U);
	}

	TEST_F(PipelineTest, OffThreadSnapshotsFrame)
	{
		Probe().SetInline(false);

		Parts parts;
		parts.Commands.push_back(rect(10));
		parts.Textures.push_back(texture(1));

		Probe().Submit(parts.Packet(Target()));

		parts.Commands.clear();
		parts.Commands.push_back(rect(99));
		parts.Textures.front().Revision = 7;

		ASSERT_TRUE(Probe().ConsumePending());

		EXPECT_TRUE(Seen().Detached);
		EXPECT_EQ(Seen().CommandCount, 1U);
		EXPECT_FLOAT_EQ(Seen().FirstRectWidth, 10.0F);
		EXPECT_EQ(Seen().TextureCount, 1U);
		EXPECT_EQ(Seen().TextureRevision, 1U);
	}

	TEST(FramePacketTest, DetachedSpansSurviveMoves)
	{
		WindowRig rig;
		Parts parts;
		parts.Commands.push_back(rect(10));
		parts.Textures.push_back(texture(3));

		auto packet = parts.Packet(rig.Target);
		packet.Detach();
		parts.Commands.clear();
		parts.Textures.clear();

		auto moved = std::move(packet);

		EXPECT_TRUE(moved.Detached());
		EXPECT_EQ(moved.Commands.size(), 1U);
		EXPECT_EQ(moved.Textures.size(), 1U);
		EXPECT_EQ(moved.Textures.front()->Revision, 3U);
	}

	TEST_F(PipelineTest, ConsumerCannotReenter)
	{
		bool reentered = true;
		mocca::FramePipeline pipeline{
			[&](mocca::gfx::FramePacket&) -> void
			{ reentered = pipeline.ConsumePending(); }
		};

		Parts parts;
		parts.Commands.push_back(rect());
		pipeline.Submit(parts.Packet(Target()));

		EXPECT_FALSE(reentered);
	}

	TEST_F(PipelineTest, FlushDrainsTheSlot)
	{
		Probe().SetInline(true);

		Parts parts;
		parts.Commands.push_back(rect());
		Probe().Submit(parts.Packet(Target()));

		int calls = Seen().Calls;
		Probe().Flush();

		EXPECT_EQ(Seen().Calls, calls);
		EXPECT_EQ(Probe().Consumed(), Probe().Submitted());
	}

	class FramePipelineTest : public SurfaceTest
	{
	public:
		explicit FramePipelineTest() : SurfaceTest("mocca.test.framepipeline")
		{
		}

		void SetUp() override
		{
			SurfaceTest::SetUp();
			App().SetPlatformInterface(std::make_unique<FakePlatform>());
			_platform = static_cast<FakePlatform*>(App().Platform());
			InstallDevice();
		}

		void InstallDevice(bool renderThread = false)
		{
			App().SetRenderDevice(std::make_unique<FakeDevice>(renderThread));
			_device = static_cast<FakeDevice*>(App().GetRenderDevice());
		}

		auto AddWindow(mocca::Color colour = mocca::colors::Red)
			-> mocca::Surface*
		{
			return AddSurface(
				{
					.Width = 200,
					.Height = 100,
					.Title = "window",
					.Flags = mocca::SurfaceFlags::External,
				},
				[colour]() -> mocca::Element { return box(200, 100, colour); }
			);
		}

		[[nodiscard]] auto Device() const -> FakeDevice*
		{
			return _device;
		}

		[[nodiscard]] auto Platform() const -> FakePlatform*
		{
			return _platform;
		}

	private:
		FakeDevice* _device = nullptr;
		FakePlatform* _platform = nullptr;
	};

	TEST_F(FramePipelineTest, WindowDrawsThroughPacketPath)
	{
		auto* surface = AddWindow();
		ASSERT_NE(surface, nullptr);
		ASSERT_NE(Platform()->Last, nullptr);

		Tick();

		ASSERT_EQ(Device()->Created, 1);
		ASSERT_NE(Device()->Last, nullptr);
		EXPECT_EQ(Device()->Last->Calls, 1);
		EXPECT_GT(Device()->Last->CommandCount, 0U);
		EXPECT_FLOAT_EQ(Device()->Last->Viewport.X, 200.0F);
		EXPECT_FLOAT_EQ(Device()->Last->Viewport.Y, 100.0F);
		EXPECT_EQ(Platform()->Last->BeginFrames, 1);
		EXPECT_EQ(Platform()->Last->EndFrames, 1);

		Tick(3);
		EXPECT_EQ(Device()->Created, 1);
		EXPECT_EQ(Device()->Last->Calls, 4);
	}

	TEST_F(FramePipelineTest, ViewportFollowsWindow)
	{
		AddWindow();
		Tick();

		Platform()->Last->SizePx = {.X = 320, .Y = 240};
		Platform()->Last->ScaleFactor = {.X = 2, .Y = 2};
		Tick();

		EXPECT_FLOAT_EQ(Device()->Last->Viewport.X, 320.0F);
		EXPECT_FLOAT_EQ(Device()->Last->Viewport.Y, 240.0F);
		EXPECT_FLOAT_EQ(Device()->Last->Scale.X, 2.0F);
	}

	TEST_F(FramePipelineTest, InlineWindowNeverQueues)
	{
		AddWindow();
		Tick(5);

		const auto& pipeline = App().Pipeline();
		EXPECT_EQ(pipeline.Submitted(), 5U);
		EXPECT_EQ(pipeline.Consumed(), 5U);
		EXPECT_EQ(pipeline.Dropped(), 0U);
	}

	TEST_F(FramePipelineTest, DeviceClaimingRenderThreadStillDrawsInline)
	{
		InstallDevice(true);

		AddWindow();
		Tick();

		EXPECT_EQ(Device()->Last->Calls, 1);
		EXPECT_TRUE(Saw("render thread")) << LogDump();
	}

	TEST_F(FramePipelineTest, ClosingWindowReleasesRenderer)
	{
		auto* surface = AddWindow();
		Tick();
		ASSERT_EQ(Device()->Created, 1);

		surface->ForceDestroy();
		Tick();

		EXPECT_EQ(Device()->Destroyed, 1);
	}
}

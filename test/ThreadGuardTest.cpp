#include "TestSupport.h"
#include "utils/ThreadGuard.h"
#include <thread>

namespace mtest
{
	using ThreadGuardTest = SurfaceTest;

	struct NonFatalGuard
	{
		NonFatalGuard()
		{
			mocca::detail::ThreadGuard::SetFatal(false);
			mocca::detail::ThreadGuard::ResetViolations();
		}

		~NonFatalGuard()
		{
			mocca::detail::ThreadGuard::SetFatal(true);
		}
	};

	TEST_F(ThreadGuardTest, UiThreadOwnsTheFrame)
	{
		auto* surface = AddSurface(
			{.Width = 200, .Height = 200, .Title = "guard"},
			[]() -> mocca::Element { return box(100, 100); }
		);
		ASSERT_NE(surface, nullptr);

		EXPECT_TRUE(App().IsMainThread());
		EXPECT_TRUE(mocca::detail::ThreadGuard::Bound());

		auto before = mocca::detail::ThreadGuard::Violations();
		surface->MarkDirty();
		Step();
		EXPECT_EQ(mocca::detail::ThreadGuard::Violations(), before);
	}

	TEST_F(ThreadGuardTest, OffThreadWorkerIsNotTheUiThread)
	{
		bool onWorker = true;
		bool appSaysMain = true;

		std::thread worker(
			[&]() -> void
			{
				onWorker = mocca::detail::ThreadGuard::IsUiThread();
				appSaysMain = mocca::Application::IsMainThread();
			}
		);
		worker.join();

		EXPECT_FALSE(onWorker);
		EXPECT_FALSE(appSaysMain);
	}

	TEST_F(ThreadGuardTest, OffThreadTreeWriteIsCaught)
	{
#ifdef DEBUG
		auto* surface = AddSurface(
			{.Width = 200, .Height = 200, .Title = "guard"},
			[]() -> mocca::Element { return box(100, 100); }
		);
		ASSERT_NE(surface, nullptr);
		Step();

		{
			NonFatalGuard nonFatal;
			std::thread worker([surface]() -> void { surface->MarkDirty(); });
			worker.join();

			EXPECT_EQ(mocca::detail::ThreadGuard::Violations(), 1U);
		}

		EXPECT_TRUE(Saw("MarkDirty"));
		EXPECT_TRUE(mocca::detail::ThreadGuard::Fatal());
#else
		GTEST_SKIP() << "thread guard is debug only";
#endif
	}

	TEST_F(ThreadGuardTest, OffThreadFrameIsCaught)
	{
#ifdef DEBUG
		auto* surface = AddSurface(
			{.Width = 200, .Height = 200, .Title = "guard"},
			[]() -> mocca::Element { return box(100, 100); }
		);
		ASSERT_NE(surface, nullptr);
		Step();

		{
			NonFatalGuard nonFatal;
			std::thread worker([&]() -> void { App().Tick(0.016); });
			worker.join();

			EXPECT_GE(mocca::detail::ThreadGuard::Violations(), 1U);
		}

		EXPECT_TRUE(Saw("Application::Tick"));
#else
		GTEST_SKIP() << "thread guard is debug only";
#endif
	}
}

#include "core/executor.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <vector>

using namespace destillator;
using namespace std::chrono_literals;

TEST(ManualExecutor, RunsTimersInOrder) {
    ManualExecutor ex;
    std::vector<int> order;
    ex.schedule(2s, [&] { order.push_back(2); });
    ex.schedule(1s, [&] { order.push_back(1); });
    ex.post([&] { order.push_back(0); });
    ex.advance(3s);
    EXPECT_EQ(order, (std::vector<int>{0, 1, 2}));
}

TEST(ManualExecutor, RepeatsAndCancels) {
    ManualExecutor ex;
    int count = 0;
    const auto id = ex.scheduleEvery(1s, [&] { ++count; });
    ex.advance(3s);
    EXPECT_EQ(count, 3);
    ex.cancel(id);
    ex.advance(3s);
    EXPECT_EQ(count, 3);
}

TEST(ThreadExecutor, SubmitReturnsResult) {
    ThreadExecutor ex;
    EXPECT_EQ(submit(ex, [] { return 42; }).get(), 42);
}

TEST(ThreadExecutor, StopDrainsPostedTasks) {
    std::atomic<int> count{0};
    {
        ThreadExecutor ex;
        for (int i = 0; i < 100; ++i) {
            ex.post([&] { ++count; });
        }
    }
    EXPECT_EQ(count.load(), 100);
}

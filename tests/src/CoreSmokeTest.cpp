#include <cstddef>
#include <memory>

#include <gtest/gtest.h>

#include "vtrace/core/CoreSmoke.hpp"

namespace vtrace
{
namespace
{

TEST(CoreSmokeTest, BasicSmokePasses)
{
    InitLogging();
    EXPECT_EQ(RunCoreSmoke(41), 42);
}

TEST(CoreSmokeTest, DISABLED_AsanHeapOverflowSmoke)
{
    std::unique_ptr<int[]> heapBuffer(new int[4]());
    volatile std::size_t outOfBoundsIndex = 4;
    heapBuffer[outOfBoundsIndex] = 42;
    EXPECT_EQ(heapBuffer[outOfBoundsIndex], 42);
}

}  // namespace
}  // namespace vtrace

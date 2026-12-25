// Counts heap allocations, to check that evaluating a filter allocates nothing per record.
// Replacing the global operator new applies to the whole test program; it only counts.
#include <dataflow/expr/compiled_expression.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <new>
#include <utility>
#include <vector>

namespace
{
std::atomic<std::size_t> allocation_count{0};
} // namespace

void* operator new(std::size_t size)
{
    allocation_count.fetch_add(1, std::memory_order_relaxed);
    if (void* memory = std::malloc(size == 0 ? 1 : size))
    {
        return memory;
    }
    throw std::bad_alloc();
}

void operator delete(void* memory) noexcept
{
    std::free(memory);
}

void operator delete(void* memory, std::size_t /*size*/) noexcept
{
    std::free(memory);
}

namespace dataflow::expr
{
namespace
{

TEST(Allocation, MatchingARecordAllocatesNothing)
{
    const Schema schema = Schema::from_names({"status", "latency_ms", "message"});
    const auto filter = std::move(CompiledExpression::compile_condition(
                                      "status == 'error' && latency_ms > 200 && message contains 'a timeout that is "
                                      "longer than any small-string buffer' || latency_ms / 2 >= 1.5e3",
                                      schema))
                            .value();
    const std::vector<Value> record = {
        Value::string("error"), Value::integer(250),
        Value::string("connection failed: a timeout that is longer than any small-string buffer, again")};

    const std::size_t before = allocation_count.load();
    bool kept = false;
    for (int n = 0; n < 1000; ++n)
    {
        kept = filter.matches(record).value();
    }
    const std::size_t after = allocation_count.load();
    EXPECT_TRUE(kept);
    EXPECT_EQ(after - before, 0U);
}

TEST(Allocation, TheCounterSeesAllocations)
{
    const std::size_t before = allocation_count.load();
    // A direct call of the function, not a new-expression, which the compiler may remove.
    void* memory = ::operator new(16);
    const std::size_t after = allocation_count.load();
    ::operator delete(memory);
    EXPECT_EQ(after - before, 1U);
}

} // namespace
} // namespace dataflow::expr

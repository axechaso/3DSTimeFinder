#ifndef SEARCHRANGE_HPP
#define SEARCHRANGE_HPP

#include <Core/Util/Global.hpp>
#include <algorithm>
#include <future>
#include <vector>

namespace SearchRange
{
    template <u64 step = 1000, typename Search>
    void run(u64 first, u64 last, int threads, Search search)
    {
        if (first > last)
        {
            return;
        }

        const u64 count = (last - first) / step + 1;
        const u64 workers = std::min<u64>(count, std::max(1, threads));
        const u64 baseSize = count / workers;
        const u64 remainder = count % workers;

        std::vector<std::future<void>> tasks;
        tasks.reserve(workers);
        for (u64 i = 0; i < workers; i++)
        {
            const u64 size = baseSize + (i < remainder);
            const u64 end = first + (size - 1) * step;
            tasks.emplace_back(std::async(std::launch::async, search, first, end));
            first = end + step;
        }
        for (auto &task : tasks)
        {
            task.wait();
        }
    }
}

#endif // SEARCHRANGE_HPP

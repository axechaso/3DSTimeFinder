#ifndef SEARCHRESULTS_HPP
#define SEARCHRESULTS_HPP

#include <mutex>
#include <vector>

template <typename ResultType>
class SearchResults
{
public:
    // A worker flushes after each seed (Gen 6) or second (Gen 7), before publishing progress.
    SearchResults(std::vector<ResultType> &published, std::mutex &mutex) : published(published), mutex(mutex)
    {
    }

    void add(const ResultType &result)
    {
        if (pending.capacity() == 0)
        {
            pending.reserve(batchSize);
        }
        pending.push_back(result);
        if (pending.size() == batchSize)
        {
            flush();
        }
    }

    void flush()
    {
        if (pending.empty())
        {
            return;
        }

        std::lock_guard<std::mutex> lock(mutex);
        published.insert(published.end(), pending.begin(), pending.end());
        pending.clear();
    }

private:
    static constexpr std::size_t batchSize = 64;
    std::vector<ResultType> &published;
    std::mutex &mutex;
    std::vector<ResultType> pending;
};

#endif // SEARCHRESULTS_HPP

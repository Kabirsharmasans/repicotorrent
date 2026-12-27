#pragma once

#include <algorithm>
#include <vector>

namespace pt
{
namespace UI
{
namespace Persistence
{
    // Model ids (TorrentListModel::Columns) of a saved layout as they are
    // today. Empty for layouts too old to tell what their ids meant.
    inline std::vector<int> migrateColumnIds(std::vector<int> saved)
    {
        // 0.28.0 put the two upload per hour/day columns in the middle, at 13
        // and 14. Since then ids are only ever added at the end.
        size_t constexpr before028 = 19;

        if (saved.size() < before028) { return {}; }

        if (saved.size() == before028)
        {
            for (int& id : saved) { if (id >= 13) { id += 2; } }
        }

        return saved;
    }

    // The order to show the columns in: the saved one, without columns that
    // are gone and with the ones added since then at the end. It used to be
    // all or nothing - a new column threw away the whole layout.
    inline std::vector<int> mergeColumnOrder(std::vector<int> const& saved, std::vector<int> const& current)
    {
        auto has = [](std::vector<int> const& ids, int id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };

        std::vector<int> order;

        for (int id : saved) { if (has(current, id) && !has(order, id)) { order.push_back(id); } }
        for (int id : current) { if (!has(order, id)) { order.push_back(id); } }

        return order;
    }
}
}
}

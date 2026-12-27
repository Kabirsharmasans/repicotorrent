#include "persistenttorrentlistview.hpp"

#include <map>
#include <vector>

#include <nlohmann/json.hpp>

#include "../models/torrentlistmodel.hpp"
#include "../torrentlistview.hpp"
#include "columnlayout.hpp"

using json = nlohmann::json;
using pt::UI::TorrentListView;
using pt::UI::Models::TorrentListModel;
using pt::UI::Persistence::PersistentTorrentListView;

PersistentTorrentListView::PersistentTorrentListView(TorrentListView* tlv)
    : wxPersistentWindow<TorrentListView>(tlv),
    m_tlv(tlv)
{
}

wxString PersistentTorrentListView::GetKind() const
{
    return "torrentViewCtrl";
}

bool PersistentTorrentListView::Restore()
{
    wxString hiddenJson;
    wxString modelsJson;
    wxString widthsJson;

    if (!RestoreValue("Hidden", &hiddenJson)
        || !RestoreValue("Models", &modelsJson)
        || !RestoreValue("Widths", &widthsJson))
    {
        return false;
    }

    std::vector<bool> hidden;
    std::vector<int> models;
    std::vector<int> widths;

    try
    {
        hidden = json::parse(hiddenJson.ToStdString()).get<std::vector<bool>>();
        models = json::parse(modelsJson.ToStdString()).get<std::vector<int>>();
        widths = json::parse(widthsJson.ToStdString()).get<std::vector<int>>();
    }
    catch (std::exception const&)
    {
        return false;
    }

    models = migrateColumnIds(models);

    if (models.empty() || hidden.size() != models.size() || widths.size() != models.size())
    {
        return false;
    }

    std::map<int, wxDataViewColumn*> columns;
    std::vector<int> current;

    for (uint32_t i = 0; i < m_tlv->GetColumnCount(); i++)
    {
        auto col = m_tlv->GetColumnAt(i);
        current.push_back(static_cast<int>(col->GetModelColumn()));
        columns.insert({ current.back(), col });
    }

    for (auto const& [id, col] : columns) { m_tlv->DeleteColumn(col); }

    for (int id : mergeColumnOrder(models, current))
    {
        auto col = columns.at(id);

        m_tlv->AppendColumn(col);

        // A column added since the layout was saved keeps its defaults.
        auto saved = std::find(models.begin(), models.end(), id);
        if (saved == models.end()) { continue; }

        auto index = std::distance(models.begin(), saved);
        col->SetHidden(hidden[index]);
        col->SetWidth(widths[index]);
    }

    int sortIndex = -1;
    bool sortAscending = false;

    if (RestoreValue("SortIndex", &sortIndex)
        && RestoreValue("SortAscending", &sortAscending)
        && sortIndex >= 0
        && sortIndex < static_cast<int>(m_tlv->GetColumnCount()))
    {
        m_tlv->GetColumn(sortIndex)->SetSortOrder(sortAscending);
    }

    return true;
}

void PersistentTorrentListView::Save() const
{
    if (auto sortingColumn = m_tlv->GetSortingColumn())
    {
        SaveValue("SortIndex", m_tlv->GetColumnIndex(sortingColumn));
        SaveValue("SortAscending", sortingColumn->IsSortOrderAscending());
    }

    json hidden;
    json models;
    json widths;

    // subtract one from the column count since we have a fake column
    // at the very end

    for (uint32_t i = 0; i < m_tlv->GetColumnCount() - 1; i++)
    {
        auto col = m_tlv->GetColumnAt(i);

        hidden.push_back(col->IsHidden());
        models.push_back(col->GetModelColumn());
        widths.push_back(col->GetWidth());
    }

    SaveValue("Hidden", hidden.dump());
    SaveValue("Models", models.dump());
    SaveValue("Widths", widths.dump());
}

PersistentTorrentListView* wxCreatePersistentObject(TorrentListView* lv)
{
    return new PersistentTorrentListView(lv);
}

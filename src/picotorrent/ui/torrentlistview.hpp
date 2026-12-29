#pragma once

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include <vector>

#include <wx/dataview.h>

namespace pt
{
namespace UI
{
namespace Models
{
    class TorrentListModel;
}
    class TorrentListView : public wxDataViewCtrl
    {
    public:
        TorrentListView(wxWindow* parent, wxWindowID id, Models::TorrentListModel* model);
        virtual ~TorrentListView();

    private:
        // Accelerator command ids must not collide with this control's id
        // (or any child window's): on MSW an accelerator's WM_COMMAND matches
        // child windows first and would be swallowed as a control notification.
        const wxWindowID ptID_KEY_SELECT_ALL   = wxWindow::NewControlId();
        const wxWindowID ptID_KEY_DELETE       = wxWindow::NewControlId();
        const wxWindowID ptID_KEY_DELETE_FILES = wxWindow::NewControlId();
        const wxWindowID ptID_KEY_TOGGLE_PAUSE = wxWindow::NewControlId();
        const wxWindowID ptID_KEY_QUEUE_UP     = wxWindow::NewControlId();
        const wxWindowID ptID_KEY_QUEUE_DOWN   = wxWindow::NewControlId();
        const wxWindowID ptID_KEY_QUEUE_TOP    = wxWindow::NewControlId();
        const wxWindowID ptID_KEY_QUEUE_BOTTOM = wxWindow::NewControlId();

        void MoveSelectedInQueue(int id);
        void ShowHeaderContextMenu(wxCommandEvent&);

        struct ColumnMetadata
        {
            ColumnMetadata(wxDataViewColumn* c, bool hide = false)
                : hidden(hide), column(c)
            {
            }

            bool hidden;
            wxDataViewColumn* column;
        };

        std::vector<ColumnMetadata> m_columns;
        Models::TorrentListModel* m_model;
    };
}
}

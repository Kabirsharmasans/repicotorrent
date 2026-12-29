#include "libpico_impl.hpp"

#include <Windows.h>

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <vector>

#include <boost/log/trivial.hpp>
#include <wx/app.h>

#include "../bittorrent/torrenthandle.hpp"
#include "../bittorrent/torrentstatus.hpp"
#include "../buildinfo.hpp"
#include "../core/configuration.hpp"
#include "../core/environment.hpp"
#include "../core/utils.hpp"
#include "../http/httpclient.hpp"
#include "../updateinstaller.hpp"
#include "../ui/mainframe.hpp"
#include "../ui/translator.hpp"

using pt::API::IPlugin;

struct libpico_http_response_t
{
    std::string data;
};

class Plugin : public IPlugin
{
public:
    Plugin(HMODULE hModule, pt::Core::Environment* env, pt::Core::Configuration* cfg)
        : m_hModule(hModule),
        m_env(env),
        m_cfg(cfg)
    {
        libpico_init_t init = reinterpret_cast<libpico_init_t>(
            GetProcAddress(
                m_hModule,
                LIBPICO_TOSTRING(LIBPICO_INIT)));

        init(LIBPICO_API_VERSION,
            reinterpret_cast<libpico_plugin_t*>(this));
    }

    virtual ~Plugin()
    {
        EmitEvent(libpico_event_shutdown, nullptr);
    }

    pt::Core::Configuration* Configuration() { return m_cfg; }
    pt::Core::Environment* Environment() { return m_env; }

    void AddHook(libpico_hook_callback_t callback, libpico_param_t* param)
    {
        m_hooks.push_back({ callback, param });
    }

    void EmitEvent(libpico_event_t event, void* param)
    {
        for (auto const& cb : m_hooks)
        {
            cb.callback(event, reinterpret_cast<libpico_param_t*>(param), cb.param);
        }
    }

private:
    struct Hook
    {
        libpico_hook_callback_t callback;
        libpico_param_t* param;
    };

    pt::Core::Environment* m_env;
    pt::Core::Configuration* m_cfg;
    HMODULE m_hModule;
    std::vector<Hook> m_hooks;
};

IPlugin::~IPlugin()
{
}

IPlugin* IPlugin::Load(fs::path const& p, pt::Core::Environment* env, pt::Core::Configuration* cfg)
{
    // Only search system directories and the plugin's own directory - never CWD.
    HMODULE module = LoadLibraryExW(
        p.c_str(),
        NULL,
        LOAD_LIBRARY_SEARCH_DEFAULT_DIRS | LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR);

    // For another architecture, damaged, or held back by an antivirus.
    if (module == nullptr || GetProcAddress(module, LIBPICO_TOSTRING(LIBPICO_INIT)) == nullptr)
    {
        DWORD const error = GetLastError();
        BOOST_LOG_TRIVIAL(error) << "Failed to load plugin " << p << ": error " << error;
        if (module != nullptr) { FreeLibrary(module); }
        return nullptr;
    }

    return new Plugin(module, env, cfg);
}

libpico_result_t libpico_config_get(libpico_plugin_t* plugin, libpico_config_t** config)
{
    auto p = reinterpret_cast<Plugin*>(plugin);
    *config = reinterpret_cast<libpico_config_t*>(p->Configuration());
    return libpico_ok;
}

libpico_result_t libpico_config_bool_get(libpico_config_t* cfg, const char* key, bool* result)
{
    auto config = reinterpret_cast<pt::Core::Configuration*>(cfg);
    *result = config->Get<bool>(key).value_or(false);
    return libpico_ok;
}

libpico_result_t libpico_config_string_get(libpico_config_t* cfg, const char* key, char* result, size_t* len)
{
    auto config = reinterpret_cast<pt::Core::Configuration*>(cfg);
    auto res = config->Get<std::string>(key).value_or("");

    // Never report more than the caller's buffer holds, and always terminate:
    // callers build a std::string from (result, *len).
    size_t const capacity = *len;
    size_t const copied = res.size() < capacity ? res.size() : (capacity > 0 ? capacity - 1 : 0);

    memcpy(result, res.c_str(), copied);
    if (capacity > 0) { result[copied] = '\0'; }

    *len = copied;

    return libpico_ok;
}

libpico_result_t libpico_config_string_set(libpico_config_t* config, const char* key, const char* value, size_t len)
{
    std::string val = len == (size_t)-1
        ? std::string(value)
        : std::string(value, len);

    reinterpret_cast<pt::Core::Configuration*>(config)->Set(key, val);

    return libpico_ok;
}

libpico_result_t libpico_http_get(const char* url, libpico_http_callback_t callback, libpico_param_t* user)
{
    auto client = std::make_shared<pt::Http::HttpClient>();
    client->Get(wxString::FromUTF8(url), [client, callback, user](int statusCode, std::string const& data)
        {
            libpico_http_response_t response;
            response.data = data;
            callback(&response, (libpico_http_status_t)statusCode, user);

            // Destroy HttpClient outside its own event handler.
            if (wxTheApp != nullptr)
            {
                wxTheApp->CallAfter([client]() {});
            }
        });

    return libpico_ok;
}

libpico_result_t libpico_http_response_body(libpico_http_response_t* response, char* body, size_t len)
{
    if (response == nullptr || body == nullptr) { return libpico_err; }

    size_t const n = (std::min)(len, response->data.size());
    memcpy(body, response->data.data(), n);
    if (n < len) { body[n] = '\0'; }
    return libpico_ok;
}

libpico_result_t libpico_http_response_body_len(libpico_http_response_t* response, size_t* len)
{
    *len = response->data.size();
    return libpico_ok;
}

libpico_result_t libpico_i18n(const char* key, wchar_t* target, size_t* len)
{
    if (len == nullptr)
    {
        return libpico_err;
    }

    wxString translation = pt::UI::Translator::GetInstance().Translate(key);
    size_t const capacity = (target == nullptr) ? 0 : *len;
    size_t const needed = translation.size();

    *len = needed;

    if (target == nullptr || needed + 1 > capacity)
    {
        if (target != nullptr && capacity > 0) { target[0] = L'\0'; }
        return libpico_insufficient_buffer;
    }

    wmemcpy(target, translation.wc_str(), needed);
    target[needed] = L'\0';

    return libpico_ok;
}

libpico_result_t libpico_mainwnd_native_handle(libpico_mainwnd_t* wnd, void** handle)
{
    *handle = reinterpret_cast<pt::UI::MainFrame*>(wnd)->GetHWND();
    return libpico_ok;
}

libpico_result_t libpico_menu_get(libpico_mainwnd_t* wnd, libpico_menu_id_t id, libpico_menu_t** menu)
{
    auto mf = reinterpret_cast<pt::UI::MainFrame*>(wnd);
    auto menuBar = mf->GetMenuBar();

    switch (id)
    {
    case libpico_menu_help:
        *menu = reinterpret_cast<libpico_menu_t*>(menuBar->GetMenu(2));
        return libpico_ok;
    }

    return libpico_err;
}

libpico_result_t libpico_menu_insert_item(libpico_menu_t* menu, uint32_t pos, const wchar_t* label, size_t len, libpico_menuitem_callback_t cb, libpico_param_t* user, libpico_menuitem_t** item)
{
    auto m = reinterpret_cast<wxMenu*>(menu);
    auto itm = m->Insert(pos, 9999, wxString(label, len));
    m->Bind(
        wxEVT_MENU,
        [menu, item, cb, user](wxCommandEvent&)
        {
            cb(nullptr, user);
        },
        9999);

    if (item != nullptr)
    {
        *item = reinterpret_cast<libpico_menuitem_t*>(itm);
    }

    return libpico_ok;
}

libpico_result_t libpico_menu_insert_separator(libpico_menu_t* menu, uint32_t pos)
{
    auto m = reinterpret_cast<wxMenu*>(menu);
    m->InsertSeparator(pos);
    return libpico_ok;
}

libpico_result_t libpico_register_hook(libpico_plugin_t* plugin, libpico_hook_callback_t cb, libpico_param_t* user)
{
    reinterpret_cast<Plugin*>(plugin)->AddHook(cb, user);
    return libpico_ok;
}

libpico_result_t libpico_string_towide(const char* input, wchar_t* output, size_t len)
{
    if (input == nullptr || output == nullptr || len == 0) { return libpico_err; }

    auto out = pt::Utils::toStdWString(input);
    size_t const n = (std::min)(out.size(), len - 1);
    wmemcpy(output, out.c_str(), n);
    output[n] = L'\0';
    return out.size() > len - 1 ? libpico_insufficient_buffer : libpico_ok;
}

libpico_result_t libpico_torrent_stats_get(libpico_torrent_t* torrent, libpico_torrent_stats_t* stats)
{
    auto t = reinterpret_cast<pt::BitTorrent::TorrentHandle*>(torrent);
    auto s = t->Status();

    stats->download_payload_rate = s.downloadPayloadRate;
    stats->upload_payload_rate = s.uploadPayloadRate;

    return libpico_ok;
}

const char* libpico_version()
{
    // With the -dev.N suffix, so a build is offered the release it precedes.
    return pt::BuildInfo::semver();
}

libpico_result_t libpico_update_install(libpico_mainwnd_t* wnd, const char* zip_url, const char* sums_url)
{
    pt::UpdateInstaller::Install(reinterpret_cast<pt::UI::MainFrame*>(wnd), zip_url, sums_url);
    return libpico_ok;
}

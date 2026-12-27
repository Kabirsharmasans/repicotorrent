#pragma once

#include <regex>
#include <string>

namespace pt
{
namespace Core
{
    // A label's filter is a regular expression looked for in the torrent name,
    // ignoring case. std::regex throws on one it cannot read, such as "*.mkv";
    // that is no match here, with the reason in error.
    inline bool matchesLabelFilter(
        std::string const& filter,
        std::string const& name,
        std::string* error = nullptr)
    {
        try
        {
            std::regex const re(filter, std::regex_constants::ECMAScript | std::regex_constants::icase);
            return std::regex_search(name, re);
        }
        catch (std::regex_error const& ex)
        {
            if (error != nullptr) { *error = ex.what(); }
            return false;
        }
    }
}
}

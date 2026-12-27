#pragma once

#include <cctype>
#include <filesystem>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

class wxFrame;

namespace pt
{
    class UpdateInstaller
    {
    public:
        // Downloads the release zip, checks it against the SHA256SUMS.txt
        // line for its file name, puts its files next to the running exe
        // and restarts. The files being replaced are kept as *.old until
        // the next start.
        static void Install(wxFrame* frame, std::string const& zipUrl, std::string const& sumsUrl);

        // Removes the *.old files a previous update left behind.
        static void CleanUp();

        // Puts <file>.new in the place of every file. What was there becomes
        // <file>.old: a running exe or a loaded DLL can be renamed, but not
        // overwritten. All or nothing - an error halfway puts the files back,
        // so the program is never left with parts of two versions. Returns
        // the error or "".
        static std::string SwapFiles(std::vector<std::filesystem::path> const& files)
        {
            namespace fs = std::filesystem;

            struct Swap { fs::path file; fs::path old; bool moved; };

            std::vector<Swap> done;

            for (fs::path const& file : files)
            {
                std::error_code ec;
                Swap swap{ file, fs::path(file) += L".old", false };

                fs::remove(swap.old, ec);

                if (fs::exists(file, ec))
                {
                    fs::rename(file, swap.old, ec);
                    swap.moved = !ec;
                }

                if (!ec) { fs::rename(fs::path(file) += L".new", file, ec); }

                if (!ec)
                {
                    done.push_back(swap);
                    continue;
                }

                std::string const error = "could not replace " + file.u8string() + ": " + ec.message();

                if (swap.moved) { fs::rename(swap.old, swap.file, ec); }

                for (Swap const& s : done)
                {
                    if (s.moved) { fs::rename(s.old, s.file, ec); }
                    else { fs::remove(s.file, ec); }
                }

                return error;
            }

            return {};
        }

        // The SHA-256 (lowercase hex) listed for fileName in a sha256sum
        // style file ("<hash>  <name>" per line), or empty when missing.
        static std::string FindChecksum(std::string const& sums, std::string const& fileName)
        {
            std::istringstream lines(sums);
            std::string hash;
            std::string name;

            while (lines >> hash >> name)
            {
                if (!name.empty() && name[0] == '*') { name.erase(0, 1); } // binary mode marker

                if (name == fileName && hash.size() == 64)
                {
                    for (auto& c : hash) { c = static_cast<char>(tolower(static_cast<unsigned char>(c))); }
                    return hash;
                }
            }

            return {};
        }
    };
}

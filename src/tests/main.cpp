// Self-checks for the logic that needs neither wx nor a window. No framework: build PicoTorrent-tests and run it, or `ctest`.
//
// assert() is deliberately not used - the shipped configuration is Release,
// where NDEBUG would turn every check into a no-op.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

#include <libtorrent/create_torrent.hpp>

#include "../picotorrent/bittorrent/infohash.hpp"
#include "../picotorrent/bittorrent/ipfilterparser.hpp"
#include "../picotorrent/core/labelfilter.hpp"
#include "../picotorrent/ui/persistence/columnlayout.hpp"
#include "../picotorrent/updateinstaller.hpp"
#include "../plugins/updater/versioncompare.hpp"

namespace lt = libtorrent;

using pt::BitTorrent::findInfoHash;
using pt::BitTorrent::infoHashKey;
using pt::BitTorrent::parseIPFilterLine;
using pt::BitTorrent::parseIPv4Address;

static int failures = 0;

#define CHECK(expr)                                                     \
    do {                                                                \
        if (!(expr))                                                    \
        {                                                               \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
            failures++;                                                 \
        }                                                               \
    } while (false)

// digest32(char const*) copies exactly size() bytes, so these literals are
// 20 and 32 characters long.
static lt::sha1_hash   const v1("aaaaaaaaaaaaaaaaaaaa");
static lt::sha256_hash const v2("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");
static lt::sha1_hash   const unrelated("cccccccccccccccccccc");

static void testFindInfoHash()
{
    std::map<lt::info_hash_t, int> torrents;

    // A torrent added from a v1-only magnet link is keyed on {v1} ...
    torrents.insert({ lt::info_hash_t(v1), 1 });

    // ... but reports {v1, v2} once its metadata arrives.
    lt::info_hash_t const hybrid(v1, v2);

    // This is the lookup that used to throw std::out_of_range and kill the
    // process a second after a hybrid torrent got its metadata.
    CHECK(torrents.find(hybrid) == torrents.end());

    auto found = findInfoHash(torrents, hybrid);
    CHECK(found != torrents.end());
    CHECK(found != torrents.end() && found->second == 1);

    // A v2-only torrent is keyed on its v2 hash and found by it.
    torrents.insert({ lt::info_hash_t(v2), 2 });

    found = findInfoHash(torrents, lt::info_hash_t(v2));
    CHECK(found != torrents.end() && found->second == 2);

    // Exact matches keep working, unknown torrents are still not found.
    std::map<lt::info_hash_t, int> exact;
    exact.insert({ hybrid, 3 });

    auto exactFound = findInfoHash(exact, hybrid);
    CHECK(exactFound != exact.end() && exactFound->second == 3);
    CHECK(findInfoHash(exact, lt::info_hash_t(unrelated)) == exact.end());
}

static void testInfoHashKey()
{
    // The key is the v1 hash whenever there is one, because that is the only
    // hash a torrent cannot gain or lose while it is in the session.
    CHECK(infoHashKey(lt::info_hash_t(v1, v2)) == infoHashKey(lt::info_hash_t(v1)));
    CHECK(infoHashKey(lt::info_hash_t(v1)).size() == 40);
    CHECK(infoHashKey(lt::info_hash_t(v2)).size() == 64);
}

static bool parses(std::string const& input, std::string const& expected)
{
    lt::address out;

    return parseIPv4Address(input, out)
        && out.to_string() == expected;
}

static bool rejects(std::string const& input)
{
    lt::address out;
    return !parseIPv4Address(input, out);
}

static void testParseIPv4Address()
{
    CHECK(parses("1.2.3.4", "1.2.3.4"));
    CHECK(parses("0.0.0.0", "0.0.0.0"));
    CHECK(parses("255.255.255.255", "255.255.255.255"));

    // Zero padded octets are why this parser exists at all - eMule
    // ipfilter.dat files are written this way.
    CHECK(parses("001.002.123.020", "1.2.123.20"));

    // Each of these used to either leave octets uninitialized or throw out of
    // std::stoi, on a file downloaded from a third party.
    CHECK(rejects(""));
    CHECK(rejects("1.2.3"));
    CHECK(rejects("1.2.3.4.5"));
    CHECK(rejects("1.2.3."));
    CHECK(rejects("1..3.4"));
    CHECK(rejects("256.1.1.1"));
    CHECK(rejects("1.2.3.4444"));
    CHECK(rejects("1.2.3.a"));
    CHECK(rejects("999999999999"));
}

static void testParseIPFilterLine()
{
    lt::address start;
    lt::address end;
    int access = -1;

    CHECK(parseIPFilterLine("001.002.003.000 - 001.002.003.255 , 000 , Some organisation", start, end, access));
    CHECK(start.to_string() == "1.2.3.0");
    CHECK(end.to_string() == "1.2.3.255");
    CHECK(access == 0);

    CHECK(parseIPFilterLine("1.2.3.4-1.2.3.5,200,x", start, end, access));
    CHECK(access == 200);

    // Blank lines, comments and junk are skipped rather than crashing. The
    // empty line in particular used to index line[line.size() - 1].
    CHECK(!parseIPFilterLine("", start, end, access));
    CHECK(!parseIPFilterLine("# a comment", start, end, access));
    CHECK(!parseIPFilterLine("1.2.3.4-1.2.3.5", start, end, access));
    CHECK(!parseIPFilterLine("1.2.3.4-1.2.3.5,notanumber,x", start, end, access));

    // An access level too large for int must not throw out of std::stoi.
    CHECK(!parseIPFilterLine("1.2.3.4-1.2.3.5,99999999999999999999,x", start, end, access));
}

static void testIsNewer()
{
    using pt::Updater::isNewer;

    CHECK(isNewer("0.26.1", "0.26.0"));
    CHECK(isNewer("0.27.0", "0.26.9"));
    CHECK(isNewer("1.0.0", "0.99.99"));
    CHECK(isNewer("0.26.1", "0.26.1-dev.3"));
    CHECK(isNewer("0.26.0", "0.0.1"));

    CHECK(!isNewer("0.26.0", "0.26.0"));
    CHECK(!isNewer("0.26.0", "0.26.1-dev.3"));
    CHECK(!isNewer("0.25.9", "0.26.0"));
    CHECK(!isNewer("0.26.10", "0.26.10"));
}

static void testFindChecksum()
{
    using pt::UpdateInstaller;

    std::string const a(64, 'a');
    std::string const b(64, 'B');
    std::string const sums = a + "  RePicoTorrent-0.26.1-x64.zip\n" + b + " *RePicoTorrent-0.26.1-x86.zip\n";

    CHECK(UpdateInstaller::FindChecksum(sums, "RePicoTorrent-0.26.1-x64.zip") == a);
    CHECK(UpdateInstaller::FindChecksum(sums, "RePicoTorrent-0.26.1-x86.zip") == std::string(64, 'b'));
    CHECK(UpdateInstaller::FindChecksum(sums, "RePicoTorrent-0.26.1-arm64.zip").empty());
    CHECK(UpdateInstaller::FindChecksum("", "x.zip").empty());
    CHECK(UpdateInstaller::FindChecksum("abc  x.zip", "x.zip").empty());
}

// An empty directory of our own for the tests that need files.
static std::filesystem::path scratch()
{
    auto dir = std::filesystem::temp_directory_path() / L"RePicoTorrent-tests \u0424\u0438\u043b\u044c\u043c\u044b";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

static void write(std::filesystem::path const& file, std::string const& text)
{
    std::ofstream(file, std::ios::binary) << text;
}

static std::string read(std::filesystem::path const& file)
{
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

// application.manifest makes char strings UTF-8. Without it a torrent could
// not be created from, or found in, a folder with a Cyrillic name.
static void testUtf8Paths()
{
    namespace fs = std::filesystem;

    fs::path const dir = scratch();
    fs::path const file = dir / L"\u0421\u0435\u0440\u0438\u044f 1.mkv";
    write(file, std::string(1000, 'x'));

    CHECK(dir.string() == dir.u8string());
    CHECK(fs::path(file.u8string()) == file);
    CHECK(fs::exists(fs::path(file.u8string())));
    CHECK(lt::list_files(dir.string(), lt::create_flags_t{}).size() == 1);

    fs::remove_all(dir);
}

static void testLabelFilter()
{
    using pt::Core::matchesLabelFilter;

    CHECK(matchesLabelFilter("\\.mkv$", "Movie.MKV"));
    CHECK(!matchesLabelFilter("\\.mkv$", "Movie.mkv.txt"));
    CHECK(matchesLabelFilter("\xd0\xa4\xd0\xb8\xd0\xbb\xd1\x8c\xd0\xbc", "\xd0\xa4\xd0\xb8\xd0\xbb\xd1\x8c\xd0\xbc 1080p"));

    // What people type; it used to take the program down.
    std::string error;
    CHECK(!matchesLabelFilter("*.mkv", "Movie.mkv", &error));
    CHECK(!error.empty());
    CHECK(!matchesLabelFilter("[", "Movie.mkv"));
}

static void testColumnLayout()
{
    using pt::UI::Persistence::mergeColumnOrder;
    using pt::UI::Persistence::migrateColumnIds;
    using ids = std::vector<int>;

    // Order kept, a new column at the end, one that is gone dropped.
    CHECK(mergeColumnOrder({ 2, 0, 1 }, { 0, 1, 2 }) == ids({ 2, 0, 1 }));
    CHECK(mergeColumnOrder({ 2, 0, 1 }, { 0, 1, 2, 3 }) == ids({ 2, 0, 1, 3 }));
    CHECK(mergeColumnOrder({ 2, 9, 0, 2 }, { 0, 1, 2 }) == ids({ 2, 0, 1 }));

    // 19 columns are a layout from before 0.28.0, where 13 was the seeds.
    ids old;
    for (int i = 0; i < 19; i++) { old.push_back(i); }
    ids const migrated = migrateColumnIds(old);
    CHECK(migrated.size() == 19 && migrated[12] == 12 && migrated[13] == 15 && migrated[18] == 20);

    ids now;
    for (int i = 0; i < 21; i++) { now.push_back(i); }
    CHECK(migrateColumnIds(now) == now);
    CHECK(migrateColumnIds({ 0, 1, 2 }).empty());
}

static void testSwapFiles()
{
    using pt::UpdateInstaller;

    auto const dir = scratch();
    auto const exe = dir / L"a.exe";
    auto const dll = dir / L"b.dll";
    auto const added = dir / L"c.sqlite";

    write(exe, "old exe");
    write(dll, "old dll");
    write(dir / L"a.exe.new", "new exe");
    write(dir / L"c.sqlite.new", "new db");

    // b.dll.new is missing: everything goes back, the added file goes away.
    CHECK(!UpdateInstaller::SwapFiles({ exe, added, dll }).empty());
    CHECK(read(exe) == "old exe");
    CHECK(read(dll) == "old dll");
    CHECK(!std::filesystem::exists(added));

    write(dir / L"a.exe.new", "new exe");
    write(dir / L"b.dll.new", "new dll");
    write(dir / L"c.sqlite.new", "new db");

    CHECK(UpdateInstaller::SwapFiles({ exe, added, dll }).empty());
    CHECK(read(exe) == "new exe");
    CHECK(read(dll) == "new dll");
    CHECK(read(added) == "new db");
    CHECK(read(dir / L"a.exe.old") == "old exe");

    std::filesystem::remove_all(dir);
}

int main()
{
    testUtf8Paths();
    testLabelFilter();
    testColumnLayout();
    testSwapFiles();
    testFindInfoHash();
    testInfoHashKey();
    testParseIPv4Address();
    testParseIPFilterLine();
    testIsNewer();
    testFindChecksum();

    if (failures == 0)
    {
        std::printf("all checks passed\n");
        return 0;
    }

    std::printf("%d check(s) failed\n", failures);
    return 1;
}

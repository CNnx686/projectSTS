#include "SaveManager.h"

// RapidJSON ships under external/json in the project's Cocos2d-x SDK.
// Use its header-only parser directly; no engine initialization or linking.
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 15
// RapidJSON 1.1 declares a broken, unused GenericStringRef assignment.
// GCC 15+ diagnoses its template definition even without instantiation.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wtemplate-body"
#endif
#include <json/document.h>
#if defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 15
#pragma GCC diagnostic pop
#endif
#include <json/stringbuffer.h>
#include <json/writer.h>

#include <array>
#include <atomic>
#include <chrono>
#include <ctime>
#include <fstream>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace sts {
namespace {
namespace fs = std::filesystem;
namespace json = rapidjson;
constexpr std::size_t MaxSlotBytes = 1024 * 1024;

std::string_view stringView(const json::Value& value) {
    return {value.GetString(), value.GetStringLength()};
}

bool read(const json::Value& value, int& out) {
    if (!value.IsInt())
        return false;
    out = value.GetInt();
    return true;
}

bool read(const json::Value& value, unsigned& out) {
    if (!value.IsUint())
        return false;
    out = value.GetUint();
    return true;
}

bool read(const json::Value& value, std::string& out) {
    if (!value.IsString())
        return false;
    out = stringView(value);
    return true;
}

template <typename T> bool read(const json::Value& value, std::vector<T>& out) {
    if (!value.IsArray())
        return false;
    out.clear(); // A present [] is distinct from an omitted field.
    out.reserve(value.Size());
    for (const auto& entry : value.GetArray()) {
        if (!read(entry, out.emplace_back()))
            return false;
    }
    return true;
}

template <typename T> bool read(const json::Value& value, std::optional<T>& out) {
    return read(value, out.emplace());
}

bool read(const json::Value& value, Counts& out) {
    if (!value.IsObject())
        return false;
    for (const auto& entry : value.GetObject()) {
        unsigned count;
        if (!read(entry.value, count) || !out.emplace(std::string(stringView(entry.name)), count).second)
            return false;
    }
    return true;
}

template <typename T> bool field(const json::Value& object, const char* key, T& out) {
    const auto it = object.FindMember(key);
    return it == object.MemberEnd() || read(it->value, out);
}

LoadResult decode(std::string_view bytes) {
    if (bytes.substr(0, 3) == "\xEF\xBB\xBF")
        bytes.remove_prefix(3);
    // RapidJSON uses a zero sentinel, even with a length-delimited input.
    if (bytes.find('\0') != bytes.npos)
        return {SaveStatus::Corrupt, {}};
    json::Document doc;
    doc.Parse<json::kParseValidateEncodingFlag | json::kParseIterativeFlag>(bytes.data(), bytes.size());
    if (doc.HasParseError() || !doc.IsObject())
        return {SaveStatus::Corrupt, {}};

    std::unordered_set<std::string_view> names;
    for (const auto& entry : doc.GetObject()) {
        if (!names.insert(stringView(entry.name)).second)
            return {SaveStatus::Corrupt, {}};
    }
    RunSnapshot s;
    // Version is the format discriminator and must never be inferred from the
    // in-memory default when an unversioned/partial document is encountered.
    const auto version = doc.FindMember("version");
    if (version == doc.MemberEnd() || !read(version->value, s.version))
        return {SaveStatus::Corrupt, {}};
    if (s.version != 1)
        return {SaveStatus::Incompatible, {}};
    if (!field(doc, "savedAt", s.savedAt) || !field(doc, "character", s.character) ||
        !field(doc, "hp", s.hp) || !field(doc, "maxHp", s.maxHp) || !field(doc, "deck", s.deck) ||
        !field(doc, "relics", s.relics) || !field(doc, "mapSeed", s.mapSeed) ||
        !field(doc, "currentNode", s.currentNode) || !field(doc, "visitedNodes", s.visitedNodes) ||
        !field(doc, "rewardAppearCount", s.rewardAppearCount))
        return {SaveStatus::Corrupt, {}};
    // Missing in legacy v1 files. If present, require both quantities and
    // the number of already applied vigor bonuses as one atomic record.
    const auto bag = doc.FindMember("potions");
    if (bag != doc.MemberEnd()) {
        const auto& values = bag->value;
        if (!values.IsArray() || values.Size() != 3 || !read(values[0], s.stock[0]) ||
            !read(values[1], s.stock[1]) || !read(values[2], s.vigorUsed) || !potions::valid(s.stock) ||
            s.vigorUsed < 0 || s.vigorUsed > potions::maxDoses)
            return {SaveStatus::Corrupt, {}};
    }
    return {SaveStatus::Ok, std::move(s)};
}

using Writer = json::Writer<json::StringBuffer, json::UTF8<>, json::UTF8<>, json::CrtAllocator,
                            json::kWriteValidateEncodingFlag>;

bool writeString(Writer& w, const std::string& value) {
    return value.size() <= MaxSlotBytes && w.String(value.data(), static_cast<json::SizeType>(value.size()));
}

bool writeList(Writer& w, const char* key, const std::optional<std::vector<std::string>>& list) {
    if (!list)
        return true;
    w.Key(key);
    w.StartArray();
    for (const auto& item : *list) {
        if (!writeString(w, item))
            return false;
    }
    w.EndArray();
    return true;
}

std::string utcTimestamp() {
    const auto now = std::time(nullptr);
    std::tm utc{};
    if (now == static_cast<std::time_t>(-1))
        return {};
#ifdef _WIN32
    if (gmtime_s(&utc, &now) != 0)
        return {};
#else
    if (!gmtime_r(&now, &utc))
        return {};
#endif
    char text[21];
    if (!std::strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%SZ", &utc))
        return {};
    return text;
}

bool encode(const RunSnapshot& s, const std::string& savedAt, json::StringBuffer& buffer) {
    Writer w(buffer);
    w.StartObject();
    w.Key("version");
    w.Int(s.version);
    w.Key("savedAt");
    if (!writeString(w, savedAt))
        return false;
    w.Key("character");
    if (!writeString(w, s.character))
        return false;
    if (s.hp) {
        w.Key("hp");
        w.Int(*s.hp);
    }
    if (s.maxHp) {
        w.Key("maxHp");
        w.Int(*s.maxHp);
    }
    if (!writeList(w, "deck", s.deck) || !writeList(w, "relics", s.relics))
        return false;
    w.Key("potions");
    w.StartArray();
    w.Int(s.stock[0]);
    w.Int(s.stock[1]);
    w.Int(s.vigorUsed);
    w.EndArray();
    w.Key("mapSeed");
    w.Uint(s.mapSeed);
    w.Key("currentNode");
    w.Int(s.currentNode);
    w.Key("visitedNodes");
    w.StartArray();
    for (int id : s.visitedNodes)
        w.Int(id);
    w.EndArray();
    w.Key("rewardAppearCount");
    w.StartObject();
    for (const auto& entry : s.rewardAppearCount) {
        if (!writeString(w, entry.first))
            return false;
        w.Uint(entry.second);
    }
    w.EndObject();
    w.EndObject();
    return buffer.GetSize() <= MaxSlotBytes;
}

// Reserve a private staging directory beside the slot so concurrent writers
// never share a temp file and the final rename stays on the same filesystem.
struct StagingFile {
    fs::path directory, file;

    bool create(const fs::path& slot) {
        static std::atomic<unsigned long long> serial{0};
        const auto tick = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int attempt = 0; attempt < 32; ++attempt) {
            fs::path candidate = slot;
            candidate += ".tmp-" + std::to_string(tick) + "-" + std::to_string(serial++);
            std::error_code ec;
            if (fs::create_directory(candidate, ec)) {
                directory = std::move(candidate);
                file = directory / "snapshot";
                return true;
            }
            if (ec && ec != std::errc::file_exists)
                return false;
        }
        return false;
    }

    ~StagingFile() {
        if (directory.empty())
            return;
        std::error_code ignored;
        fs::remove(file, ignored);
        fs::remove(directory, ignored);
    }
};
} // namespace

SaveManager::SaveManager(std::filesystem::path file) : file_(std::move(file)) {}

LoadResult SaveManager::load() const {
    if (file_.empty())
        return {SaveStatus::IoError, {}};
    // Match clearSlot(): never follow a symlink or attempt to parse a directory
    // as a save file. The slot is an application-owned regular file.
    std::error_code ec;
    const auto linkStatus = fs::symlink_status(file_, ec);
    if (ec == std::errc::no_such_file_or_directory || (!ec && linkStatus.type() == fs::file_type::not_found))
        return {SaveStatus::Missing, {}};
    if (ec || !fs::is_regular_file(linkStatus))
        return {SaveStatus::IoError, {}};
    std::ifstream in(file_, std::ios::binary);
    if (!in)
        return {SaveStatus::IoError, {}};
    std::string bytes;
    std::array<char, 8192> chunk;
    do {
        in.read(chunk.data(), chunk.size());
        const auto n = static_cast<std::size_t>(in.gcount());
        if (bytes.size() + n > MaxSlotBytes)
            return {SaveStatus::Corrupt, {}};
        bytes.append(chunk.data(), n);
    } while (in);
    if (in.bad() || !in.eof())
        return {SaveStatus::IoError, {}};
    return decode(bytes);
}

SaveStatus SaveManager::save(const RunSnapshot& snapshot) const {
    if (snapshot.version != 1)
        return SaveStatus::Incompatible;
    if (!validCheckpoint(snapshot))
        return SaveStatus::Corrupt;
    const std::string savedAt = snapshot.savedAt.empty() ? utcTimestamp() : snapshot.savedAt;
    if (savedAt.empty())
        return SaveStatus::IoError;
    json::StringBuffer buffer;
    if (!encode(snapshot, savedAt, buffer))
        return SaveStatus::Corrupt;
    if (file_.empty())
        return SaveStatus::IoError;
    // Refuse to replace symlinks, directories, or other special slot targets.
    std::error_code targetError;
    const auto targetStatus = fs::symlink_status(file_, targetError);
    if (targetError && targetError != std::errc::no_such_file_or_directory)
        return SaveStatus::IoError;
    if (!targetError && targetStatus.type() != fs::file_type::not_found && !fs::is_regular_file(targetStatus))
        return SaveStatus::IoError;
    StagingFile staging;
    if (!staging.create(file_))
        return SaveStatus::IoError;
    std::ofstream out(staging.file, std::ios::binary | std::ios::trunc);
    out.write(buffer.GetString(), static_cast<std::streamsize>(buffer.GetSize()));
    out.close();
    if (!out)
        return SaveStatus::IoError;
    std::error_code ec;
    fs::rename(staging.file, file_, ec);
    return ec ? SaveStatus::IoError : SaveStatus::Ok;
}

SaveStatus SaveManager::clearSlot() const {
    if (file_.empty())
        return SaveStatus::IoError;
    std::error_code ec;
    const auto status = fs::symlink_status(file_, ec);
    if (status.type() == fs::file_type::not_found && (!ec || ec == std::errc::no_such_file_or_directory))
        return SaveStatus::Ok;
    if (ec || !fs::is_regular_file(status))
        return SaveStatus::IoError;
    fs::remove(file_, ec);
    return ec ? SaveStatus::IoError : SaveStatus::Ok;
}

} // namespace sts

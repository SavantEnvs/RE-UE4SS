// Fuzzes RC::Ini::Parser — the parser UE4SS uses for UE4SS-settings.ini and the
// VTableLayout/MemberVariableLayout .ini files — through its public API: parse() then the typed getters.
#include <IniParser/Ini.hpp>
#include <IniParser/Value.hpp>
#include <String/StringType.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <vector>

static void touch(const RC::Ini::Value& v)
{
    if (v.is_valid_string()) (void)v.get_string_value().size();
    if (v.is_valid_int64()) (void)v.get_int64_value();
    if (v.is_valid_float()) (void)v.get_float_value();
    if (v.is_valid_bool()) (void)v.get_bool_value();
}

using RC::File::StringType;

// Section / key names to query: fixed ones from UE4SS-settings.ini, plus each `[section]` in the input
// paired with the keys (text before '=') that appear under it, so the getters hit real entries. Both are
// capped small: every missing key costs a thrown exception, and querying all keys against all sections
// made the 1000-line layout seeds run at ~40 execs/s.
struct Query
{
    StringType section;
    std::vector<StringType> keys;
};

static constexpr size_t kMaxSections = 8;
static constexpr size_t kMaxKeysPerSection = 6;

static void collect_names(const StringType& in, std::vector<Query>& queries)
{
    Query* current = nullptr;
    size_t pos = 0;
    while (pos <= in.size())
    {
        size_t eol = in.find(u'\n', pos);
        if (eol == StringType::npos) eol = in.size();
        StringType line = in.substr(pos, eol - pos);
        pos = eol + 1;
        auto open = line.find(u'[');
        auto close = line.find(u']');
        if (open != StringType::npos && close != StringType::npos && close > open)
        {
            if (queries.size() >= kMaxSections + 5) break;
            queries.push_back({line.substr(open + 1, close - open - 1), {}});
            current = &queries.back();
            continue;
        }
        auto eq = line.find(u'=');
        if (eq != StringType::npos && current && current->keys.size() < kMaxKeysPerSection)
        {
            StringType k = line.substr(0, eq);
            while (!k.empty() && (k.back() == u' ' || k.back() == u'\t' || k.back() == u'\r')) k.pop_back();
            size_t b = 0;
            while (b < k.size() && (k[b] == u' ' || k[b] == u'\t')) ++b;
            current->keys.push_back(k.substr(b));
        }
    }
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // The tokenizer costs ~1.2 us per byte under ASan, so a 36 KiB layout file ran at ~40 execs/s and the
    // fuzzer spent its time re-parsing seed tails. Parse a 4 KiB prefix: every construct fits in it.
    static constexpr size_t kMaxInput = 4096;
    if (size > kMaxInput) size = kMaxInput;

    // UE4SS reads the file bytes into a File::StringType (char16_t on Linux); widen byte-wise.
    StringType input;
    input.reserve(size);
    for (size_t i = 0; i < size; ++i) input.push_back(static_cast<RC::File::CharType>(data[i]));

    std::vector<Query> queries{
        {u"Overrides", {u"ModsFolderPath"}},
        {u"General", {u"bUseUObjectArrayCache"}},
        {u"Debug", {u"GuiConsoleFontScaling"}},
        {u"Hooks", {}},
        {u"EngineVersionOverride", {u"MajorVersion", u"MinorVersion"}},
    };
    collect_names(input, queries);

    RC::Ini::Parser parser;
    try
    {
        parser.parse(input);
    }
    catch (const std::exception&)
    {
        return 0; // malformed ini: the parser reports it by throwing
    }

    for (const auto& q : queries)
    {
        const StringType& section = q.section;
        try
        {
            auto list = parser.get_list(section);
            (void)list.size();
            list.for_each([](size_t, const StringType& item) { (void)item.size(); });
            list.for_each([](StringType, const RC::Ini::Value& v) { touch(v); });
            for (const auto& key : q.keys)
            {
                list.for_each(key, [](size_t, const StringType& s) { (void)s.size(); });
                list.for_each(key, [](StringType, const RC::Ini::Value& v) { touch(v); });
            }
        }
        catch (const std::exception&) {}
        try
        {
            auto list = parser.get_ordered_list(section);
            list.for_each([](size_t, const StringType& item) { (void)item.size(); });
        }
        catch (const std::exception&) {}
        for (const auto& key : q.keys)
        {
            (void)parser.get_string(section, key, u"default");
            (void)parser.get_int64(section, key, -1);
            (void)parser.get_float(section, key, 0.5f);
            (void)parser.get_bool(section, key, false);
            try { (void)parser.get_string(section, key); } catch (const std::exception&) {}
            try { (void)parser.get_int64(section, key); } catch (const std::exception&) {}
            try { (void)parser.get_float(section, key); } catch (const std::exception&) {}
            try { (void)parser.get_bool(section, key); } catch (const std::exception&) {}
        }
    }
    return 0;
}

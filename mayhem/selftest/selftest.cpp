// Known-answer tests for the RE-UE4SS libraries the fuzz targets cover (upstream ships no tests for
// them): IniParser, JSON (parse + serialize) and Helpers/String. Prints one "PASS <name>" /
// "FAIL <name>" line per check and a final "SUMMARY passed=<n> failed=<n>" line; mayhem/test.sh maps
// that to CTRF. Exit status is non-zero iff a check failed.
#include <Helpers/String.hpp>
#include <IniParser/Ini.hpp>
#include <IniParser/Value.hpp>
#include <JSON/JSON.hpp>
#include <JSON/Parser/Parser.hpp>

#include <cmath>
#include <cstdio>
#include <exception>
#include <string>

static int g_pass = 0, g_fail = 0;
static void check(const char* name, bool ok)
{
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    (ok ? g_pass : g_fail)++;
}
#define CHECK(name, expr)                                                                                                      \
    do                                                                                                                         \
    {                                                                                                                          \
        bool ok_ = false;                                                                                                      \
        try { ok_ = static_cast<bool>(expr); } catch (const std::exception& e) { std::printf("  exception: %s\n", e.what()); } \
        check(name, ok_);                                                                                                      \
    } while (0)

static std::string narrow(const RC::StringType& s)
{
    std::string out;
    for (auto c : s) out.push_back(static_cast<char>(c));
    return out;
}
static RC::StringType widen(const char* s)
{
    RC::StringType out;
    for (; *s; ++s) out.push_back(static_cast<RC::CharType>(static_cast<unsigned char>(*s)));
    return out;
}

static void test_ini()
{
    RC::StringType text = widen("; comment line\n"
                                "[General]\n"
                                "ModsFolderPath = C:/Games/Mods\n"
                                "MajorVersion = 5\n"
                                "Negative = -42\n"
                                "Hex = 0x1F\n"
                                "Scale = 1.5\n"
                                "Enabled = true\n"
                                "Disabled = 0\n"
                                "\n"
                                "[Overrides]\n"
                                "+Path = first\n"
                                "+Path = second\n"
                                "-Path = third\n"
                                "\n"
                                "[Ordered]\n"
                                "alpha\n"
                                "beta\n"
                                "gamma\n");
    RC::Ini::Parser p;
    bool parsed = true;
    try { p.parse(text); } catch (const std::exception& e) { parsed = false; std::printf("  exception: %s\n", e.what()); }
    CHECK("ini.parse", parsed);
    CHECK("ini.get_string", narrow(p.get_string(u"General", u"ModsFolderPath")) == "C:/Games/Mods");
    CHECK("ini.get_int64", p.get_int64(u"General", u"MajorVersion") == 5);
    CHECK("ini.get_int64.negative", p.get_int64(u"General", u"Negative") == -42);
    CHECK("ini.get_int64.hex", p.get_int64(u"General", u"Hex") == 31);
    CHECK("ini.get_float", std::fabs(p.get_float(u"General", u"Scale") - 1.5f) < 1e-6f);
    CHECK("ini.get_bool.true", p.get_bool(u"General", u"Enabled") == true);
    CHECK("ini.get_bool.zero", p.get_bool(u"General", u"Disabled", true) == false);
    CHECK("ini.default.missing_key", p.get_int64(u"General", u"NoSuchKey", 77) == 77);
    CHECK("ini.default.missing_section", narrow(p.get_string(u"NoSuchSection", u"X", u"dflt")) == "dflt");
    bool threw = false;
    try { (void)p.get_int64(u"General", u"NoSuchKey"); } catch (const std::exception&) { threw = true; }
    CHECK("ini.throw.missing_key", threw);

    std::string ordered;
    auto list = p.get_ordered_list(u"Ordered");
    list.for_each([&](size_t, const RC::StringType& item) { ordered += narrow(item) + ","; });
    CHECK("ini.ordered_list", ordered == "alpha,beta,gamma,");

    std::string plus;
    auto overrides = p.get_list(u"Overrides");
    overrides.for_each(u"Path", [&](RC::StringType key, const RC::Ini::Value& v) { plus += narrow(key) + "=" + narrow(v.get_string_value()) + ";"; });
    CHECK("ini.list.match_key", plus == "+Path=first;+Path=second;-Path=third;");
}

static void test_json()
{
    // The subset of JSON this parser supports (it has no negative/fractional numbers).
    RC::StringType text = widen(R"({"name": "ue4ss", "count": 42, "ok": true, "off": false, "list": [1, 2, 3], "inner": {"k": "v"}})");
    std::unique_ptr<RC::JSON::Object> obj;
    try { obj = RC::JSON::Parser::parse(text); } catch (const std::exception& e) { std::printf("  exception: %s\n", e.what()); }
    CHECK("json.parse", obj != nullptr);
    if (!obj) return;
    CHECK("json.string", narrow(obj->get<RC::JSON::String>(u"name").get()) == "ue4ss");
    CHECK("json.number", obj->get<RC::JSON::Number>(u"count").get<int64_t>() == 42);
    CHECK("json.bool.true", obj->get<RC::JSON::Bool>(u"ok").get() == true);
    CHECK("json.bool.false", obj->get<RC::JSON::Bool>(u"off").get() == false);
    CHECK("json.array.size", obj->get<RC::JSON::Array>(u"list").get().size() == 3);
    CHECK("json.nested", narrow(obj->get<RC::JSON::Object>(u"inner").get<RC::JSON::String>(u"k").get()) == "v");
    bool threw = false;
    try { (void)obj->get<RC::JSON::String>(u"missing"); } catch (const std::exception&) { threw = true; }
    CHECK("json.throw.missing_key", threw);
    int32_t indent = 0;
    std::string ser;
    try { ser = narrow(obj->serialize(RC::JSON::ShouldFormat::No, &indent)); } catch (const std::exception& e) { std::printf("  exception: %s\n", e.what()); }
    std::printf("  serialized: %s\n", ser.c_str());
    CHECK("json.serialize.string", ser.find(R"("name":"ue4ss")") != std::string::npos);
    CHECK("json.serialize.number", ser.find(R"("count":42)") != std::string::npos);
    CHECK("json.serialize.array", ser.find(R"("list":[1,2,3])") != std::string::npos);
    CHECK("json.serialize.nested", ser.find(R"("inner":{"k":"v"})") != std::string::npos);
    // Re-parse the serialized text: same values.
    RC::StringType again = widen(ser.c_str());
    std::unique_ptr<RC::JSON::Object> obj2;
    try { obj2 = RC::JSON::Parser::parse(again); } catch (const std::exception&) {}
    CHECK("json.roundtrip", obj2 && obj2->get<RC::JSON::Number>(u"count").get<int64_t>() == 42 &&
                                narrow(obj2->get<RC::JSON::String>(u"name").get()) == "ue4ss");
}

static void test_string()
{
    CHECK("string.ensure_str_const", narrow(RC::ensure_str_const("UObject")) == "UObject");
    std::string tmp = "AActor";
    const auto& interned = RC::ensure_str_const(tmp);
    tmp = "XXXXXX";
    CHECK("string.ensure_str_const.owned_key", narrow(interned) == "AActor" && narrow(RC::ensure_str_const("AActor")) == "AActor");
    CHECK("string.to_string.u16", RC::to_string(std::u16string_view{u"h\u00e9llo"}) == "h\xc3\xa9llo");
    CHECK("string.to_wstring.utf8", RC::to_wstring(std::string_view{"h\xc3\xa9llo"}) == L"h\u00e9llo");
    CHECK("string.to_lower_case", RC::to_lower_case(std::string{"MiXeD"}) == "mixed");
    CHECK("string.iequal", RC::String::iequal(std::u16string_view{u"Hello"}, std::u16string_view{u"hELLO"}) &&
                               !RC::String::iequal(std::u16string_view{u"Hello"}, std::u16string_view{u"Help!"}));
    auto parts = RC::explode_by_occurrence(RC::StringType{u"a,bb,ccc"}, ',');
    CHECK("string.explode", parts.size() == 3 && narrow(parts[0]) == "a" && narrow(parts[1]) == "bb" && narrow(parts[2]) == "ccc");
    CHECK("string.explode.from_end", narrow(RC::explode_by_occurrence(RC::StringType{u"a/b/c"}, u'/', RC::ExplodeType::FromEnd)) == "c");
    auto quoted = RC::explode_by_occurrence_with_quotes(RC::StringType{u"one \"two three\" four"});
    CHECK("string.explode_with_quotes", quoted.size() == 3 && narrow(quoted[1]) == "two three");
    CHECK("string.normalize_path_for_lua", RC::normalize_path_for_lua(std::filesystem::path{"a\\b\\c.lua"}) == "a/b/c.lua");
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    test_ini();
    test_json();
    test_string();
    std::printf("SUMMARY passed=%d failed=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}

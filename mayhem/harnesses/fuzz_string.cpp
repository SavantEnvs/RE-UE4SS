// Fuzzes the public string helpers in deps/first/Helpers/include/Helpers/String.hpp: the
// ensure_str_const intern pool (called by UE4SS's Lua bindings with string_views into Lua-owned
// buffers that die afterwards — the pattern fixed upstream in aa7241f4df), the UTF-8/UTF-16/wide
// conversions, path helpers, explode/split helpers and case-insensitive compares.
//
// State kept across inputs, on purpose: ensure_str_const's pool is a function-local static that the
// harness cannot reset. Only keys of at most 2 bytes are interned, so the pool is bounded
// (<= 65,793 entries) however long the run, and a pooled entry's value is the same whether this input
// or an earlier one created it, so each input's result still depends only on that input.
#include <Helpers/String.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    // Split the input on NUL bytes into at most 8 chunks; each chunk lives in its own heap buffer,
    // the way a Lua string handed to ensure_str_const does.
    std::vector<std::string> chunks;
    {
        size_t start = 0;
        for (size_t i = 0; i <= size && chunks.size() < 8; ++i)
        {
            if (i == size || data[i] == 0)
            {
                chunks.emplace_back(reinterpret_cast<const char*>(data) + start, i - start);
                start = i + 1;
            }
        }
    }

    for (const auto& chunk : chunks)
    {
        auto buffer = std::make_unique<std::string>(chunk);
        std::string_view key = std::string_view{*buffer}.substr(0, 2);
        const RC::StringType& interned = RC::ensure_str_const(key);
        if (interned != RC::ensure_str(std::string{key})) __builtin_trap(); // pool must return ensure_str(key)
        buffer.reset(); // the caller's buffer dies; the pool must not keep pointing into it
    }
    // Look every key up again from fresh buffers: hits must compare against the pool's own copies.
    for (const auto& chunk : chunks)
    {
        auto buffer = std::make_unique<std::string>(chunk.substr(0, 2));
        const RC::StringType& interned = RC::ensure_str_const(*buffer);
        if (interned != RC::ensure_str(*buffer)) __builtin_trap();
    }

    for (const auto& chunk : chunks)
    {
        std::string_view sv{chunk};
        RC::StringType wide = RC::ensure_str(chunk);
        try { (void)RC::to_wstring(sv); } catch (const std::exception&) {}
        try { (void)RC::to_wstring(chunk); } catch (const std::exception&) {}
        try { (void)RC::utf8_to_wpath(chunk); } catch (const std::exception&) {}
        try { (void)RC::to_string(std::u16string_view{wide}); } catch (const std::exception&) {}
        try { (void)RC::to_utf8_string(wide); } catch (const std::exception&) {}
        try { (void)RC::normalize_path_for_lua(std::filesystem::path{chunk}); } catch (const std::exception&) {}
        (void)RC::to_u16string(sv);
        (void)RC::to_lower_case(std::string_view{chunk});
        // (to_lower_case<char16_t> is not called: libstdc++ has no ctype<char16_t> facet, so on Linux it
        //  throws std::bad_cast for every input; on Windows UE4SS uses wchar_t.)
        (void)RC::to_generic_string(chunk);
        if (!chunk.empty())
        {
            const char delim = chunk[0];
            (void)RC::explode_by_occurrence(chunk, delim);
            (void)RC::explode_by_occurrence(wide, delim);
            (void)RC::explode_by_occurrence(wide, delim, static_cast<int32_t>(chunk.size() % 4));
            (void)RC::explode_by_occurrence(wide, wide[0], static_cast<int32_t>(chunk.size() % 3) - 1);
            (void)RC::explode_by_occurrence(wide, wide[0], RC::ExplodeType::FromStart);
            (void)RC::explode_by_occurrence(wide, wide[0], RC::ExplodeType::FromEnd);
        }
        (void)RC::explode_by_occurrence_with_quotes(wide);
        (void)RC::explode_by_occurrence_with_quotes(wide, u',');
        for (const auto& other : chunks)
        {
            RC::StringType other_wide = RC::ensure_str(other);
            (void)RC::String::iequal(std::u16string_view{wide}, std::u16string_view{other_wide});
            (void)RC::String::iequal(wide, other_wide.c_str());
        }
    }
    return 0;
}

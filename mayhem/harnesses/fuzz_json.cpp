// Fuzzes RC::JSON::Parser::parse — UE4SS's hand-written JSON reader (deps/first/JSON) on top of the
// ParserBase tokenizer — then re-serializes the parsed tree, both compact and formatted.
#include <JSON/JSON.hpp>
#include <JSON/Parser/Parser.hpp>

#include <cstddef>
#include <cstdint>
#include <exception>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    RC::StringType input;
    input.reserve(size);
    for (size_t i = 0; i < size; ++i) input.push_back(static_cast<RC::CharType>(data[i]));
    try
    {
        auto object = RC::JSON::Parser::parse(input);
        if (object)
        {
            (void)object->serialize();
            int32_t indent = 0;
            (void)object->serialize(RC::JSON::ShouldFormat::Yes, &indent);
        }
    }
    catch (const std::exception&)
    {
        // malformed json: the parser reports it by throwing
    }
    return 0;
}

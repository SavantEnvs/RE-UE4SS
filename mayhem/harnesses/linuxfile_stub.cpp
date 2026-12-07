// Upstream declares RC::File::LinuxFile but never implements it (File/src has only WinFile.cpp, which
// is Win32-only). Ini.cpp and JSON/Parser.cpp reference it from their parse(const File::Handle&)
// overloads, which the harnesses never call (they parse in-memory text, as UE4SS does after reading the
// file). These definitions only satisfy the linker (and emit LinuxFile's vtable/typeinfo, which UBSan's
// vptr check needs); reaching any of them aborts.
#include <File/File.hpp>
#include <cstdlib>
namespace RC::File
{
    auto LinuxFile::is_valid() noexcept -> bool { std::abort(); }
    auto LinuxFile::invalidate_file() noexcept -> void { std::abort(); }
    auto LinuxFile::delete_file() -> void { std::abort(); }
    auto LinuxFile::get_raw_handle() noexcept -> void* { std::abort(); }
    auto LinuxFile::get_file_path() const noexcept -> const std::filesystem::path& { std::abort(); }
    auto LinuxFile::set_serialization_output_file(const std::filesystem::path&) noexcept -> void { std::abort(); }
    auto LinuxFile::serialize_identifying_properties() -> void { std::abort(); }
    auto LinuxFile::deserialize_identifying_properties() -> void { std::abort(); }
    auto LinuxFile::is_deserialized_and_live_equal() -> bool { std::abort(); }
    auto LinuxFile::invalidate_serialization() -> void { std::abort(); }
    auto LinuxFile::serialize_item(const GenericItemData&, bool) -> void { std::abort(); }
    auto LinuxFile::get_serialized_item(size_t, bool) -> void* { std::abort(); }
    auto LinuxFile::close_current_file() -> void { std::abort(); }
    auto LinuxFile::write_string_to_file(StringViewType) -> void { std::abort(); }
    auto LinuxFile::is_same_as(LinuxFile&) -> bool { std::abort(); }
    auto LinuxFile::read_all() const -> StringType { std::abort(); }
    auto LinuxFile::memory_map() -> std::span<uint8_t> { std::abort(); }
} // namespace RC::File

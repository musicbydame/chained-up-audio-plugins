#pragma once

#include <filesystem>

#if defined(__APPLE__)
 #include <cerrno>
 #include <copyfile.h>
#endif

namespace cua {

// Two DAW instances can choose the same name. On macOS libc++ may check
// existence separately from copying, so request exclusivity from the OS.
inline bool copyNewFile(const std::filesystem::path& src, const std::filesystem::path& dest, std::error_code& ec) {
#if defined(__APPLE__)
    if (::copyfile(src.c_str(), dest.c_str(), nullptr, COPYFILE_DATA | COPYFILE_EXCL) == 0) {
        ec.clear();
        return true;
    }
    ec = { errno, std::generic_category() };
    return false;
#else
    return std::filesystem::copy_file(src, dest, std::filesystem::copy_options::none, ec);
#endif
}

} // namespace cua

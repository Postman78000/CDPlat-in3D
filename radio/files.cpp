#include "files.h"

#include <fstream>
#include <iterator>
#include <system_error>

namespace fs = std::filesystem;

namespace webradio {

bool readFile(const fs::path& path, std::string& content) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    content.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return !in.bad();
}

bool writeFileAtomic(const fs::path& path, const std::string& content) {
    std::error_code code;
    fs::create_directories(path.parent_path(), code);
    fs::path temporary = path;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        out.flush();
        if (!out) {
            return false;
        }
    }
    // Remplace la cible, y compris sous Windows
    fs::rename(temporary, path, code);
    if (code) {
        fs::remove(temporary, code);
        return false;
    }
    return true;
}

} // namespace webradio

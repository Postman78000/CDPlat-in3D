#include "local_cover.h"

#include <taglib/fileref.h>
#include <taglib/tfile.h>
#include <taglib/tpropertymap.h>
#include <taglib/tvariant.h>

// Copie privée du décodeur : le plugin 3D et les tests définissent déjà la leur
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#endif
#include <stb_image.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>
#include <system_error>

namespace fs = std::filesystem;

namespace cdpusb {

namespace {

constexpr size_t kMaxFolderEntries = 400;
constexpr size_t kMaxFolderProbes = 24;

std::string lowerAscii(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

bool readSmallFile(const fs::path& path, std::vector<uint8_t>& out) {
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || size == 0 || size > kMaxCoverBytes) {
        return false;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    out.resize(static_cast<size_t>(size));
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    return static_cast<size_t>(in.gcount()) == out.size();
}

// Moyenne des pixels de la boîte source de chaque pixel de destination
std::shared_ptr<CoverImage> reduce(const uint8_t* rgba, int width, int height) {
    auto image = std::make_shared<CoverImage>();
    const double scale = std::min(1.0, static_cast<double>(kCoverSide) / std::max(width, height));
    const int w = std::max(1, static_cast<int>(std::lround(width * scale)));
    const int h = std::max(1, static_cast<int>(std::lround(height * scale)));
    image->width = w;
    image->height = h;
    image->rgba.resize(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        const int y0 = static_cast<int>(static_cast<int64_t>(y) * height / h);
        const int y1 = std::max(y0 + 1, static_cast<int>(static_cast<int64_t>(y + 1) * height / h));
        for (int x = 0; x < w; ++x) {
            const int x0 = static_cast<int>(static_cast<int64_t>(x) * width / w);
            const int x1 = std::max(x0 + 1, static_cast<int>(static_cast<int64_t>(x + 1) * width / w));
            uint64_t sum[4] = {0, 0, 0, 0};
            for (int sy = y0; sy < y1; ++sy) {
                for (int sx = x0; sx < x1; ++sx) {
                    const uint8_t* p = rgba + (static_cast<size_t>(sy) * width + sx) * 4;
                    for (int c = 0; c < 4; ++c) {
                        sum[c] += p[c];
                    }
                }
            }
            const uint64_t count = static_cast<uint64_t>(y1 - y0) * (x1 - x0);
            uint8_t* out = &image->rgba[(static_cast<size_t>(y) * w + x) * 4];
            for (int c = 0; c < 4; ++c) {
                out[c] = static_cast<uint8_t>((sum[c] + count / 2) / count);
            }
        }
    }
    return image;
}

bool nameWanted(const std::string& stem, int& rank) {
    static const char* const kNames[] = {"cover", "folder", "front", "album"};
    for (int i = 0; i < 4; ++i) {
        if (stem == kNames[i]) {
            rank = i;
            return true;
        }
    }
    if (stem.rfind("albumart", 0) == 0) {
        rank = 4;
        return true;
    }
    return false;
}

bool imageExtension(const std::string& ext) {
    return ext == ".jpg" || ext == ".jpeg" || ext == ".png";
}

bool discFolder(const std::string& name) {
    const std::string n = lowerAscii(name);
    size_t i = 0;
    for (const char* word : {"disc", "disk", "cd"}) {
        const std::string w = word;
        if (n.rfind(w, 0) == 0) {
            i = w.size();
            break;
        }
    }
    if (i == 0) {
        return false;
    }
    while (i < n.size() && (n[i] == ' ' || n[i] == '_' || n[i] == '-')) {
        ++i;
    }
    return i < n.size() && std::all_of(n.begin() + static_cast<std::ptrdiff_t>(i), n.end(),
                                       [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
}

} // namespace

std::shared_ptr<const CoverImage> decodeCover(const uint8_t* data, size_t size) {
    if (!data || size == 0 || size > kMaxCoverBytes) {
        return nullptr;
    }
    int width = 0, height = 0, channels = 0;
    const int length = static_cast<int>(size);
    // Dimensions vérifiées avant le décodage (ENF-16)
    if (!stbi_info_from_memory(data, length, &width, &height, &channels) || width <= 0 || height <= 0 ||
        width > kMaxCoverSide || height > kMaxCoverSide ||
        static_cast<int64_t>(width) * height > 40'000'000) {
        return nullptr;
    }
    stbi_uc* pixels = stbi_load_from_memory(data, length, &width, &height, &channels, 4);
    if (!pixels) {
        return nullptr;
    }
    std::shared_ptr<const CoverImage> image = reduce(pixels, width, height);
    stbi_image_free(pixels);
    return image;
}

std::vector<uint8_t> embeddedPicture(const fs::path& file) {
    try {
        const TagLib::FileRef ref(file.c_str(), false);
        if (ref.isNull() || !ref.file()) {
            return {};
        }
        // Copié tout de suite : selon la version de TagLib, value<T>() rend une copie
        const auto pictures = ref.file()->complexProperties("PICTURE");
        std::vector<uint8_t> chosen;
        for (const auto& picture : pictures) {
            const auto data = picture.find("data");
            if (data == picture.end() || data->second.type() != TagLib::Variant::ByteVector) {
                continue;
            }
            const TagLib::ByteVector bytes = data->second.value<TagLib::ByteVector>();
            if (bytes.isEmpty() || bytes.size() > kMaxCoverBytes) {
                continue;
            }
            const auto type = picture.find("pictureType");
            const bool front = type != picture.end() && type->second.type() == TagLib::Variant::String &&
                               type->second.value<TagLib::String>() == "Front Cover";
            if (front || chosen.empty()) {
                chosen.assign(bytes.begin(), bytes.end());
            }
            if (front) {
                break;
            }
        }
        return chosen;
    } catch (...) {
        return {};
    }
}

fs::path folderImage(const fs::path& directory) {
    std::error_code ec;
    fs::path best;
    int bestRank = 99;
    struct Candidate {
        fs::path path;
        uintmax_t size;
    };
    std::vector<Candidate> others;
    size_t seen = 0;
    for (fs::directory_iterator it(directory, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end && seen < kMaxFolderEntries; it.increment(ec), ++seen) {
        std::error_code entryError;
        if (!it->is_regular_file(entryError) || entryError) {
            continue;
        }
        const std::string ext = lowerAscii(it->path().extension().string());
        if (!imageExtension(ext)) {
            continue;
        }
        const std::string stem = lowerAscii(it->path().stem().string());
        int rank = 0;
        if (nameWanted(stem, rank)) {
            if (rank < bestRank) {
                bestRank = rank;
                best = it->path();
            }
        } else {
            const auto size = it->file_size(entryError);
            if (!entryError && size > 0 && size <= kMaxCoverBytes) {
                others.push_back({it->path(), size});
            }
        }
    }
    if (!best.empty()) {
        return best;
    }
    // La plus grande image à peu près carrée
    std::sort(others.begin(), others.end(), [](const Candidate& a, const Candidate& b) {
        return a.size != b.size ? a.size > b.size : a.path < b.path;
    });
    for (size_t i = 0; i < others.size() && i < kMaxFolderProbes; ++i) {
        std::vector<uint8_t> bytes;
        int width = 0, height = 0, channels = 0;
        if (readSmallFile(others[i].path, bytes) &&
            stbi_info_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels) &&
            width > 0 && height > 0) {
            const double ratio = static_cast<double>(width) / height;
            if (ratio >= 0.8 && ratio <= 1.25) {
                return others[i].path;
            }
        }
    }
    return {};
}

std::shared_ptr<const CoverImage> loadLocalCover(const fs::path& trackFile) {
    const std::vector<uint8_t> embedded = embeddedPicture(trackFile);
    if (!embedded.empty()) {
        if (auto image = decodeCover(embedded.data(), embedded.size())) {
            return image;
        }
    }
    fs::path directory = trackFile.parent_path();
    if (discFolder(directory.filename().string()) && !directory.parent_path().empty()) {
        // Un dossier de disque : l'image de l'album est au-dessus, mais celle du disque prime
        const fs::path own = folderImage(directory);
        if (!own.empty()) {
            std::vector<uint8_t> bytes;
            if (readSmallFile(own, bytes)) {
                if (auto image = decodeCover(bytes.data(), bytes.size())) {
                    return image;
                }
            }
        }
        directory = directory.parent_path();
    }
    const fs::path image = folderImage(directory);
    std::vector<uint8_t> bytes;
    if (!image.empty() && readSmallFile(image, bytes)) {
        return decodeCover(bytes.data(), bytes.size());
    }
    return nullptr;
}

// ------------------------------------------------------------------ chargeur
CoverLoader::CoverLoader() : state_(std::make_shared<State>()) {
    std::thread(&CoverLoader::work, state_).detach();
}

CoverLoader::~CoverLoader() {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->stop = true;
        state_->pending.reset();
    }
    state_->wake.notify_all();
}

void CoverLoader::request(fs::path trackFile) {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->pending = std::move(trackFile);
        ++state_->generation;
        state_->done.reset();
    }
    state_->wake.notify_all();
}

std::optional<CoverLoader::Result> CoverLoader::take() {
    std::lock_guard<std::mutex> lock(state_->mutex);
    std::optional<Result> out;
    out.swap(state_->done);
    return out;
}

void CoverLoader::work(std::shared_ptr<State> state) {
    std::unique_lock<std::mutex> lock(state->mutex);
    for (;;) {
        state->wake.wait(lock, [&] { return state->stop || state->pending.has_value(); });
        if (state->stop) {
            return;
        }
        const fs::path file = *state->pending;
        const uint64_t generation = state->generation;
        state->pending.reset();
        lock.unlock();
        Result result;
        result.image = loadLocalCover(file);
        result.found = result.image != nullptr;
        lock.lock();
        // Une demande plus récente rend ce résultat caduc
        if (!state->stop && generation == state->generation) {
            state->done = std::move(result);
        }
    }
}

} // namespace cdpusb

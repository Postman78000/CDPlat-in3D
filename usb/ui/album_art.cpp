#include "album_art.h"

#include "local_cover.h"
#include "plugins/common/cover_art_service.h"
#include "plugins/common/online/cover_index.h"
#include "usb/cover/image_reduce.h"

#include <algorithm>
#include <thread>

namespace fs = std::filesystem;

namespace cdpusb {

AlbumArtLoader::AlbumArtLoader(fs::path cacheDir, int side) : state_(std::make_shared<State>()) {
    state_->cacheDir = std::move(cacheDir);
    state_->side = side;
    std::thread(&AlbumArtLoader::work, state_).detach();
}

AlbumArtLoader::~AlbumArtLoader() {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->stop = true;
        state_->pending.clear();
    }
    state_->wake.notify_all();
}

void AlbumArtLoader::request(Request request) {
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        const bool waiting = std::any_of(state_->pending.begin(), state_->pending.end(),
                                         [&](const Request& r) { return r.albumKey == request.albumKey; });
        if (waiting) {
            return;
        }
        state_->pending.push_back(std::move(request));
    }
    state_->wake.notify_all();
}

void AlbumArtLoader::keepOnly(const std::unordered_set<std::string>& albumKeys) {
    std::lock_guard<std::mutex> lock(state_->mutex);
    state_->pending.erase(std::remove_if(state_->pending.begin(), state_->pending.end(),
                                         [&](const Request& r) { return albumKeys.count(r.albumKey) == 0; }),
                          state_->pending.end());
}

std::vector<AlbumArtLoader::Result> AlbumArtLoader::take() {
    std::lock_guard<std::mutex> lock(state_->mutex);
    std::vector<Result> results;
    results.swap(state_->done);
    return results;
}

std::shared_ptr<const CoverImage> AlbumArtLoader::load(const State& state, const Request& request) {
    if (!request.firstTrack.empty()) {
        if (auto image = loadLocalCover(request.firstTrack)) {
            return image;
        }
    }
    if (request.coverKey.empty()) {
        return nullptr;
    }
    const cdp::CoverIndex index(state.cacheDir / "cover_index.json");
    const std::string name = index.lookup(request.coverKey);
    if (name.empty()) {
        return nullptr;
    }
    std::string bytes =
        cdpui::CoverArtService::loadCachedCover(state.cacheDir / coverVariantName(name, coverSideFor(state.side)));
    if (bytes.empty()) {
        bytes = cdpui::CoverArtService::loadCachedCover(state.cacheDir / name);
    }
    if (bytes.empty()) {
        return nullptr;
    }
    return decodeCover(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
}

void AlbumArtLoader::work(std::shared_ptr<State> state) {
    for (;;) {
        Request request;
        {
            std::unique_lock<std::mutex> lock(state->mutex);
            state->wake.wait(lock, [&] { return state->stop || !state->pending.empty(); });
            if (state->stop) {
                return;
            }
            request = std::move(state->pending.front());
            state->pending.pop_front();
        }
        Result result{request.albumKey, load(*state, request)};
        std::lock_guard<std::mutex> lock(state->mutex);
        if (state->stop) {
            return;
        }
        state->done.push_back(std::move(result));
    }
}

} // namespace cdpusb

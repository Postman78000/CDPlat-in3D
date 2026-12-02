#include "scanner.h"

#include "core/platform.h"
#include "core/platform_paths.h"
#include "formats.h"
#include "usb/io/native_path.h"
#include "metadata_resolver.h"
#include "tag_reader.h"
#include "text.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <map>
#include <set>
#include <unordered_map>

#if CDP_OS_WINDOWS
  #include <windows.h>
#endif

namespace cdpusb {

namespace fs = std::filesystem;

namespace {

std::string lower(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

bool hiddenByName(const std::string& name) {
    if (name.empty() || name[0] == '.') {          // cachés, « ._* » de macOS, « .Trash-* »
        return true;
    }
    const std::string key = lower(name);
    return key == "system volume information" || key == "$recycle.bin";
}

bool hiddenBySystem(const fs::path& path) {
#if CDP_OS_WINDOWS
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0;
#else
    (void)path;
    return false;
#endif
}

int64_t fileTime(const fs::directory_entry& entry) {
    std::error_code ec;
    const auto time = entry.last_write_time(ec);
    return ec ? 0 : static_cast<int64_t>(time.time_since_epoch().count());
}

bool sameField(const TextField& a, const TextField& b) {
    return a.value == b.value && a.source == b.source && a.confidence == b.confidence;
}
bool sameField(const NumberField& a, const NumberField& b) {
    return a.value == b.value && a.source == b.source && a.confidence == b.confidence;
}
bool sameMeta(const ResolvedTrack& a, const ResolvedTrack& b) {
    return a.relPath == b.relPath && a.albumDir == b.albumDir && a.duration == b.duration &&
           sameField(a.albumArtist, b.albumArtist) && sameField(a.artist, b.artist) &&
           sameField(a.album, b.album) && sameField(a.title, b.title) &&
           sameField(a.genre, b.genre) && sameField(a.track, b.track) &&
           sameField(a.disc, b.disc) && sameField(a.year, b.year);
}

// Exécute `task(i)` pour i dans [0, count) sur au plus `workers` fils
template <typename Task>
void parallelFor(size_t count, int workers, const std::atomic<bool>& cancel, Task task) {
    const size_t threads = std::min<size_t>(static_cast<size_t>(std::max(workers, 1)), count);
    std::atomic<size_t> next{0};
    const auto work = [&] {
        for (;;) {
            const size_t i = next.fetch_add(1);
            if (i >= count || cancel) {
                return;
            }
            task(i);
        }
    };
    if (threads <= 1) {
        work();
        return;
    }
    std::vector<std::thread> pool;
    for (size_t t = 1; t < threads; ++t) {
        pool.emplace_back(work);
    }
    work();
    for (std::thread& thread : pool) {
        thread.join();
    }
}

struct FileState {
    std::string relPath;
    int64_t size{0};
    int64_t mtime{0};
    TrackStatus status{TrackStatus::Ok};
    RawTags raw;
    bool changed{false};    // à écrire dans le Store
};

class Walk {
public:
    Walk(Store* store, const ScanOptions& options, const ScanCallbacks& callbacks,
         const std::atomic<bool>& cancel)
        : store_(store), options_(options), callbacks_(callbacks), cancel_(cancel) {}

    ScanStats run() {
        std::error_code ec;
        const fs::path root = nativePath(options_.root);
        if (!fs::is_directory(root, ec)) {
            stats_.failed = true;
            finish();
            return stats_;
        }
        rootCanonical_ = plainPath(fs::weakly_canonical(root, ec));
        if (store_) {
            for (IndexedTrack& track : store_->loadKey(options_.keyId)) {
                const std::string path = track.relPath;
                known_.emplace(path, std::move(track));
            }
        }
        visited_.insert(rootCanonical_.generic_u8string());
        if (!options_.firstDir.empty()) {
            // Le dossier de la dernière piste écoutée, puis le reste
            processFirst(options_.firstDir);
        }
        walk(std::string(), 0);
        if (!cancel_) {
            std::vector<std::string> gone;
            for (const auto& [path, track] : known_) {
                (void)track;
                if (!seen_.count(path)) {
                    gone.push_back(path);
                }
            }
            if (!gone.empty()) {
                stats_.removed = gone.size();
                if (store_) {
                    store_->removeTracks(options_.keyId, gone);
                }
                if (callbacks_.onRemoved) {
                    callbacks_.onRemoved(gone);
                }
            }
        }
        stats_.cancelled = cancel_;
        finish();
        return stats_;
    }

private:
    void finish() {
        if (callbacks_.onFinished) {
            callbacks_.onFinished(stats_);
        }
    }

    fs::path absolute(const std::string& relDir) const {
        fs::path path = options_.root;
        if (!relDir.empty()) {
            path /= cdp::pathFromUtf8(relDir);
        }
        // Le préfixe des chemins longs exige des « \ » seulement
        return nativePath(path.make_preferred());
    }

    // Les fichiers de ce dossier sont lus tout de suite ; ses sous-dossiers, et les
    // autres dossiers, le sont ensuite
    void processFirst(const std::string& relDir) {
        std::vector<std::string> parts;
        size_t begin = 0;
        while (begin <= relDir.size()) {
            const size_t end = relDir.find('/', begin);
            const size_t stop = end == std::string::npos ? relDir.size() : end;
            if (stop > begin) {
                parts.push_back(relDir.substr(begin, stop - begin));
            }
            if (end == std::string::npos) {
                break;
            }
            begin = end + 1;
        }
        if (parts.empty() || static_cast<int>(parts.size()) > options_.maxDepth) {
            return;
        }
        std::error_code ec;
        const std::string wanted = [&] {
            std::string joined;
            for (const std::string& part : parts) {
                joined += (joined.empty() ? "" : "/") + part;
            }
            return joined;
        }();
        if (!fs::is_directory(absolute(wanted), ec) || !acceptDirectory(absolute(wanted), true)) {
            return;
        }
        processFiles(wanted);
        firstDone_.insert(wanted);
    }

    // Dossier accepté : à l'intérieur de la racine et pas déjà parcouru
    bool acceptDirectory(const fs::path& path, bool ignoreVisited) {
        std::error_code ec;
        const fs::path canonical = plainPath(fs::weakly_canonical(path, ec));
        if (ec) {
            ++stats_.skipped;
            return false;
        }
        const fs::path relative = canonical.lexically_relative(rootCanonical_);
        if (relative.empty() || *relative.begin() == "..") {
            ++stats_.skipped;                  // sort de la racine
            return false;
        }
        const std::string key = canonical.generic_u8string();
        if (visited_.count(key) && !ignoreVisited) {
            ++stats_.skipped;                  // déjà parcouru (lien en boucle)
            return false;
        }
        visited_.insert(key);
        return true;
    }

    void walk(const std::string& relDir, int depth) {
        if (cancel_) {
            return;
        }
        if (!firstDone_.count(relDir)) {
            processFiles(relDir);
        }
        if (depth >= options_.maxDepth) {
            std::error_code ec;
            for (fs::directory_iterator it(absolute(relDir), fs::directory_options::skip_permission_denied, ec), end;
                 !ec && it != end; it.increment(ec)) {
                if (it->is_directory(ec) && !hiddenByName(it->path().filename().u8string())) {
                    ++stats_.skipped;          // trop profond
                }
            }
            return;
        }
        std::vector<std::string> folders;
        std::error_code ec;
        for (fs::directory_iterator it(absolute(relDir), fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            if (cancel_) {
                return;
            }
            std::error_code entryError;
            const std::string name = it->path().filename().u8string();
            if (hiddenByName(name) || !it->is_directory(entryError) || entryError ||
                hiddenBySystem(it->path())) {
                continue;
            }
            folders.push_back(name);
        }
        std::sort(folders.begin(), folders.end(), [](const std::string& a, const std::string& b) {
            return naturalCompare(foldKey(a), foldKey(b)) < 0;
        });
        for (const std::string& name : folders) {
            if (cancel_) {
                return;
            }
            const std::string child = relDir.empty() ? name : relDir + "/" + name;
            const bool already = firstDone_.count(child) > 0;
            if (!already && !acceptDirectory(absolute(child), false)) {
                continue;
            }
            walk(child, depth + 1);
        }
    }

    void processFiles(const std::string& relDir) {
        ++stats_.folders;
        struct Candidate {
            std::string relPath;
            fs::path path;
            int64_t size;
            int64_t mtime;
        };
        std::vector<Candidate> candidates;
        std::error_code ec;
        const fs::path dir = absolute(relDir);
        for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            if (cancel_) {
                return;
            }
            std::error_code entryError;
            const std::string name = it->path().filename().u8string();
            if (hiddenByName(name) || !isSupportedAudioFile(it->path()) ||
                !it->is_regular_file(entryError) || entryError || hiddenBySystem(it->path())) {
                continue;
            }
            if (it->is_symlink(entryError)) {
                // Un lien qui sort de la racine n'est pas suivi
                const fs::path target = plainPath(fs::weakly_canonical(it->path(), entryError));
                const fs::path relative = target.lexically_relative(rootCanonical_);
                if (entryError || relative.empty() || *relative.begin() == "..") {
                    ++stats_.skipped;
                    continue;
                }
            }
            Candidate candidate;
            candidate.relPath = relDir.empty() ? name : relDir + "/" + name;
            candidate.path = it->path();
            std::error_code sizeError;
            candidate.size = static_cast<int64_t>(it->file_size(sizeError));
            candidate.mtime = fileTime(*it);
            if (sizeError) {
                continue;
            }
            candidates.push_back(std::move(candidate));
        }
        if (candidates.empty()) {
            return;
        }
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            return a.relPath < b.relPath;
        });

        std::vector<FileState> states(candidates.size());
        std::vector<size_t> toRead;
        for (size_t i = 0; i < candidates.size(); ++i) {
            FileState& state = states[i];
            state.relPath = candidates[i].relPath;
            state.size = candidates[i].size;
            state.mtime = candidates[i].mtime;
            seen_.insert(state.relPath);
            const auto known = known_.find(state.relPath);
            if (known != known_.end() && known->second.size == state.size &&
                known->second.mtime == state.mtime) {
                state.raw = known->second.raw;
                state.status = known->second.status;
                ++stats_.reused;
            } else {
                toRead.push_back(i);
            }
        }
        stats_.files += candidates.size();
        std::atomic<size_t> reads{0};
        parallelFor(toRead.size(), options_.workers, cancel_, [&](size_t k) {
            const size_t i = toRead[k];
            RawTags raw;
            readTags(nativePath(candidates[i].path), raw);   // échec : pas d'étiquettes
            states[i].raw = std::move(raw);
            states[i].changed = true;
            ++reads;
        });
        stats_.tagReads += reads;
        if (cancel_) {
            return;
        }
        const std::string albumDir = albumDirOf(relDir);
        auto& group = groups_[albumDir];
        // Les fichiers de ce dossier remplacent ceux déjà connus de ce dossier
        for (auto it = group.begin(); it != group.end();) {
            it = parentDir(it->first) == relDir ? group.erase(it) : std::next(it);
        }
        for (FileState& state : states) {
            group[state.relPath] = std::move(state);
        }
        publish(albumDir);
        if (callbacks_.onProgress) {
            callbacks_.onProgress(stats_.files);
        }
    }

    // Résout tout l'album (ses dossiers de disque compris) et publie le lot
    void publish(const std::string& albumDir) {
        const auto found = groups_.find(albumDir);
        if (found == groups_.end() || found->second.empty()) {
            return;
        }
        std::vector<ResolverFile> files;
        std::vector<FileState*> states;
        for (auto& [path, state] : found->second) {
            files.push_back({path, state.raw});
            states.push_back(&state);
        }
        const std::vector<ResolvedTrack> resolved = resolveTracks(options_.keyLabel, files);
        std::vector<IndexedTrack> batch;
        std::vector<IndexedTrack> toWrite;
        for (size_t i = 0; i < resolved.size(); ++i) {
            IndexedTrack track;
            track.relPath = states[i]->relPath;
            track.size = states[i]->size;
            track.mtime = states[i]->mtime;
            track.status = states[i]->status;
            track.raw = states[i]->raw;
            track.meta = resolved[i];
            const auto known = known_.find(track.relPath);
            const bool same = known != known_.end() && !states[i]->changed &&
                              sameMeta(known->second.meta, track.meta) &&
                              known->second.status == track.status;
            if (!same) {
                toWrite.push_back(track);
            }
            batch.push_back(std::move(track));
        }
        if (store_ && !toWrite.empty()) {
            store_->upsertTracks(options_.keyId, toWrite);
        }
        for (const IndexedTrack& track : toWrite) {
            known_[track.relPath] = track;
        }
        if (callbacks_.onTracks) {
            callbacks_.onTracks(batch);
        }
    }

    Store* store_;
    const ScanOptions& options_;
    const ScanCallbacks& callbacks_;
    const std::atomic<bool>& cancel_;
    ScanStats stats_;
    fs::path rootCanonical_;
    std::unordered_map<std::string, IndexedTrack> known_;
    std::set<std::string> seen_;
    std::set<std::string> visited_;
    std::set<std::string> firstDone_;
    std::map<std::string, std::map<std::string, FileState>> groups_;
};

} // namespace

LibraryScanner::LibraryScanner(Store* store) : store_(store) {}

LibraryScanner::~LibraryScanner() {
    stop();
}

ScanStats LibraryScanner::run(const ScanOptions& options, const ScanCallbacks& callbacks) {
    return Walk(store_, options, callbacks, cancel_).run();
}

void LibraryScanner::start(ScanOptions options, ScanCallbacks callbacks) {
    stop();
    cancel_ = false;
    auto job = std::make_shared<Job>();
    job->options = std::move(options);
    // Un scan abandonné ne rappelle plus rien : ses rappels peuvent viser des objets détruits
    // (pointeur nu : le Job possède ces rappels, un shared_ptr ferait une boucle)
    Job* const owner = job.get();
    const auto guarded = [owner](auto&& call) {
        return [owner, call = std::forward<decltype(call)>(call)](auto&&... arguments) {
            if (!owner->abandoned) {
                call(std::forward<decltype(arguments)>(arguments)...);
            }
        };
    };
    if (callbacks.onTracks) job->callbacks.onTracks = guarded(std::move(callbacks.onTracks));
    if (callbacks.onRemoved) job->callbacks.onRemoved = guarded(std::move(callbacks.onRemoved));
    if (callbacks.onProgress) job->callbacks.onProgress = guarded(std::move(callbacks.onProgress));
    if (callbacks.onFinished) job->callbacks.onFinished = guarded(std::move(callbacks.onFinished));
    job_ = job;
    Store* store = store_;
    job->thread = std::thread([job, store] {
        const ScanStats result = Walk(store, job->options, job->callbacks, job->cancel).run();
        {
            std::lock_guard<std::mutex> lock(job->mutex);
            job->stats = result;
        }
        job->running = false;
    });
}

void LibraryScanner::cancel() {
    cancel_ = true;
    if (job_) {
        job_->cancel = true;
    }
}

bool LibraryScanner::running() const {
    return job_ && job_->running;
}

bool LibraryScanner::wait(int timeoutMs) {
    const auto job = job_;
    if (!job) {
        return true;
    }
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (job->running) {
        if (timeoutMs > 0 && std::chrono::steady_clock::now() >= end) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (job->thread.joinable() && !job->abandoned) {
        job->thread.join();
    }
    return true;
}

bool LibraryScanner::stop(int timeoutMs) {
    cancel();
    if (!job_) {
        return true;
    }
    const bool clean = wait(std::max(timeoutMs, 1));
    if (!clean) {
        job_->abandoned = true;      // le fil se terminera seul quand le système le libérera
        if (job_->thread.joinable()) {
            job_->thread.detach();
        }
    }
    return clean;
}

ScanStats LibraryScanner::stats() const {
    if (!job_) {
        return ScanStats();
    }
    std::lock_guard<std::mutex> lock(job_->mutex);
    return job_->stats;
}

} // namespace cdpusb

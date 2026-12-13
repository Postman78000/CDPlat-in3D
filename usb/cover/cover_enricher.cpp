#include "cover_enricher.h"

#include "mb_search.h"
#include "plugins/common/online/cover_index.h"

namespace cdpusb {

CoverEnricher::CoverEnricher(Store* store) : store_(store) {
    refreshCounts();
}

void CoverEnricher::refreshCounts() {
    if (!store_) {
        return;
    }
    const CoverJobCounts counts = store_->coverJobCounts();
    total_ = counts.total;
    done_ = counts.done;
}

CoverAlbum CoverEnricher::toAlbum(const CoverJob& job) const {
    CoverAlbum album;
    album.id = job.id;
    album.artist = job.artist;
    album.album = job.album;
    album.year = job.year;
    album.trackCount = job.trackCount;
    album.titles = job.titles;
    return album;
}

std::vector<CoverAlbum> CoverEnricher::add(const std::vector<CoverAlbum>& albums) {
    std::vector<CoverAlbum> wanted;
    if (!store_) {
        return wanted;
    }
    std::vector<CoverJob> jobs;
    std::unordered_set<std::string> seen;
    for (const CoverAlbum& album : albums) {
        if (album.album.empty() || isUnknownArtist(album.artist)) {
            continue;
        }
        CoverJob job;
        job.id = cdp::coverKey(album.artist, album.album);
        if (!seen.insert(job.id).second) {
            continue;          // deux dossiers du même album : une seule tâche
        }
        job.artist = album.artist;
        job.album = album.album;
        job.year = album.year;
        job.trackCount = album.trackCount;
        job.titles = album.titles;
        jobs.push_back(std::move(job));
    }
    if (jobs.empty()) {
        return wanted;
    }
    store_->addCoverJobs(jobs);
    for (const CoverJob& job : jobs) {
        if (requested_.count(job.id)) {
            continue;
        }
        // Une tâche connue et close n'est pas redemandée : seules les nouveautés partent
        const auto known = store_->coverJob(job.id);
        if (known && known->state != CoverJob::Pending) {
            continue;
        }
        requested_.insert(job.id);
        wanted.push_back(toAlbum(known ? *known : job));
    }
    refreshCounts();
    return wanted;
}

std::vector<CoverAlbum> CoverEnricher::pending() {
    std::vector<CoverAlbum> wanted;
    if (!store_) {
        return wanted;
    }
    for (const CoverJob& job : store_->pendingCoverJobs()) {
        if (requested_.insert(job.id).second) {
            wanted.push_back(toAlbum(job));
        }
    }
    refreshCounts();
    return wanted;
}

bool CoverEnricher::settle(const CoverResult& result) {
    if (!store_ || result.key.empty()) {
        return false;
    }
    if (!result.settled) {
        // Passager : la tâche reste à faire et pourra être redemandée
        if (result.priority == CoverService::kBackgroundPriority) {
            requested_.erase(result.key);
        }
        if (result.outcome == CoverOutcome::Offline) {
            transient_ = true;
        }
        return false;
    }
    const auto job = store_->coverJob(result.key);
    if (!job || job->state != CoverJob::Pending) {
        return false;          // album hors des tâches (pas encore ajouté) ou déjà clos
    }
    const bool found = result.outcome == CoverOutcome::Found;
    store_->finishCoverJob(result.key, found ? CoverJob::Found : CoverJob::None, result.cacheName,
                           result.mbTitle, result.mbYear);
    requested_.erase(result.key);
    refreshCounts();
    return true;
}

void CoverEnricher::forgetRequests() {
    requested_.clear();
}

// ---------------------------------------------------------------- sur un fil

AsyncEnricher::AsyncEnricher(Store* store, Send send) : enricher_(store), send_(std::move(send)) {
    publish();
    worker_ = std::thread(&AsyncEnricher::run, this);
}

AsyncEnricher::~AsyncEnricher() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void AsyncEnricher::post(std::function<void(CoverEnricher&)> task) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        tasks_.push_back(std::move(task));
    }
    wake_.notify_all();
}

void AsyncEnricher::publish() {
    total_ = enricher_.total();
    done_ = enricher_.done();
}

void AsyncEnricher::run() {
    for (;;) {
        std::function<void(CoverEnricher&)> task;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            busy_ = false;
            idle_.notify_all();
            wake_.wait(lock, [this] { return stopping_ || !tasks_.empty(); });
            if (stopping_) {
                return;
            }
            task = std::move(tasks_.front());
            tasks_.pop_front();
            busy_ = true;
        }
        task(enricher_);
        publish();
    }
}

void AsyncEnricher::add(std::vector<CoverAlbum> albums) {
    post([this, albums = std::move(albums)](CoverEnricher& e) {
        std::vector<CoverAlbum> wanted = e.add(albums);
        if (!wanted.empty() && send_) {
            send_(std::move(wanted));
        }
    });
}

void AsyncEnricher::resume() {
    post([this](CoverEnricher& e) {
        std::vector<CoverAlbum> wanted = e.pending();
        if (!wanted.empty() && send_) {
            send_(std::move(wanted));
        }
    });
}

void AsyncEnricher::restart() {
    post([](CoverEnricher& e) { e.forgetRequests(); });
    resume();
}

void AsyncEnricher::retryTransient() {
    post([this](CoverEnricher& e) {
        if (!e.hadTransient()) {
            return;
        }
        e.clearTransient();
        std::vector<CoverAlbum> wanted = e.pending();
        if (!wanted.empty() && send_) {
            send_(std::move(wanted));
        }
    });
}

void AsyncEnricher::settle(CoverResult result) {
    result.image.clear();          // inutile ici : seule l'issue compte
    post([result = std::move(result)](CoverEnricher& e) { e.settle(result); });
}

void AsyncEnricher::flush() {
    std::unique_lock<std::mutex> lock(mutex_);
    idle_.wait(lock, [this] { return stopping_ || (tasks_.empty() && !busy_); });
}

} // namespace cdpusb

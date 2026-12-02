#include "buffered_reader.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>

namespace cdpusb {

namespace {

class StreamBackend : public IFileBackend {
public:
    explicit StreamBackend(std::filesystem::path file) : file_(std::move(file)) {}

    bool open(int64_t& size) override {
        in_.open(file_, std::ios::binary);
        if (!in_) {
            return false;
        }
        in_.seekg(0, std::ios::end);
        const std::streamoff end = in_.tellg();
        in_.seekg(0, std::ios::beg);
        size = end < 0 ? -1 : static_cast<int64_t>(end);
        return static_cast<bool>(in_);
    }

    int64_t read(uint8_t* buffer, size_t count) override {
        in_.read(reinterpret_cast<char*>(buffer), static_cast<std::streamsize>(count));
        const std::streamsize got = in_.gcount();
        if (got > 0) {
            return got;
        }
        return in_.eof() ? 0 : -1;
    }

    bool seek(int64_t position) override {
        in_.clear();
        in_.seekg(static_cast<std::streamoff>(position), std::ios::beg);
        return static_cast<bool>(in_);
    }

    void close() override { in_.close(); }

private:
    std::filesystem::path file_;
    std::ifstream in_;
};

constexpr int kSliceMs = 20;   // pas d'attente, pour réagir à l'annulation

} // namespace

std::unique_ptr<IFileBackend> makeFileBackend(const std::filesystem::path& file) {
    return std::make_unique<StreamBackend>(file);
}

// État partagé avec le fil d'E/S, qui peut lui survivre s'il est abandonné
struct BufferedReader::Core {
    std::unique_ptr<IFileBackend> backend;
    IoPolicy policy;
    std::shared_ptr<IoCancel> cancel;

    std::mutex mutex;
    std::condition_variable changed;     // consommateur et fil d'E/S se réveillent par lui
    std::condition_variable finished;

    // Protégés par `mutex`
    bool opened{false};
    bool openFailed{false};
    bool closing{false};
    bool threadDone{false};
    bool inRead{false};                  // le fil d'E/S est dans un appel système
    int64_t size{-1};
    std::deque<std::vector<uint8_t>> blocks;
    size_t head{0};                      // octets déjà pris dans blocks.front()
    size_t queued{0};
    int64_t queueStart{0};               // position fichier du premier octet en file
    int64_t position{0};                 // position du consommateur
    bool eof{false};
    bool error{false};
    bool seekRequested{false};
    int64_t seekTarget{0};
    uint64_t generation{0};
    bool stalled{false};

    bool cancelled() const { return cancel && cancel->cancelled.load(); }

    // Fil d'E/S
    void run() {
        int64_t fileSize = -1;
        const bool ok = backend->open(fileSize);
        {
            std::lock_guard<std::mutex> lock(mutex);
            opened = ok;
            openFailed = !ok;
            size = fileSize;
        }
        changed.notify_all();
        std::vector<uint8_t> buffer(policy.blockBytes);
        while (ok) {
            int64_t target = -1;
            uint64_t generationAtRead = 0;
            {
                std::unique_lock<std::mutex> lock(mutex);
                changed.wait(lock, [&] {
                    return closing || seekRequested ||
                           (!eof && !error && queued < policy.prefetchBytes);
                });
                if (closing) {
                    break;
                }
                if (seekRequested) {
                    target = seekTarget;
                    seekRequested = false;
                }
                generationAtRead = generation;
                inRead = true;
            }
            if (target >= 0 && !backend->seek(target)) {
                std::lock_guard<std::mutex> lock(mutex);
                inRead = false;
                if (generationAtRead == generation) {
                    error = true;
                }
                changed.notify_all();
                continue;
            }
            const int64_t got = target >= 0 && target >= fileSize && fileSize >= 0
                                    ? 0
                                    : backend->read(buffer.data(), buffer.size());
            {
                std::lock_guard<std::mutex> lock(mutex);
                inRead = false;
                if (closing) {
                    break;
                }
                // Un déplacement demandé pendant la lecture rend ces octets inutiles
                if (generationAtRead == generation) {
                    if (got > 0) {
                        blocks.emplace_back(buffer.begin(), buffer.begin() + got);
                        queued += static_cast<size_t>(got);
                    } else if (got == 0) {
                        eof = true;
                    } else {
                        error = true;
                    }
                }
            }
            changed.notify_all();
        }
        backend->close();
        std::lock_guard<std::mutex> lock(mutex);
        threadDone = true;
        finished.notify_all();
    }
};

BufferedReader::BufferedReader(std::unique_ptr<IFileBackend> backend, const IoPolicy& policy,
                               std::shared_ptr<IoCancel> cancel)
    : core_(std::make_shared<Core>()) {
    core_->backend = std::move(backend);
    core_->policy = policy;
    core_->policy.blockBytes = std::max<size_t>(policy.blockBytes, 4096);
    core_->policy.prefetchBytes = std::max(policy.prefetchBytes, core_->policy.blockBytes);
    core_->cancel = std::move(cancel);
    std::thread([core = core_] { core->run(); }).detach();
}

BufferedReader::~BufferedReader() {
    std::unique_lock<std::mutex> lock(core_->mutex);
    core_->closing = true;
    core_->changed.notify_all();
    // Un fil bloqué dans le système n'est pas attendu du tout : il se termine seul, et
    // libère alors le fichier. Sinon il finit tout de suite
    if (!core_->inRead) {
        core_->finished.wait_for(lock, std::chrono::milliseconds(kShutdownWaitMs),
                                 [&] { return core_->threadDone; });
    }
}

bool BufferedReader::open() {
    std::unique_lock<std::mutex> lock(core_->mutex);
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(core_->policy.openTimeoutMs);
    while (!core_->opened && !core_->openFailed) {
        if (core_->cancelled() || core_->closing) {
            return false;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            core_->stalled = true;
            return false;
        }
        core_->changed.wait_for(lock, std::chrono::milliseconds(kSliceMs));
    }
    return core_->opened;
}

int64_t BufferedReader::size() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->size;
}

BufferedReader::Status BufferedReader::read(uint8_t* destination, int size, int& count) {
    count = 0;
    Core& core = *core_;
    std::unique_lock<std::mutex> lock(core.mutex);
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::milliseconds(core.policy.stallTimeoutMs);
    while (core.queued == 0) {
        if (core.cancelled() || core.closing) {
            return Status::Error;
        }
        if (core.eof || (core.size >= 0 && core.position >= core.size && !core.seekRequested)) {
            return Status::Eof;
        }
        if (core.error) {
            return Status::Error;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            core.stalled = true;
            return Status::Stalled;
        }
        core.changed.wait_for(lock, std::chrono::milliseconds(kSliceMs));
    }
    core.stalled = false;
    int copied = 0;
    while (copied < size && !core.blocks.empty()) {
        std::vector<uint8_t>& front = core.blocks.front();
        const size_t available = front.size() - core.head;
        const size_t take = std::min(available, static_cast<size_t>(size - copied));
        std::memcpy(destination + copied, front.data() + core.head, take);
        copied += static_cast<int>(take);
        core.head += take;
        core.queued -= take;
        core.queueStart += static_cast<int64_t>(take);
        core.position += static_cast<int64_t>(take);
        if (core.head == front.size()) {
            core.blocks.pop_front();
            core.head = 0;
        }
    }
    count = copied;
    core.changed.notify_all();      // de la place pour le fil d'E/S
    return Status::Ok;
}

int64_t BufferedReader::seek(int64_t offset, int whence) {
    Core& core = *core_;
    std::lock_guard<std::mutex> lock(core.mutex);
    int64_t target = offset;
    if (whence == 1) {            // SEEK_CUR
        target = core.position + offset;
    } else if (whence == 2) {     // SEEK_END
        if (core.size < 0) {
            return -1;
        }
        target = core.size + offset;
    }
    if (target < 0) {
        return -1;
    }
    const int64_t end = core.queueStart + static_cast<int64_t>(core.queued);
    if (target >= core.queueStart && target <= end && !core.seekRequested) {
        // Dans ce qui est déjà lu : on jette le début de la file
        int64_t drop = target - core.queueStart;
        while (drop > 0 && !core.blocks.empty()) {
            std::vector<uint8_t>& front = core.blocks.front();
            const size_t available = front.size() - core.head;
            const size_t take = static_cast<size_t>(std::min<int64_t>(drop, static_cast<int64_t>(available)));
            core.head += take;
            core.queued -= take;
            core.queueStart += static_cast<int64_t>(take);
            drop -= static_cast<int64_t>(take);
            if (core.head == front.size()) {
                core.blocks.pop_front();
                core.head = 0;
            }
        }
    } else if (target != core.position || core.seekRequested) {
        core.blocks.clear();
        core.head = 0;
        core.queued = 0;
        core.queueStart = target;
        core.eof = false;
        core.error = false;
        core.seekRequested = true;
        core.seekTarget = target;
        ++core.generation;
    }
    core.position = target;
    core.changed.notify_all();
    return target;
}

int64_t BufferedReader::position() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->position;
}

bool BufferedReader::stalled() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->stalled;
}

size_t BufferedReader::buffered() const {
    std::lock_guard<std::mutex> lock(core_->mutex);
    return core_->queued;
}

} // namespace cdpusb

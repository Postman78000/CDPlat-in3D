#include "play_queue.h"

#include <algorithm>
#include <map>
#include <numeric>
#include <unordered_map>

namespace cdpusb {

PreviousAction previousAction(double positionSeconds) {
    return positionSeconds < kPreviousRestartSeconds ? PreviousAction::PreviousTrack
                                                     : PreviousAction::RestartTrack;
}

PlayQueue::PlayQueue(uint64_t seed) : seed_(seed), state_(seed) {}

// SplitMix64 : le même ordre sur tous les systèmes pour une même graine
uint64_t PlayQueue::draw() {
    state_ += 0x9E3779B97F4A7C15ULL;
    uint64_t z = state_;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

void PlayQueue::shuffle(std::vector<uint32_t>& values) {
    // Fisher-Yates
    for (size_t i = values.size(); i > 1; --i) {
        const size_t j = static_cast<size_t>(draw() % i);
        std::swap(values[i - 1], values[j]);
    }
}

std::vector<uint32_t> PlayQueue::arrange(const std::vector<uint32_t>& unvisited, size_t current) {
    std::vector<uint32_t> result;
    if (shuffle_ != ShuffleMode::Albums) {
        result = unvisited;
        shuffle(result);
        return result;
    }
    // Albums : leurs pistes restent dans l'ordre, les albums sont mélangés
    std::vector<std::string> keys;                       // ordre de première apparition
    std::map<std::string, std::vector<uint32_t>> groups;
    for (const uint32_t index : unvisited) {
        auto& group = groups[items_[index].albumKey];
        if (group.empty()) {
            keys.push_back(items_[index].albumKey);
        }
        group.push_back(index);
    }
    std::vector<uint32_t> before;
    if (current < items_.size()) {
        const std::string& own = items_[current].albumKey;
        const auto found = groups.find(own);
        if (found != groups.end()) {
            for (const uint32_t index : found->second) {
                (index > current ? result : before).push_back(index);
            }
            groups.erase(found);
            keys.erase(std::remove(keys.begin(), keys.end(), own), keys.end());
        }
    }
    std::vector<uint32_t> order(keys.size());
    std::iota(order.begin(), order.end(), 0u);
    shuffle(order);
    for (const uint32_t k : order) {
        const auto& group = groups[keys[k]];
        result.insert(result.end(), group.begin(), group.end());
    }
    result.insert(result.end(), before.begin(), before.end());
    return result;
}

void PlayQueue::visit(uint32_t index) {
    if (index < visited_.size() && !visited_[index]) {
        visited_[index] = 1;
        trail_.push_back(index);
    }
}

void PlayQueue::buildFrom(size_t current) {
    if (shuffle_ == ShuffleMode::Off) {
        order_.resize(items_.size());
        std::iota(order_.begin(), order_.end(), 0u);
        pos_ = current;
        return;
    }
    std::vector<uint32_t> unvisited;
    for (uint32_t i = 0; i < items_.size(); ++i) {
        if (!visited_[i]) {
            unvisited.push_back(i);
        }
    }
    order_ = trail_;
    pos_ = order_.empty() ? 0 : order_.size() - 1;
    const std::vector<uint32_t> rest = arrange(unvisited, current);
    order_.insert(order_.end(), rest.begin(), rest.end());
}

void PlayQueue::newCycle(bool avoidFirst, uint32_t last) {
    visited_.assign(items_.size(), 0);
    trail_.clear();
    if (items_.empty()) {
        order_.clear();
        pos_ = 0;
        return;
    }
    if (shuffle_ == ShuffleMode::Off) {
        order_.resize(items_.size());
        std::iota(order_.begin(), order_.end(), 0u);
    } else {
        std::vector<uint32_t> all(items_.size());
        std::iota(all.begin(), all.end(), 0u);
        order_ = arrange(all, items_.size());
        if (avoidFirst && order_.size() > 1) {
            if (shuffle_ == ShuffleMode::Tracks) {
                if (order_[0] == last) {
                    std::swap(order_[0], order_[1]);
                }
            } else {
                // Albums : un autre album d'abord, si possible
                const std::string& lastAlbum = items_[last].albumKey;
                size_t run = 0;
                while (run < order_.size() && items_[order_[run]].albumKey == lastAlbum) {
                    ++run;
                }
                if (run > 0 && run < order_.size()) {
                    std::rotate(order_.begin(), order_.begin() + static_cast<std::ptrdiff_t>(run),
                                order_.end());
                }
            }
        }
    }
    pos_ = 0;
    visit(order_[0]);
}

void PlayQueue::setScope(std::vector<QueueItem> items, size_t start) {
    items_ = std::move(items);
    visited_.assign(items_.size(), 0);
    trail_.clear();
    order_.clear();
    pos_ = 0;
    if (items_.empty()) {
        return;
    }
    start = std::min(start, items_.size() - 1);
    visit(static_cast<uint32_t>(start));
    buildFrom(start);
}

const QueueItem* PlayQueue::current() const {
    if (items_.empty() || pos_ >= order_.size()) {
        return nullptr;
    }
    return &items_[order_[pos_]];
}

size_t PlayQueue::currentIndex() const {
    return (items_.empty() || pos_ >= order_.size()) ? 0 : order_[pos_];
}

std::vector<const QueueItem*> PlayQueue::upcoming(size_t count) const {
    std::vector<const QueueItem*> result;
    if (items_.empty() || count == 0) {
        return result;
    }
    if (repeat_ == RepeatMode::Track) {
        result.push_back(current());
        return result;
    }
    for (size_t i = pos_ + 1; i < order_.size() && result.size() < count; ++i) {
        result.push_back(&items_[order_[i]]);
    }
    if (result.size() < count && pos_ + 1 >= order_.size() && repeat_ == RepeatMode::Scope &&
        shuffle_ == ShuffleMode::Off) {
        result.push_back(&items_[0]);
    }
    return result;
}

bool PlayQueue::next(Advance reason) {
    if (items_.empty()) {
        return false;
    }
    if (reason == Advance::TrackEnded && repeat_ == RepeatMode::Track) {
        return true;
    }
    if (pos_ + 1 < order_.size()) {
        ++pos_;
        visit(order_[pos_]);
        return true;
    }
    const uint32_t last = order_[pos_];
    if (repeat_ == RepeatMode::Scope) {
        newCycle(true, last);
        return true;
    }
    // Fin de la portée : retour à son début, sans le jouer
    (void)last;
    visited_.assign(items_.size(), 0);
    trail_.clear();
    visit(0);
    buildFrom(0);
    return false;
}

bool PlayQueue::setPosition(size_t position) {
    if (position >= order_.size()) {
        return false;
    }
    pos_ = position;
    visit(order_[pos_]);
    return true;
}

bool PlayQueue::previous() {
    if (items_.empty() || pos_ == 0) {
        return false;
    }
    --pos_;
    visit(order_[pos_]);
    return true;
}

void PlayQueue::setModes(ShuffleMode shuffleMode, RepeatMode repeatMode) {
    const bool changed = shuffleMode != shuffle_;
    shuffle_ = shuffleMode;
    repeat_ = repeatMode;
    if (!changed || items_.empty() || pos_ >= order_.size()) {
        return;
    }
    const uint32_t current = order_[pos_];
    trail_.erase(std::remove(trail_.begin(), trail_.end(), current), trail_.end());
    trail_.push_back(current);
    visited_[current] = 1;
    buildFrom(current);
}

void PlayQueue::update(std::vector<QueueItem> items) {
    if (items.empty()) {
        items_.clear();
        order_.clear();
        trail_.clear();
        visited_.clear();
        pos_ = 0;
        return;
    }
    if (items_.empty() || order_.empty()) {
        setScope(std::move(items), 0);
        return;
    }
    std::unordered_map<std::string, uint32_t> index;
    index.reserve(items.size());
    for (uint32_t i = 0; i < items.size(); ++i) {
        index[items[i].path] = i;
    }
    const auto remap = [&](uint32_t old) -> int64_t {
        const auto found = index.find(items_[old].path);
        return found == index.end() ? -1 : static_cast<int64_t>(found->second);
    };
    std::vector<uint32_t> order;
    size_t newPos = 0;
    for (size_t i = 0; i < order_.size(); ++i) {
        const int64_t mapped = remap(order_[i]);
        if (mapped < 0) {
            continue;
        }
        if (i < pos_) {
            ++newPos;
        }
        order.push_back(static_cast<uint32_t>(mapped));
    }
    std::vector<uint32_t> trail;
    for (const uint32_t old : trail_) {
        const int64_t mapped = remap(old);
        if (mapped >= 0) {
            trail.push_back(static_cast<uint32_t>(mapped));
        }
    }
    if (order.empty()) {
        setScope(std::move(items), 0);
        return;
    }
    newPos = std::min(newPos, order.size() - 1);
    const uint32_t current = order[newPos];
    std::vector<char> inOrder(items.size(), 0);
    for (const uint32_t i : order) {
        inOrder[i] = 1;
    }
    items_ = std::move(items);
    visited_.assign(items_.size(), 0);
    for (const uint32_t i : trail) {
        visited_[i] = 1;
    }
    trail_ = std::move(trail);
    if (!visited_[current]) {
        visit(current);
    }
    if (shuffle_ == ShuffleMode::Off) {
        order_.resize(items_.size());
        std::iota(order_.begin(), order_.end(), 0u);
        pos_ = current;
        return;
    }
    // Nouvelles pistes : au hasard dans la suite de l'ordre
    for (uint32_t i = 0; i < items_.size(); ++i) {
        if (!inOrder[i]) {
            const size_t span = order.size() - newPos;
            const size_t at = newPos + 1 + static_cast<size_t>(draw() % span);
            order.insert(order.begin() + static_cast<std::ptrdiff_t>(at), i);
        }
    }
    order_ = std::move(order);
    pos_ = newPos;
}

std::vector<uint32_t> PlayQueue::order() const {
    return shuffle_ == ShuffleMode::Off ? std::vector<uint32_t>() : order_;
}

bool PlayQueue::restore(uint64_t seed, const std::vector<uint32_t>& order, uint32_t position) {
    if (shuffle_ == ShuffleMode::Off || order.size() != items_.size() || position >= order.size()) {
        return false;
    }
    std::vector<char> seen(items_.size(), 0);
    for (const uint32_t i : order) {
        if (i >= items_.size() || seen[i]) {
            return false;
        }
        seen[i] = 1;
    }
    order_ = order;
    pos_ = position;
    state_ = seed;
    seed_ = seed;
    visited_.assign(items_.size(), 0);
    trail_.clear();
    for (size_t i = 0; i <= pos_; ++i) {
        visit(order_[i]);
    }
    return true;
}

} // namespace cdpusb

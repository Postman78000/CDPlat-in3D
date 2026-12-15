#include "folder_browser.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <system_error>

namespace fb2d {

namespace fs = std::filesystem;

namespace {

std::string lowered(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
    return text;
}

fs::path homeFolder() {
    std::error_code ec;
    for (const char* variable : {"HOME", "USERPROFILE"}) {
        if (const char* value = std::getenv(variable)) {
            if (*value && fs::is_directory(value, ec)) {
                return value;
            }
        }
    }
    return fs::current_path(ec).root_path();
}

} // namespace

FolderBrowser::FolderBrowser(fs::path start) : start_(std::move(start)) {}

FolderBrowser::~FolderBrowser() { shutdown(); }

void FolderBrowser::refresh() {
    entries_.clear();
    std::error_code ec;
    for (fs::directory_iterator it(current_, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        std::error_code type;
        if (!name.empty() && name[0] != '.' && it->is_directory(type)) {
            entries_.push_back(name);
        }
    }
    std::sort(entries_.begin(), entries_.end(),
              [](const std::string& a, const std::string& b) { return lowered(a) < lowered(b); });
    selected_ = 0;
    ++revision_;
}

std::optional<fs::path> FolderBrowser::pick(const std::string&) {
    std::unique_lock<std::mutex> lock(mutex_);
    std::error_code ec;
    current_ = !start_.empty() && fs::is_directory(start_, ec) ? start_ : homeFolder();
    decided_ = false;
    result_.reset();
    active_ = true;
    refresh();
    changed_.wait(lock, [this] { return decided_ || closing_; });
    active_ = false;
    ++revision_;
    return decided_ ? result_ : std::nullopt;
}

bool FolderBrowser::active() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return active_ && !decided_;
}

unsigned FolderBrowser::revision() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return revision_;
}

fs::path FolderBrowser::current() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return current_;
}

std::vector<std::string> FolderBrowser::entries() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return entries_;
}

int FolderBrowser::selected() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return selected_;
}

void FolderBrowser::select(int index) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (entries_.empty()) {
        return;
    }
    const int clamped = std::clamp(index, 0, static_cast<int>(entries_.size()) - 1);
    if (clamped != selected_) {
        selected_ = clamped;
        ++revision_;
    }
}

void FolderBrowser::move(int delta) {
    int index;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        index = selected_ + delta;
    }
    select(index);
}

void FolderBrowser::enter() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_ || selected_ < 0 || selected_ >= static_cast<int>(entries_.size())) {
        return;
    }
    current_ /= entries_[static_cast<size_t>(selected_)];
    refresh();
}

void FolderBrowser::up() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_ || !current_.has_parent_path() || current_.parent_path() == current_) {
        return;
    }
    const std::string left = current_.filename().string();
    current_ = current_.parent_path();
    refresh();
    // On retombe sur le dossier qu'on vient de quitter
    const auto found = std::find(entries_.begin(), entries_.end(), left);
    if (found != entries_.end()) {
        selected_ = static_cast<int>(found - entries_.begin());
    }
}

void FolderBrowser::choose() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_) {
        return;
    }
    result_ = current_;
    decided_ = true;
    changed_.notify_all();
}

void FolderBrowser::cancel() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_) {
        return;
    }
    result_.reset();
    decided_ = true;
    changed_.notify_all();
}

void FolderBrowser::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    closing_ = true;
    changed_.notify_all();
}

} // namespace fb2d

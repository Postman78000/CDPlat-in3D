#include "folder_window.h"

#include <algorithm>

namespace cdpstyle {
namespace {

namespace fs = std::filesystem;

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

// Sous-dossiers visibles, par ordre alphabétique ; un dossier illisible n'en a aucun
std::vector<fs::path> children(const fs::path& folder) {
    std::vector<fs::path> found;
    std::error_code ec;
    for (fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        std::error_code entry;
        const std::string name = utf8(it->path().filename());
        if (it->is_directory(entry) && !name.empty() && name.front() != '.') {
            found.push_back(it->path());
        }
    }
    std::sort(found.begin(), found.end());
    return found;
}

// La fin du chemin est ce qui renseigne : un chemin long est coupé au début
std::string shortened(const fs::path& path) {
    constexpr size_t kMax = 34;
    std::string text = utf8(path);
    if (text.size() > kMax) {
        size_t from = text.size() - kMax;
        while (from < text.size() && (static_cast<unsigned char>(text[from]) & 0xC0) == 0x80) {
            ++from;         // pas au milieu d'un caractère
        }
        text = "…" + text.substr(from);
    }
    return text;
}

} // namespace

FolderWindow::FolderWindow(Labels labels, std::vector<fs::path> places)
    : labels_(std::move(labels)), places_(std::move(places)) {}

std::optional<fs::path> FolderWindow::pick(const std::string&) {
    std::unique_lock<std::mutex> lock(mutex_);
    if (closed_) {
        return std::nullopt;
    }
    result_.reset();
    open_ = true;
    show({});
    done_.wait(lock, [this] { return !open_; });
    return result_;
}

void FolderWindow::show(const fs::path& folder) {
    const fs::path from = current_;
    current_ = folder;
    entries_.clear();
    selected_ = 0;
    std::error_code ec;
    if (folder.empty()) {
        for (const fs::path& place : places_) {
            if (fs::is_directory(place, ec)) {
                entries_.push_back({utf8(place), place, false});
            }
        }
    } else {
        entries_.push_back({labels_.choose, folder, true});
        // Au-dessus d'un point de départ, on revient à leur liste
        const bool top = std::find(places_.begin(), places_.end(), folder) != places_.end();
        entries_.push_back({labels_.parent, top ? fs::path() : folder.parent_path(), false});
        for (const fs::path& child : children(folder)) {
            entries_.push_back({utf8(child.filename()), child, false});
        }
    }
    // En remontant, le dossier d'où l'on vient reste sélectionné
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (!entries_[i].choose && !from.empty() && entries_[i].path == from) {
            selected_ = static_cast<int>(i);
        }
    }
}

bool FolderWindow::isOpen() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return open_;
}

Window FolderWindow::window() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Window window;
    if (!open_) {
        return window;
    }
    window.kind = WindowKind::List;
    window.title = current_.empty() ? labels_.places : shortened(current_);
    window.selected = selected_;
    for (const Entry& entry : entries_) {
        window.items.push_back({"", entry.text, "", entry.choose, true});
    }
    return window;
}

void FolderWindow::activate(int index) {
    if (index < 0 || index >= static_cast<int>(entries_.size())) {
        return;
    }
    const Entry entry = entries_[static_cast<size_t>(index)];
    if (entry.choose) {
        finish(entry.path);
    } else {
        show(entry.path);
    }
}

void FolderWindow::finish(std::optional<fs::path> result) {
    result_ = std::move(result);
    open_ = false;
    current_.clear();
    done_.notify_all();
}

void FolderWindow::handle(const Command& command) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!open_ || command.phase != Phase::Tap) {
        return;
    }
    if (command.name == "fenetre.choisir") {
        activate(command.value);
    } else if (command.name == "fenetre.valider") {
        activate(selected_);
    } else if (command.name == "fenetre.defiler") {
        const int last = std::max(0, static_cast<int>(entries_.size()) - 1);
        selected_ = std::clamp(selected_ + command.value, 0, last);
    } else if (command.name == "fenetre.fermer") {
        finish(std::nullopt);
    }
}

void FolderWindow::key(const std::string& name) {
    if (name == "ArrowUp" || name == "ArrowDown") {
        handle({"fenetre.defiler", Phase::Tap, name == "ArrowUp" ? -1 : 1, {}});
    } else if (name == "Enter" || name == "ArrowRight") {
        handle({"fenetre.valider", Phase::Tap, 0, {}});
    } else if (name == "Escape") {
        cancel();
    } else if (name == "Backspace" || name == "ArrowLeft") {
        std::lock_guard<std::mutex> lock(mutex_);
        if (open_ && entries_.size() > 1 && !current_.empty()) {
            activate(1);        // « dossier parent »
        }
    }
}

void FolderWindow::cancel() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (open_) {
        finish(std::nullopt);
    }
}

void FolderWindow::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    closed_ = true;
    if (open_) {
        finish(std::nullopt);
    }
}

} // namespace cdpstyle

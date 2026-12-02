// Sélecteur de dossier sous Linux : zenity (GNOME, Raspberry Pi OS), sinon kdialog.
// Aucune bibliothèque graphique n'est liée : le sélecteur est un programme externe
// lancé sans interpréteur de commandes

#include "usb/sources/folder_picker.h"

#include <sys/wait.h>
#include <unistd.h>

#include <cstdlib>
#include <string>
#include <vector>

namespace cdpusb {

namespace {

bool inPath(const std::string& program) {
    const char* path = std::getenv("PATH");
    if (!path) {
        return false;
    }
    std::string list = path;
    size_t begin = 0;
    while (begin <= list.size()) {
        const size_t end = list.find(':', begin);
        const std::string dir = list.substr(begin, end == std::string::npos ? std::string::npos : end - begin);
        if (!dir.empty() && access((dir + "/" + program).c_str(), X_OK) == 0) {
            return true;
        }
        if (end == std::string::npos) {
            break;
        }
        begin = end + 1;
    }
    return false;
}

class LinuxFolderPicker : public IFolderPicker {
public:
    bool available() const override { return inPath("zenity") || inPath("kdialog"); }

    std::optional<std::filesystem::path> pick(const std::string& title) override {
        std::vector<std::string> arguments;
        if (inPath("zenity")) {
            arguments = {"zenity", "--file-selection", "--directory", "--title=" + title};
        } else if (inPath("kdialog")) {
            arguments = {"kdialog", "--getexistingdirectory", ".", "--title", title};
        } else {
            return std::nullopt;
        }
        int output[2];
        if (pipe(output) != 0) {
            return std::nullopt;
        }
        const pid_t child = fork();
        if (child < 0) {
            close(output[0]);
            close(output[1]);
            return std::nullopt;
        }
        if (child == 0) {
            dup2(output[1], STDOUT_FILENO);
            close(output[0]);
            close(output[1]);
            std::vector<char*> argv;
            for (std::string& argument : arguments) {
                argv.push_back(argument.data());
            }
            argv.push_back(nullptr);
            execvp(argv[0], argv.data());
            _exit(127);
        }
        close(output[1]);
        std::string text;
        char buffer[512];
        ssize_t count;
        while ((count = read(output[0], buffer, sizeof(buffer))) > 0) {
            text.append(buffer, static_cast<size_t>(count));
        }
        close(output[0]);
        int status = 0;
        waitpid(child, &status, 0);
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
            text.pop_back();
        }
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || text.empty()) {
            return std::nullopt;
        }
        return std::filesystem::path(text);
    }
};

} // namespace

std::unique_ptr<IFolderPicker> makeFolderPicker() {
    return std::make_unique<LinuxFolderPicker>();
}

} // namespace cdpusb

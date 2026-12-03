// Bascule entre deux appareils simulés : ordre des opérations, sortie audio,
// refus, persistance et option --source
#include "test_check.h"

#include "plugins/common/host/source_switcher.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using cdphost::SourceSwitcher;

namespace {

std::vector<std::string> journal;
std::string audioOwner;

class Fake : public cdphost::IAppliance {
public:
    Fake(std::string name, bool early) : name_(std::move(name)), early_(early) {}
    std::string id() const override { return name_; }
    bool isOn() const override { return on; }
    void activate() override {
        CHECK(audioOwner.empty());   // l'autre a libéré la sortie
        audioOwner = name_;
        on = true;
        journal.push_back("activate " + name_);
    }
    void deactivate() override {
        if (audioOwner == name_) {
            audioOwner.clear();
        }
        on = false;
        journal.push_back("deactivate " + name_);
    }
    bool startsBeforeAnimation() const override { return early_; }
    bool on{false};

private:
    std::string name_;
    bool early_;
};

} // namespace

int main() {
    const std::filesystem::path state =
        std::filesystem::temp_directory_path() / "cdplat-test-source" / "source.json";
    std::filesystem::remove_all(state.parent_path());
    Fake cd("cd", true);
    Fake radio("radio", false);
    {
        SourceSwitcher switcher({&cd, &radio}, state);
        CHECK(switcher.active().id() == "cd");   // tout premier lancement
        CHECK(!switcher.requestSwitch());        // refusée en veille
        CHECK(journal.empty());

        cd.on = true;
        audioOwner = "cd";
        CHECK(switcher.requestSwitch());
        // Le tuner démarre à la fin de l'animation
        CHECK(journal == std::vector<std::string>{"deactivate cd"});
        CHECK(switcher.switching() && switcher.leaving() == &cd);
        CHECK(switcher.active().id() == "radio");
        CHECK(!switcher.requestSwitch());        // appui répété ignoré
        switcher.finishSwitch();
        CHECK(journal.back() == "activate radio" && !switcher.switching() &&
              switcher.leaving() == nullptr);
        switcher.finishSwitch();                 // sans effet
        CHECK(journal.size() == 2);

        // Vers le lecteur de CD : mis en marche dès le début de l'animation
        journal.clear();
        CHECK(switcher.requestSwitch());
        CHECK((journal == std::vector<std::string>{"deactivate radio", "activate cd"}));
        switcher.finishSwitch();
        CHECK(journal.size() == 2);
        CHECK(switcher.requestSwitch());
        switcher.finishSwitch();
    }
    {   // Démarrage toujours sur le CD, sauf option --source
        SourceSwitcher again({&cd, &radio}, state);
        CHECK(again.active().id() == "cd");
        SourceSwitcher forced({&cd, &radio}, state, "radio");
        CHECK(forced.active().id() == "radio");
        SourceSwitcher unknown({&cd, &radio}, state, "tourne-disque");
        CHECK(unknown.active().id() == "cd");
    }
    std::ofstream(state) << "{ abime";
    CHECK(SourceSwitcher({&cd, &radio}, state).active().id() == "cd");
    {   // Un seul appareil : aucune bascule
        cd.on = true;
        SourceSwitcher single({&cd}, {});
        CHECK(single.other() == nullptr && !single.requestSwitch());
    }
    {   // Mode pile : un appareil éteint est désigné actif sans animation, l'actif étant en veille
        cd.on = false;
        radio.on = false;
        journal.clear();
        audioOwner.clear();
        SourceSwitcher pile({&cd, &radio}, {});
        CHECK(pile.select("radio") && pile.active().id() == "radio" && !pile.switching());
        CHECK(journal.empty());                  // la mise en marche est celle de l'appui
        CHECK(!pile.select("radio"));            // déjà actif
        CHECK(!pile.select("tourne-disque"));    // inconnu
        radio.on = true;
        CHECK(!pile.select("cd"));               // l'actif est en marche : refusée
        radio.on = false;
        CHECK(pile.select("cd") && pile.active().id() == "cd");
    }
    std::filesystem::remove_all(state.parent_path());
    return TEST_RESULT();
}

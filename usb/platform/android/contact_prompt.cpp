// Saisie de l'adresse de contact sous Android (EF-COV-10) : boîte de dialogue du système,
// appelée par JNI sur CdplatActivity ; le contrôle de l'adresse reste du côté du contrôleur.

#include "usb/sources/contact_prompt.h"

#include "core/android_bridge.h"

#include <chrono>
#include <thread>

namespace cdpusb {

namespace {

constexpr auto kPollInterval = std::chrono::milliseconds(100);
constexpr auto kMaxWait = std::chrono::minutes(30);

class AndroidContactPrompt : public IContactPrompt {
public:
    std::string ask(const ContactPromptText& text) override {
        namespace android = cdp::android;
        if (android::contactPromptState() != android::PickerState::Idle) {
            android::takeContactPromptResult();   // reste d'une saisie précédente
        }
        if (!android::startContactPrompt(text.title, text.message, text.hint, text.ok, text.cancel,
                                         text.invalid)) {
            return {};
        }
        const auto limit = std::chrono::steady_clock::now() + kMaxWait;
        while (android::contactPromptState() != android::PickerState::Done) {
            if (std::chrono::steady_clock::now() > limit) {
                return {};
            }
            std::this_thread::sleep_for(kPollInterval);
        }
        return android::takeContactPromptResult();
    }
};

} // namespace

std::unique_ptr<IContactPrompt> makeContactPrompt() {
    return std::make_unique<AndroidContactPrompt>();
}

} // namespace cdpusb

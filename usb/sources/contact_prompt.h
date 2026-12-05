#pragma once

// IContactPrompt : saisie de l'adresse e-mail demandée par MusicBrainz (EF-COV-10), là où aucun
// installeur ne la pose (Android : première mise en marche). Appelée depuis un fil de travail ;
// bloque jusqu'à la réponse de l'utilisateur.

#include <memory>
#include <string>

namespace cdpusb {

struct ContactPromptText {
    std::string title, message, hint, ok, cancel, invalid;
};

class IContactPrompt {
public:
    virtual ~IContactPrompt() = default;
    // L'adresse saisie ; vide : l'utilisateur remet à plus tard
    virtual std::string ask(const ContactPromptText& text) = 0;
};

#if defined(__ANDROID__)
std::unique_ptr<IContactPrompt> makeContactPrompt();
#endif

} // namespace cdpusb

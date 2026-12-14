// Surface du lecteur USB : mise en page, contenu de l'afficheur et contacts (touches,
// curseur de volume, molette), sans GPU. Exigences couvertes : EF-UI-01 à 04, EF-UI-06,
// EF-VOL-01 à 05, EF-NAV-01, EF-NAV-02,
// EF-CAR-02, 05, 07 (géométrie, contacts et glissé du carrousel, zone de la fenêtre)

#include "test_check.h"
#include "usb/surface/usb_carousel.h"
#include "usb/surface/usb_interaction.h"
#include "usb/surface/usb_layout.h"
#include "usb/surface/usb_lcd.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace usbsurf;
using cdpusb::Screen;
using cdpusb::UsbInput;
using cdpusb::UsbView;

namespace {

FacadeLayout builtIn() {
    FacadeLayout layout;
    std::string error;
    CHECK(parseFacadeLayout(builtInLayoutJson(), layout, error));
    return layout;
}

UsbView powered() {
    UsbView v;
    v.power = true;
    v.hasKey = true;
    v.keyName = "MA CLE";
    v.volume = 50;
    for (const char* name : {"previous", "play", "next", "stop", "source", "power", "shuffle", "repeat",
                             "navigate", "switch:radio", "switch:cd", "mute", "bluetooth"}) {
        v.buttons[name].enabled = true;
    }
    v.screen = Screen::Stopped;
    return v;
}

void testLayout() {
    const FacadeLayout layout = builtIn();
    // Les sept touches de la rangée, aux positions du cahier (§9.1)
    const char* const row[] = {"source", "precedent", "lecture", "suivant", "stop", "muet", "marche"};
    const float xs[] = {157, 257, 357, 457, 557, 657, 777};
    for (size_t i = 0; i < 7; ++i) {
        const Element* e = layout.find(row[i]);
        CHECK(e != nullptr);
        if (e) {
            CHECK(e->kind == Kind::Key);
            CHECK(e->rect.x == xs[i] && e->rect.y == 435 && e->rect.w == 90 && e->rect.h == 90);
        }
    }
    // Touches de bascule : TUNER puis CD (EF-NAV-01), touches de mode
    const Element* tuner = layout.find("bascule-tuner");
    const Element* cd = layout.find("bascule-cd");
    CHECK(tuner && cd && tuner->command == "switch:radio" && cd->command == "switch:cd");
    CHECK(tuner && cd && tuner->rect.y < cd->rect.y);
    CHECK(layout.byCommand("shuffle") && layout.byCommand("repeat") && layout.byCommand("navigate"));
    CHECK(layout.controls().size() == 15);                 // 7 + Bluetooth rond + EQ + 3 + 3 (USB, TUNER, CD)
    const Element* bluetooth = layout.find("bluetooth");
    CHECK(bluetooth && bluetooth->radius > 0);
    // Plaque, pochette, afficheur, port, voyant
    CHECK(layout.first(Kind::Plate) && layout.first(Kind::Cover) && layout.first(Kind::Lcd));
    CHECK(layout.first(Kind::Port) && layout.first(Kind::Led));
    // Curseur de volume : zone, rainure, muet (§9.7)
    CHECK(layout.slider.present());
    CHECK(layout.slider.zone.x == 926 && layout.slider.zone.w == 56);
    CHECK(layout.slider.groove.h == 76 && !layout.slider.hasMute());
    // Rien ne dépasse de la scène, rien ne recouvre la plaque ou la vis du coin
    for (const Element& e : layout.elements) {
        CHECK(e.rect.x >= 0 && e.rect.y >= 0 && e.rect.x + e.rect.w <= 1024 && e.rect.y + e.rect.h <= 600);
    }
    const Rect all = layout.slider.zone;
    const Rect screw = layout.find("vis-hd")->rect;
    CHECK(all.x + all.w <= screw.x || all.y >= screw.y + screw.h);   // ne recouvre pas la vis
    const Rect plate = layout.first(Kind::Plate)->rect;
    CHECK(plate.x + plate.w <= layout.slider.zone.x);                // ni la plaque
}

void testLayoutErrors() {
    FacadeLayout out;
    std::string error;
    CHECK(!parseFacadeLayout("", out, error) && !error.empty());
    CHECK(!parseFacadeLayout("[]", out, error));
    CHECK(!parseFacadeLayout("{\"elements\": 3}", out, error));
    // Élément hors de la scène
    CHECK(!parseFacadeLayout(
        "{\"elements\": [{\"id\":\"a\",\"type\":\"plaque\",\"rect\":[1000,0,100,10]}]}", out, error));
    // Type inconnu, identifiant en double, éléments obligatoires absents
    CHECK(!parseFacadeLayout("{\"elements\": [{\"id\":\"a\",\"type\":\"cube\",\"rect\":[0,0,10,10]}]}", out, error));
    CHECK(!parseFacadeLayout(
        "{\"elements\": [{\"id\":\"a\",\"type\":\"plaque\",\"rect\":[0,0,10,10]},"
        "{\"id\":\"a\",\"type\":\"plaque\",\"rect\":[0,0,10,10]}]}",
        out, error));
    CHECK(!parseFacadeLayout("{\"elements\": [{\"id\":\"a\",\"type\":\"plaque\",\"rect\":[0,0,10,10]}]}", out, error));
}

void testLcd() {
    // Veille : tout est éteint
    UsbView standby;
    CHECK(!lcdFrame(standby).lit);

    UsbView v = powered();
    v.screen = Screen::NoKey;
    v.hasKey = false;
    LcdFrame f = lcdFrame(v);
    CHECK(f.lit && f.stateLeft == "INSERER UNE CLE" && f.bottom == Bottom::SpectrumOff);

    v = powered();
    v.screen = Screen::Scanning;
    v.trackCount = 412;
    v.albumCount = 31;
    f = lcdFrame(v);
    CHECK(f.stateLeft == "LECTURE CLE...");
    CHECK(f.text == "412 PISTES - 31 ALBUMS");
    CHECK(f.bottom == Bottom::ProgressIndeterminate);

    v = powered();
    v.screen = Screen::Resume;
    v.resumeTitle = "Blue in Green";
    v.resumePosition = 154;
    f = lcdFrame(v);
    CHECK(f.stateLeft == "REPRENDRE :" && f.text == "Blue in Green - 2:34");
    CHECK(f.bottomLeft == "LECTURE : OUI - STOP : NON");

    v = powered();
    v.screen = Screen::Stopped;
    v.trackCount = 1284;
    v.totalSeconds = 21 * 3600 + 14 * 60;
    v.scopeArtist = "Miles Davis";
    f = lcdFrame(v);
    CHECK(f.stateLeft == "1284 PISTES - 21:14:00" && f.text == "Miles Davis");
    v.trackCount = 1;
    v.totalSeconds = 185;
    CHECK(lcdFrame(v).stateLeft == "1 PISTE - 3:05");

    v = powered();
    v.screen = Screen::Playing;
    v.number = 3;
    v.total = 12;
    v.position = 154;
    v.artist = "Miles Davis";
    v.title = "Freddie Freeloader";
    v.format = "FLAC 24/96";
    v.shuffle = 1;
    v.repeat = 2;
    v.replayGain = "ALBUM";
    f = lcdFrame(v);
    CHECK(f.stateLeft == "03/12 - 2:34" && f.stateRight == "FLAC 24/96");
    CHECK(f.text == "Miles Davis - Freddie Freeloader" && f.scrolls);
    CHECK(f.bottom == Bottom::Spectrum);
    CHECK(f.bottomLeft == "ALEA  REP  RG ALBUM");
    CHECK(!f.blinkState);
    v.paused = true;
    CHECK(lcdFrame(v).blinkState);                          // temps clignotant en pause
    v.replayGain = "OFF";
    v.shuffle = 0;
    v.repeat = 0;
    CHECK(lcdFrame(v).bottomLeft.empty());

    // Le volume passe devant tout écran (EF-VOL-01)
    v.volumeShown = true;
    v.volume = 42;
    f = lcdFrame(v);
    CHECK(f.stateLeft == "VOLUME" && f.text == "42" && f.bottom == Bottom::Bar && f.fraction == 0.42f);
    v.muted = true;
    f = lcdFrame(v);
    CHECK(f.stateLeft == "MUET" && f.fraction == 0.0f);

    v = powered();
    v.screen = Screen::Navigation;
    v.navLevel = "ALBUMS";
    v.navEntries = {"Kind of Blue (1959)", "Sketches of Spain", "Bitches Brew"};
    v.navSelected = 0;
    v.navPosition = 5;
    v.navCount = 12;
    f = lcdFrame(v);
    CHECK(f.stateLeft == "ALBUMS" && f.text == "Kind of Blue (1959)" && f.framed);
    CHECK(f.bottomLeft == "5/12" && f.list.size() == 2 && f.list[0] == "Sketches of Spain");

    v = powered();
    v.screen = Screen::SourceSelect;
    v.sources = {{"CLE", cdpusb::UsbKey::Kind::Physical, true, false},
                 {"NAS", cdpusb::UsbKey::Kind::Network, false, false},
                 {"", cdpusb::UsbKey::Kind::LocalFolder, true, true}};
    v.sourceSelected = 1;
    f = lcdFrame(v);
    CHECK(f.stateLeft == "SOURCE" && f.text == "NAS" && f.stateRight == "RESEAU");
    CHECK(f.bottomLeft == "HORS LIGNE" && f.bottomRight == "2/3");
    v.sourceSelected = 2;
    CHECK(lcdFrame(v).text == "+ AJOUTER UN DOSSIER...");

    v = powered();
    v.screen = Screen::Error;
    v.errorTitle = "RESEAU INDISPONIBLE";
    v.errorDetail = "LECTURE POUR REPRENDRE";
    f = lcdFrame(v);
    CHECK(f.error && f.stateLeft == "RESEAU INDISPONIBLE");

    // Texte de la matrice de points : ASCII seulement (EF-UI-08)
    CHECK(lcdText("Édith Piaf — Hymne à l'amour…") == "Edith Piaf - Hymne a l'amour...");
    {
        const std::string unknown = lcdText("日本");
        CHECK(unknown.find_first_not_of(" ?") == std::string::npos);      // jamais de texte hors ASCII
    }
}

// --------------------------------------------------------------------- contacts

struct Pad {
    FacadeLayout layout = builtIn();
    UsbInteraction interaction{layout};
    FlatProjection flat;
    UsbView view = powered();
    Inputs out;

    Point center(const std::string& id) const { return layout.find(id)->center(); }
    void tap(Point at) {
        interaction.pointerDown(at, view, flat, out);
        interaction.pointerUp(at, view, flat, out);
    }
};

void testKeys() {
    Pad pad;
    pad.tap(pad.center("lecture"));
    CHECK(pad.out.size() == 2);
    CHECK(pad.out[0].type == UsbInput::Type::PointerDown && pad.out[0].text == "play");
    CHECK(pad.out[1].type == UsbInput::Type::PointerUp && pad.out[1].text == "play");

    // Relâché ailleurs : l'appui est abandonné
    pad.out.clear();
    pad.interaction.pointerDown(pad.center("stop"), pad.view, pad.flat, pad.out);
    CHECK(pad.interaction.pointerActive());
    pad.interaction.pointerUp(pad.center("suivant"), pad.view, pad.flat, pad.out);
    CHECK(!pad.interaction.pointerActive());
    CHECK(pad.out.size() == 2 && pad.out[1].type == UsbInput::Type::PointerCancel && pad.out[1].text == "stop");

    // Touches de bascule, touches de mode
    pad.out.clear();
    pad.tap(pad.center("bascule-tuner"));
    CHECK(pad.out[0].text == "switch:radio");
    pad.out.clear();
    pad.tap(pad.center("bascule-cd"));
    CHECK(pad.out[0].text == "switch:cd");
    pad.out.clear();
    pad.tap(pad.center("alea"));
    CHECK(pad.out[0].text == "shuffle");

    // La touche Bluetooth ouvre le choix de la sortie, comme sur le lecteur de CD
    pad.out.clear();
    pad.tap(pad.center("bluetooth"));
    CHECK(pad.out.size() == 2 && pad.out[0].text == "bluetooth");
    pad.out.clear();
    // Hors de toute touche
    pad.tap({5, 590});
    CHECK(pad.out.empty());

    // Annulation (perte de focus, bascule)
    pad.interaction.pointerDown(pad.center("lecture"), pad.view, pad.flat, pad.out);
    pad.out.clear();
    pad.interaction.pointerCancel(pad.out);
    CHECK(pad.out.size() == 1 && pad.out[0].type == UsbInput::Type::PointerCancel);
    CHECK(!pad.interaction.pointerActive());
}

void testStandby() {
    Pad pad;
    pad.view = UsbView();                                    // veille : seule Marche répond
    pad.view.buttons["power"].enabled = true;
    pad.view.buttons["switch:cd"].enabled = false;
    pad.tap(pad.center("lecture"));
    pad.tap(pad.center("bascule-cd"));      // touche de choix d'appareil non activée : inerte
    pad.tap(pad.center("alea"));
    CHECK(pad.out.empty());
    // Les touches de choix d'appareil restent cliquables en veille (cahier §E1)
    pad.view.buttons["switch:cd"].enabled = true;
    pad.tap(pad.center("bascule-cd"));
    CHECK(!pad.out.empty() && pad.out[0].text == "switch:cd");
    pad.out.clear();
    pad.tap(pad.center("marche"));
    CHECK(pad.out.size() == 2 && pad.out[0].text == "power");
    // Le curseur et le muet ne réagissent pas en veille (EF-VOL-08)
    pad.out.clear();
    const SliderLayout& s = pad.layout.slider;
    pad.tap({s.groove.cx(), s.groove.y + 10});
    pad.tap(pad.center("muet"));
    pad.interaction.wheel({s.groove.cx(), s.groove.y + 10}, 1, pad.view, pad.flat, pad.out);
    CHECK(pad.out.empty());
    // Une touche désactivée n'est pas touchable
    Pad other;
    other.view.buttons["play"].enabled = false;
    other.tap(other.center("lecture"));
    CHECK(other.out.empty());
}

void testSlider() {
    Pad pad;
    const SliderLayout& s = pad.layout.slider;
    // Position de la poignée : 100 en haut, 0 en bas
    CHECK(sliderKnobCenterY(s, 100) == s.groove.y);
    CHECK(sliderKnobCenterY(s, 0) == s.groove.y + s.groove.h);
    CHECK(sliderKnobCenterY(s, 50) == s.groove.y + s.groove.h / 2);
    CHECK(volumeFromTravel(s, 50, 0) == 50);
    CHECK(volumeFromTravel(s, 50, -s.groove.h) == 100);      // un tour de rainure vers le haut
    CHECK(volumeFromTravel(s, 50, 1000) == 0);                // au-delà de la course : 0
    CHECK(volumeFromTravel(s, 50, -1000) == 100);

    // Glisser la poignée : le volume suit en continu (EF-VOL-02)
    pad.view.volume = 50;
    const float knobY = sliderKnobCenterY(s, 50);
    pad.interaction.pointerDown({s.groove.cx(), knobY}, pad.view, pad.flat, pad.out);
    CHECK(pad.interaction.pointerActive() && pad.interaction.sliderHeld());
    CHECK(pad.out.empty());                                    // saisie de la poignée : rien ne saute
    pad.interaction.pointerMove({s.groove.cx(), knobY - s.groove.h * 0.2f}, pad.view, pad.flat, pad.out);
    CHECK(pad.out.size() == 1 && pad.out[0].type == UsbInput::Type::Volume && pad.out[0].index == 70);
    pad.out.clear();
    // Le doigt sort de la zone : le contact reste saisi, valeur bornée
    pad.interaction.pointerMove({s.groove.cx() + 300, knobY - 500}, pad.view, pad.flat, pad.out);
    CHECK(pad.out.size() == 1 && pad.out[0].index == 100);
    pad.out.clear();
    pad.interaction.pointerMove({s.groove.cx() - 300, knobY + 900}, pad.view, pad.flat, pad.out);
    CHECK(pad.out.size() == 1 && pad.out[0].index == 0);
    pad.interaction.pointerUp({0, 0}, pad.view, pad.flat, pad.out);
    CHECK(!pad.interaction.pointerActive() && !pad.interaction.sliderHeld());

    // Appui sur la rainure : 10 au plus vers le point touché (EF-VOL-03, P20)
    Pad groove;
    groove.view.volume = 50;
    groove.interaction.pointerDown({s.groove.cx(), s.groove.y + 3}, groove.view, groove.flat, groove.out);
    CHECK(groove.out.size() == 1 && groove.out[0].index == 60);   // point à 97 : +10 seulement
    groove.out.clear();
    // Le glissement part de la nouvelle valeur, du déplacement du doigt
    groove.view.volume = 60;
    groove.interaction.pointerMove({s.groove.cx(), s.groove.y + 3 - s.groove.h * 0.1f}, groove.view,
                                   groove.flat, groove.out);
    CHECK(groove.out.size() == 1 && groove.out[0].index == 70);
    groove.interaction.pointerCancel(groove.out);
    CHECK(!groove.interaction.sliderHeld());
    // Vers le bas
    Pad down;
    down.view.volume = 80;
    down.interaction.pointerDown({s.groove.cx(), s.groove.y + s.groove.h - 2}, down.view, down.flat, down.out);
    CHECK(down.out.size() == 1 && down.out[0].index == 70);       // vers le point touché, 10 de moins au plus
    // Un point déjà atteint ne change rien de plus
    Pad same;
    same.view.volume = 100;
    same.interaction.pointerDown({s.groove.cx(), s.groove.y}, same.view, same.flat, same.out);
    CHECK(same.out.empty() || same.out[0].index == 100);
}

void testMuteAndWheel() {
    Pad pad;
    const SliderLayout& s = pad.layout.slider;
    pad.tap(pad.center("muet"));
    CHECK(pad.out.size() == 2 && pad.out[0].text == "mute" && pad.out[1].text == "mute");
    // Molette sur le curseur : pas de 2, vers le haut = plus fort (EF-VOL-04)
    pad.out.clear();
    pad.interaction.wheel({s.groove.cx(), s.groove.cy()}, -1, pad.view, pad.flat, pad.out);
    CHECK(pad.out.size() == 1 && pad.out[0].type == UsbInput::Type::Wheel && pad.out[0].text == "slider" &&
          pad.out[0].index == -2);
    pad.out.clear();
    pad.interaction.wheel({s.groove.cx(), s.groove.cy()}, 1, pad.view, pad.flat, pad.out);
    CHECK(pad.out[0].index == 2);
    // Molette sur l'afficheur : transmise à la logique, qui choisit liste ou volume
    pad.out.clear();
    pad.interaction.wheel(pad.layout.first(Kind::Lcd)->center(), 1, pad.view, pad.flat, pad.out);
    CHECK(pad.out.size() == 1 && pad.out[0].text == "lcd" && pad.out[0].index == 1);
    // Ailleurs : rien
    pad.out.clear();
    pad.interaction.wheel({5, 590}, 1, pad.view, pad.flat, pad.out);
    CHECK(pad.out.empty());
}

} // namespace

// Appui sur le nom dans la liste des sources (appui long : sous-menu) ; sinon rien
void testLcdPress() {
    Pad pad;
    const Point lcd = pad.layout.first(Kind::Lcd)->center();
    pad.tap(lcd);
    CHECK(pad.out.empty());                                  // hors de la liste des sources
    pad.view.screen = Screen::SourceSelect;
    pad.tap(lcd);
    CHECK(pad.out.size() == 2 && pad.out[0].type == UsbInput::Type::PointerDown && pad.out[0].text == "lcd" &&
          pad.out[1].type == UsbInput::Type::PointerUp && pad.out[1].text == "lcd");
    // La ligne touchée : la sélectionnée (0), puis les suivantes, comme le rendu les pose
    const Element& screen = *pad.layout.first(Kind::Lcd);
    const auto rowAt = [&](float y) {
        pad.out.clear();
        pad.tap({screen.rect.cx(), y});
        return pad.out.size() == 2 ? pad.out[1].index : -99;
    };
    CHECK(rowAt(screen.rect.y + pad.layout.lcd.text.y) == 0);
    const float first = screen.rect.y + pad.layout.lcd.bottomZone.y + 12.0f;
    CHECK(rowAt(first) == 1 && rowAt(first + 22) == 2 && rowAt(first + 44) == 3);
    CHECK(rowAt(screen.rect.y + 4) == -1);                         // la ligne du titre : aucune
    // Navigation : les clics sont pris aussi
    pad.view.screen = Screen::Navigation;
    CHECK(rowAt(first) == 1);
    pad.view.screen = Screen::SourceSelect;
    // Relâché ailleurs : abandonné
    pad.out.clear();
    pad.interaction.pointerDown(lcd, pad.view, pad.flat, pad.out);
    pad.interaction.pointerUp(pad.center("stop"), pad.view, pad.flat, pad.out);
    CHECK(pad.out.size() == 2 && pad.out[1].type == UsbInput::Type::PointerCancel);
}

// Sous-menu, saisie du nom et popup du décodeur AAC
void testLcdKeyMenuAndHelp() {
    UsbView v = powered();
    v.screen = Screen::SourceMenu;
    v.menuEntries = {"RENOMMER", "RETIRER"};
    v.menuSelected = 0;
    v.menuKeyName = "MUSIQUE-NAS";
    LcdFrame f = lcdFrame(v);
    CHECK(f.stateLeft == "CLE" && f.stateRight == "MUSIQUE-NAS" && f.text == "RENOMMER" && f.framed);
    CHECK(f.list.size() == 1 && f.list[0] == "RETIRER" && f.bottomRight == "1/2");

    v.screen = Screen::Rename;
    v.renameText = "Zoe \xC3\xA9";
    f = lcdFrame(v);
    CHECK(f.stateLeft == "RENOMMER LA CLE" && f.text == "Zoe e_");
    v.renameText = std::string(30, 'a');
    f = lcdFrame(v);
    CHECK(f.text.size() == 22 && f.text.back() == '_' && f.bottomRight == "30/30");   // la fin reste visible

    v.screen = Screen::DecoderHelp;
    v.helpLines = {"DECODEUR AAC ABSENT", "Installez FFmpeg :", "sudo apt install ffmpeg", "a", "b", "c", "d", "e"};
    f = lcdFrame(v);
    CHECK(f.error && f.stateLeft == "DECODEUR AAC ABSENT" && f.text.empty());
    CHECK(f.list.size() == 6 && f.list[0] == "Installez FFmpeg :" && f.list[1] == "sudo apt install ffmpeg" &&
          f.bottomRight == "OK");
}

// Carrousel (issue #25) : géométrie commune, contacts, texte du CD vierge
void testCarouselGeometry() {
    FacadeLayout layout;
    std::string error;
    CHECK(parseFacadeLayout(builtInLayoutJson(), layout, error));
    const CarouselGeometry g = carouselGeometry(layout);
    CHECK(g.side > 100 && g.panel.w == static_cast<float>(layout.format.width));
    const CarouselPose middle = carouselPose(g, 0);
    CHECK(middle.angleDeg == 0 && middle.side == g.side && middle.shade == 1);
    const CarouselPose left = carouselPose(g, -1), right = carouselPose(g, 1);
    CHECK(left.center.x < middle.center.x && right.center.x > middle.center.x);
    CHECK(left.angleDeg > 0 && right.angleDeg < 0);                    // tournées vers le centre
    CHECK(right.side < g.side && right.shade < 1 && right.order < middle.order);
    const CarouselPose far = carouselPose(g, 3);
    CHECK(far.center.x > right.center.x && far.side < right.side);
    // Pendant le glissement, la pose varie sans saut
    const CarouselPose half = carouselPose(g, 0.5f);
    CHECK(half.center.x > middle.center.x && half.center.x < right.center.x);
    // Contacts
    CHECK(carouselHit(g, middle.center, 2, 2) == "carousel:item:0");
    CHECK(carouselHit(g, {right.center.x + right.visibleWidth * 0.4f, right.center.y}, 2, 2) == "carousel:item:1");
    CHECK(carouselHit(g, {g.previous.cx(), g.previous.cy()}, 2, 2) == "carousel:previous");
    CHECK(carouselHit(g, {g.next.cx(), g.next.cy()}, 2, 2) == "carousel:next");
    CHECK(carouselHit(g, {right.center.x + right.visibleWidth * 0.4f, right.center.y}, 2, 0) == "carousel");
    CHECK(carouselHit(g, {-5, -5}, 2, 2).empty());
    // Texte écrit sur le CD vierge : deux lignes au plus, « … » au bout
    CHECK(carouselTextLines("Miles Davis", 16) == (std::vector<std::string>{"Miles Davis"}));
    CHECK(carouselTextLines("The Very Best Of Everything Ever", 12) ==
          (std::vector<std::string>{"The Very", "Best Of\xE2\x80\xA6"}));
    CHECK(carouselTextLines("Supercalifragilisticexpialidocious", 10).size() == 2);
    CHECK(carouselTextLines("  ", 10).empty());
    CHECK(carouselTextLines("Été à Paris", 20) == (std::vector<std::string>{"Été à Paris"}));
    // Contacts dans le carrousel : toucher, glissement, molette
    cdpusb::UsbView view;
    view.power = true;
    view.screen = cdpusb::Screen::Carousel;
    for (const int offset : {-1, 0, 1}) {
        cdpusb::CarouselItemView item;
        item.offset = offset;
        view.carousel.items.push_back(item);
    }
    FlatProjection flat;
    UsbInteraction touch(layout);
    double clock = 0;
    touch.setClock([&clock] { return clock; });
    Inputs out;
    touch.pointerDown(middle.center, view, flat, out);
    CHECK(out.empty());                                                 // rien avant de savoir si le doigt glisse
    touch.pointerUp(middle.center, view, flat, out);
    CHECK(out.size() == 2 && out[0].type == cdpusb::UsbInput::Type::PointerDown && out[1].text == "carousel:item:0");
    out.clear();
    // Glissement lent, relâché bien après : pas d'inertie
    touch.pointerDown(middle.center, view, flat, out);
    clock += 500;
    touch.pointerMove({middle.center.x - g.side * 0.7f, middle.center.y}, view, flat, out);
    clock += 500;
    touch.pointerUp({middle.center.x - g.side * 0.7f, middle.center.y}, view, flat, out);
    CHECK(out.size() == 2 && out[0].type == cdpusb::UsbInput::Type::Wheel && out[0].text == "carousel" &&
          out[0].index == 1);                                           // vers la gauche : l'album suivant
    out.clear();
    // Lancer rapide vers la droite : la vitesse ajoute des albums, au plus inertie_max
    const auto& style = usbStyle().carousel;
    touch.pointerDown(middle.center, view, flat, out);
    clock += 20;
    touch.pointerMove({middle.center.x + g.side * 0.4f, middle.center.y}, view, flat, out);
    clock += 20;
    touch.pointerMove({middle.center.x + g.side * 0.8f, middle.center.y}, view, flat, out);
    clock += 5;
    touch.pointerUp({middle.center.x + g.side * 0.8f, middle.center.y}, view, flat, out);
    CHECK(static_cast<int>(out.size()) == 2 + style.inertiaMax);
    for (const auto& input : out) {
        CHECK(input.type == cdpusb::UsbInput::Type::Wheel && input.index == -1);
    }
    out.clear();
    // Doigt arrêté avant le relâchement : rien de plus que le glissement
    touch.pointerDown(middle.center, view, flat, out);
    clock += 20;
    touch.pointerMove({middle.center.x - g.side * 0.7f, middle.center.y}, view, flat, out);
    for (int i = 0; i < 10; ++i) {
        clock += 20;
        touch.pointerMove({middle.center.x - g.side * 0.7f, middle.center.y}, view, flat, out);
    }
    touch.pointerUp({middle.center.x - g.side * 0.7f, middle.center.y}, view, flat, out);
    CHECK(out.size() == 2);
    out.clear();
    touch.wheel(middle.center, -1, view, flat, out);
    CHECK(out.size() == 1 && out[0].text == "carousel" && out[0].index == -1);
}

// Carrousel sur toute la fenêtre (issue #28) : géométrie calculée sur la zone visible de la fenêtre,
// qui peut déborder de la scène ; contacts lus dans cette zone
void testCarouselWindow() {
    const UsbCarouselStyle& style = usbStyle().carousel;
    // Zone visible : la scène à l'échelle 2, décalée de (100, 50) dans une fenêtre 1200 x 800
    const Rect visible = visibleArea(2.0f, 100.0f, 50.0f, 1200.0f, 800.0f);
    CHECK(visible.x == -50 && visible.y == -25 && visible.w == 600 && visible.h == 400);
    const Rect unscaled = visibleArea(0, 10, 10, 640, 480);              // échelle inconnue : la fenêtre
    CHECK(unscaled.x == 0 && unscaled.y == 0 && unscaled.w == 640 && unscaled.h == 480);

    // La pochette centrale suit la plus petite des deux proportions, au centre de la zone
    const Rect landscape{0, 0, 1000, 600}, portrait{-20, -300, 600, 1024};
    const CarouselGeometry wide = carouselGeometry(landscape), tall = carouselGeometry(portrait);
    CHECK(wide.panel.w == 1000 && wide.side == 600 * style.sideByHeight);
    CHECK(tall.side == 600 * style.sideByWidth);                         // portrait : limitée par la largeur
    CHECK(tall.center.x == portrait.cx() && tall.center.y == portrait.y + portrait.h * style.centerY);
    for (const CarouselGeometry* g : {&wide, &tall}) {
        CHECK(g->panel.contains({g->previous.cx(), g->previous.cy()}) && g->panel.contains({g->next.cx(), g->next.cy()}));
        CHECK(std::abs(g->previous.cy() - g->center.y) < 0.01f && g->next.cx() > g->center.x);
        CHECK(g->floorY == g->center.y + g->side / 2);
    }
    // Dans la bande compacte de la pile (1920 x 300), le carrousel était petit ; plein fenêtre, il grandit
    FacadeLayout compact;
    std::string error;
    CHECK(parseFacadeLayout(builtInCompactLayoutJson(), compact, error));
    const CarouselGeometry inStrip = carouselGeometry(compact);
    const CarouselGeometry fullWindow = carouselGeometry(Rect{0, -390, 1920, 1080});
    CHECK(inStrip.side < 300 && fullWindow.side > inStrip.side * 3);

    // Contacts : lus en coordonnées de scène dans la zone, hors de la scène comprise
    const FacadeLayout layout = builtIn();
    UsbView view;
    view.power = true;
    view.screen = Screen::Carousel;
    for (const int offset : {-1, 0, 1}) {
        cdpusb::CarouselItemView item;
        item.offset = offset;
        view.carousel.items.push_back(item);
    }
    FlatProjection flat;
    UsbInteraction touch(layout);
    const Point outside{-30, -10};                                       // hors de la scène 1024 x 600
    CHECK(touch.hitTest(outside, view, flat).empty());                   // sans zone : la scène seule
    touch.setCarouselArea(Rect{-100, -60, 1224, 720});
    CHECK(touch.hitTest(outside, view, flat) == "carousel");             // dans la zone : le fond
    const CarouselGeometry g = touch.carouselGeometry();
    CHECK(g.panel.x == -100 && g.panel.h == 720);
    CHECK(touch.hitTest(g.center, view, flat) == "carousel:item:0");
    CHECK(touch.hitTest({g.previous.cx(), g.previous.cy()}, view, flat) == "carousel:previous");
    CHECK(touch.hitTest({g.next.cx(), g.next.cy()}, view, flat) == "carousel:next");
    // Le toucher de la pochette centrale, hors de la scène, est transmis comme dans la scène
    touch.setCarouselArea(Rect{500, 0, 1000, 600});                      // zone entièrement à droite de la scène
    const CarouselGeometry shifted = touch.carouselGeometry();
    Inputs out;
    touch.pointerDown(shifted.center, view, flat, out);
    touch.pointerUp(shifted.center, view, flat, out);
    CHECK(out.size() == 2 && out[0].type == UsbInput::Type::PointerDown && out[1].text == "carousel:item:0");
    // Le pas du glissement suit la taille de la pochette de cette zone
    out.clear();
    double clock = 0;
    touch.setClock([&clock] { return clock; });
    touch.pointerDown(shifted.center, view, flat, out);
    clock += 500;
    touch.pointerMove({shifted.center.x - shifted.side * 0.7f, shifted.center.y}, view, flat, out);
    clock += 500;
    touch.pointerUp({shifted.center.x - shifted.side * 0.7f, shifted.center.y}, view, flat, out);
    CHECK(out.size() == 2 && out[0].type == UsbInput::Type::Wheel && out[0].index == 1);
}

int main() {
    testCarouselGeometry();
    testCarouselWindow();
    testLcdPress();
    testLcdKeyMenuAndHelp();
    testLayout();
    testLayoutErrors();
    testLcd();
    testKeys();
    testStandby();
    testSlider();
    testMuteAndWheel();
    return TEST_RESULT();
}

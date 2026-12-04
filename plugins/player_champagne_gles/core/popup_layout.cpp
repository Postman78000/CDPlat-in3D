#include "plugins/common/ui_pack/messages.h"
#include "popup_layout.h"

#include <algorithm>
#include <cmath>

namespace cdp3d {

PopupLayouts::PopupLayouts(const SceneLayout& layout) {
    // Liste Bluetooth
    bt.panel = layout.btPopup;
    float lineHeight = 0;
    for (size_t i = 1; i < layout.btLines.size(); ++i) {
        const float delta = layout.btLines[i].y - layout.btLines[i - 1].y;
        if (delta > 0 && (lineHeight == 0 || delta < lineHeight)) {
            lineHeight = delta;
        }
    }
    if (lineHeight == 0) {
        lineHeight = std::max(1.0f, std::floor((bt.panel.h - 20) /
                                               std::max<float>(1, static_cast<float>(layout.btLines.size()))));
    }
    bt.lineHeight = lineHeight;
    for (const Point& at : layout.btLines) {
        bt.lines.push_back({at.x, at.y, std::max(0.0f, bt.panel.x + bt.panel.w - 10 - at.x),
                            lineHeight});
    }

    // Pavé du code PIN : 3 colonnes x 4 rangées
    pin.panel = layout.btPopup;
    const Rect& p = pin.panel;
    pin.title = {p.x + 20, p.y + 12, p.w - 40, 20};
    pin.digits = {p.x + 20, p.y + 44, p.w - 40, 28};
    const float gap = 10;
    const float keyWidth = std::max(24.0f, std::floor((p.w - 40 - gap * 2) / 3));
    const float keyHeight = std::max(24.0f, std::floor((p.h - 84 - 16 - gap * 3) / 4));
    // Identifiants des touches (protocole de l'interface web, partagé avec le contrôleur) et textes affichés
    const char* const ids[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "EFF", "0", "OK"};
    for (int i = 0; i < 12; ++i) {
        const std::string id = ids[i];
        const std::string label = id == "EFF"  ? cdpack::text("popup.pin.effacer")
                                  : id == "OK" ? cdpack::text("popup.pin.valider")
                                               : id;
        pin.keys.push_back({"pin:" + id, label,
                            {p.x + 18 + static_cast<float>(i % 3) * (keyWidth + gap),
                             p.y + 82 + static_cast<float>(i / 3) * (keyHeight + gap),
                             keyWidth, keyHeight}});
    }

    // Apprentissage IR
    ir.panel = layout.irPopup;
    const Rect& r = ir.panel;
    const float width = r.w - 20;
    const float rowHeight = std::max(16.0f, std::floor((r.h - 20 - 64 - 6) / 4));
    for (int row = 0; row < 3; ++row) {
        ir.rows.push_back({r.x + 10, r.y + 10 + static_cast<float>(row) * (rowHeight + 2),
                           width, rowHeight});
    }
    const float boxWidth = std::max(160.0f, std::floor((r.w - 60) / 2));
    const float startX = std::floor((r.w - (boxWidth * 2 + 20)) / 2);
    ir.keys.push_back({"ir:validate", cdpack::text("cd.fenetre.ir.valider"), {r.x + startX, r.y + r.h - 80, boxWidth, 70}});
    ir.keys.push_back(
        {"ir:cancel", cdpack::text("cd.fenetre.ir.annuler"), {r.x + startX + boxWidth + 20, r.y + r.h - 80, boxWidth, 70}});
}

} // namespace cdp3d

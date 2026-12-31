// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace VcsTutorial {
inline constexpr char turfKey[] = "SL_TURF";
inline constexpr char climbKey[] = "SL_CLMB";
inline constexpr char crouchKey[] = "SL_DUCK";
inline constexpr char diveKey[] = "SL_DIVE";

inline constexpr bool isMovementHelp(std::string_view key) {
    return key == climbKey || key == crouchKey || key == diveKey;
}

inline constexpr bool isExtendedHelp(std::string_view key) {
    return isMovementHelp(key) || key == turfKey;
}

inline std::u16string fallbackText(const std::string& key, const std::filesystem::path& gameTextFile) {
    if (!isExtendedHelp(key))
        return {key.begin(), key.end()};
    struct Translation {
        const wchar_t* language;
        const char16_t* turf;
        const char16_t* climb;
        const char16_t* crouch;
        const char16_t* dive;
    };
    static constexpr Translation translations[] = {
        {L"ENGLISH",
            u"Look for colored areas on your radar on the mainland. On foot, quickly take out three members of the gang that holds the area. Fight off three waves to claim it. Defend it to keep earning money every day.",
            u"Press ~k~~PED_JUMPING~ to jump over low obstacles. To climb a wall, face it and jump toward the edge. Once you grab on, jump again to pull yourself up.",
            u"Press ~k~~PED_DUCK~ to crouch. You can move while crouched. Press it again to stand up when there’s room.",
            u"Press ~k~~PED_DIVE~ to dive under the gunfire. Swim away from the boat and press ~k~~PED_SURFACE~ to come up for air."},
        {L"FRENCH",
            u"Sur le continent, repère les zones colorées sur ton radar. À pied, élimine vite trois membres du gang qui tient le quartier. Repousse trois vagues pour prendre le territoire. Défends-le pour toucher de l’argent chaque jour.",
            u"Appuie sur ~k~~PED_JUMPING~ pour sauter les obstacles bas. Pour escalader un mur, saute vers le rebord. Une fois accroché, saute de nouveau pour te hisser.",
            u"Appuie sur ~k~~PED_DUCK~ pour t’accroupir. Tu peux avancer ainsi. Appuie de nouveau pour te relever quand tu as assez de place.",
            u"Appuie sur ~k~~PED_DIVE~ pour plonger et éviter les tirs. Éloigne-toi du bateau à la nage, puis appuie sur ~k~~PED_SURFACE~ pour reprendre ton souffle."},
        {L"GERMAN",
            u"Achte auf die farbigen Gebiete auf dem Festland. Schalte zu Fuß kurz hintereinander drei Mitglieder der Gang aus, der das Gebiet gehört. Wehre drei Angriffswellen ab, um es zu übernehmen. Verteidige es, dann bringt es dir täglich Geld.",
            u"Drücke ~k~~PED_JUMPING~, um über niedrige Hindernisse zu springen. Spring zur Kante einer Mauer. Wenn du dich festhältst, spring noch einmal, um dich hochzuziehen.",
            u"Drücke ~k~~PED_DUCK~, um in die Hocke zu gehen. Du kannst dich geduckt bewegen. Drücke erneut, um aufzustehen, sobald du Platz hast.",
            u"Drücke ~k~~PED_DIVE~, um unter Beschuss abzutauchen. Schwimm vom Boot weg und drücke ~k~~PED_SURFACE~, um Luft zu holen."},
        {L"ITALIAN",
            u"Sulla terraferma, cerca le zone colorate sul radar. A piedi, elimina in poco tempo tre membri della gang che controlla la zona. Respingi tre ondate per conquistarla. Difendila per guadagnare ogni giorno.",
            u"Premi ~k~~PED_JUMPING~ per saltare gli ostacoli bassi. Per scalare un muro, salta verso il bordo. Quando sei aggrappato, salta di nuovo per tirarti su.",
            u"Premi ~k~~PED_DUCK~ per accovacciarti. Puoi muoverti anche così. Premi di nuovo per rialzarti quando hai spazio.",
            u"Premi ~k~~PED_DIVE~ per immergerti ed evitare i colpi. Nuota lontano dalla barca e premi ~k~~PED_SURFACE~ per tornare a respirare."},
        {L"SPANISH",
            u"Busca las zonas de color en el radar del continente. A pie, elimina en poco tiempo a tres miembros de la banda que controla la zona. Repele tres oleadas para conquistarla. Defiéndela para cobrar cada día.",
            u"Pulsa ~k~~PED_JUMPING~ para saltar obstáculos bajos. Para trepar por un muro, salta hacia el borde. Cuando te agarres, vuelve a saltar para subir.",
            u"Pulsa ~k~~PED_DUCK~ para agacharte. Puedes moverte así. Vuelve a pulsar para levantarte cuando haya espacio.",
            u"Pulsa ~k~~PED_DIVE~ para sumergirte y esquivar los disparos. Aléjate del barco a nado y pulsa ~k~~PED_SURFACE~ para salir a respirar."},
        {L"RUSSIAN",
            u"На материке районы банд отмечены цветом на радаре. Пешком быстро убей троих членов банды в их районе. Отбей три волны атак, чтобы захватить район. Защищай его, и он будет приносить деньги каждый день.",
            u"Нажми ~k~~PED_JUMPING~, чтобы перепрыгнуть невысокое препятствие. Чтобы забраться на стену, прыгни к краю. Ухватившись, прыгни ещё раз, чтобы подтянуться.",
            u"Нажми ~k~~PED_DUCK~, чтобы присесть. Так тоже можно ходить. Нажми ещё раз, чтобы встать, когда над головой будет достаточно места.",
            u"Нажми ~k~~PED_DIVE~, чтобы нырнуть и укрыться от огня. Отплыви от лодки и нажми ~k~~PED_SURFACE~, чтобы подняться за воздухом."},
    };
    auto language = gameTextFile.stem().wstring();
    for (auto& c : language) if (c >= L'a' && c <= L'z') c -= L'a' - L'A';
    const auto* selected = &translations[0];
    for (const auto& row : translations) {
        if (language == row.language) { selected = &row; break; }
    }
    if (key == climbKey) return selected->climb;
    if (key == crouchKey) return selected->crouch;
    if (key == diveKey) return selected->dive;
    return selected->turf;
}
}

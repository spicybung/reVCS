// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

enum class eExtendedSaMode { Off, Normal, Advanced, RageIV };

inline eExtendedSaMode ExtendedSaMode(bool enabled,bool advanced,bool weighted=false) {
    if(weighted)return eExtendedSaMode::RageIV;
    return !enabled?eExtendedSaMode::Off:
        advanced?eExtendedSaMode::Advanced:eExtendedSaMode::Normal;
}

inline const char* ExtendedSaModeName(eExtendedSaMode mode) {
    switch(mode) {
    case eExtendedSaMode::Normal:return "Normal";
    case eExtendedSaMode::Advanced:return "Advanced";
    case eExtendedSaMode::RageIV:return "RAGE IV";
    default:return "Off";
    }
}

// # Settings files keep the original mode tokens, including the older meaning of Advanced.
inline const char* ExtendedSaModeLabel(eExtendedSaMode mode) {
    switch(mode) {
    case eExtendedSaMode::Normal:return "Standard";
    case eExtendedSaMode::Advanced:return "Intermediate";
    case eExtendedSaMode::RageIV:return "Advanced";
    default:return "Off";
    }
}

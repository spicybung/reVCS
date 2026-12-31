// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

inline std::string StatsMenuNumber(double value, unsigned decimals = 0) {
    if (!std::isfinite(value)) value = 0;
    if (std::fabs(value) < 0.000001) value = 0;
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::fixed << std::setprecision(int(decimals)) << value;
    return stream.str();
}

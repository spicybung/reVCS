// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>

inline int32_t VisibleMoneyStep(int32_t visible,int32_t money) {
    const int64_t difference=int64_t(money)-visible;
    const int64_t magnitude=difference<0?-difference:difference;
    if(!magnitude)return visible;
    const int32_t step=magnitude>100000?12345:magnitude>10000?1234:
        magnitude>1000?123:magnitude>50?42:1;
    return int32_t(int64_t(visible)+(difference<0?-step:step));
}

struct CMoneyCounter {
    int32_t visibleMoney=0;
    uint32_t armourLostAt=0;
    bool moneyInitialized=false;

    void resetMoney(int32_t money) {visibleMoney=money;moneyInitialized=true;}
    void advanceMoney(int32_t money) {
        if(!moneyInitialized)resetMoney(money);
        else visibleMoney=VisibleMoneyStep(visibleMoney,money);
    }
};

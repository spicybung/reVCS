// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct CWaitAnimationDefinition {
    int32_t state;
    const char* bank;
    const char* clip;
    bool repeat;
    bool partial=true;
};
inline constexpr std::array<CWaitAnimationDefinition,8> WaitAnimations{{
    {3,"ped","roadcross",true},
    {14,"ped","duck_down",false},
    {19,"ped","idle_chat",true},
    {21,"ped","seat_down",false},
    {23,"ped","seat_up",false},
    {24,"ped","seat_idle",true},
    {25,"ped","ATM",false},
    {35,"ped","handsup",false},
}};
inline const CWaitAnimationDefinition* VcsWaitAnimation(int32_t state) {
    const auto found=std::find_if(WaitAnimations.begin(),WaitAnimations.end(),
        [state](const auto& definition){return definition.state==state;});
    return found==WaitAnimations.end()?nullptr:&*found;
}
inline std::vector<std::string> AnimationBankClips(const std::string& bank) {
    std::vector<std::string> names;
    for(const auto& definition:WaitAnimations)if(bank==definition.bank)names.push_back(definition.clip);
    std::sort(names.begin(),names.end());names.erase(std::unique(names.begin(),names.end()),names.end());
    return names;
}

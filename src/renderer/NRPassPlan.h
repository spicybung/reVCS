// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "DLSS.h"

template<class Image,class Evaluate,class Publish>
bool RunNeuralPasses(unsigned requested,Image initial,Evaluate evaluate,Publish publish) {
    Image source=initial;
    for(unsigned index=0;index<NeuralPassCount(requested);++index) {
        Image output{};
        if(!evaluate(index,source,output)||!output||output==source)return false;
        source=output;
    }
    publish(source);
    return true;
}

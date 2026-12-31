// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "SceneVoice.h"
#include <algorithm>
#include <iterator>
#include <string_view>

namespace VcsCutsceneSpeakers {
enum class Speaker { Vic, Other, Uncertain };

struct CueEdit {
    std::string_view key;
    uint32_t originalStart,originalEnd,start,end;
    Speaker speaker;
};

// # Checked against the native VCS mix. Keep gaps between speakers unprocessed.
inline constexpr CueEdit cueEdits[]{
    {"MBYB103",2783,3400,2910,3100,Speaker::Vic},
    {"MDAC109",42017,42754,42017,42754,Speaker::Other},
    {"MDAC110",49756,50497,49756,50497,Speaker::Other},
    {"MDAC111",50497,51855,50497,51855,Speaker::Other},
    {"MDAC113",55302,56237,55302,55580,Speaker::Vic},
    {"MDAC113",55302,56237,55800,56195,Speaker::Vic},
    {"MDAC118",69027,72657,69027,69427,Speaker::Vic},
    {"MDAC118",69027,72657,69737,70166,Speaker::Vic},
    {"MDAC118",69027,72657,71100,72657,Speaker::Vic},
    {"MDAC121",85831,88699,85831,86536,Speaker::Vic},
    {"MDAC121",85831,88699,87554,88699,Speaker::Vic},
    {"MDAC214",38730,40391,39212,40092,Speaker::Vic},
    {"MDAC218",10411,11331,10457,11331,Speaker::Vic},
    {"MDAC307",32042,35474,32189,32560,Speaker::Vic},
    {"MDAC307",32042,35474,32620,35435,Speaker::Other},
    {"MDAC308",35474,37563,35580,36260,Speaker::Vic},
    {"MDAC308",35474,37563,36920,37447,Speaker::Vic},
    {"MDAC405",15542,15969,15542,15969,Speaker::Vic},
    {"MDAC416",63089,68838,63089,63706,Speaker::Vic},
    {"MDAC416",63089,68838,64480,65617,Speaker::Vic},
    {"MDAC416",63089,68838,65739,68838,Speaker::Vic},
    {"MDAC418",19210,21764,19470,20887,Speaker::Vic},
    {"MDAC503",16488,17512,16488,17512,Speaker::Vic},
    {"MDAC506",25588,28130,25846,28130,Speaker::Vic},
    {"MDAC508",35314,40700,38460,40700,Speaker::Vic},
    {"MDAC509",43655,44859,43655,44521,Speaker::Other},
    {"MDAC514",61007,62514,61310,62514,Speaker::Vic},
    {"MJRA211",45685,46120,45685,46120,Speaker::Vic},
    {"MJRA213",54009,56302,54009,56302,Speaker::Vic},
    {"MJRA215",62439,63253,62439,63253,Speaker::Vic},
    {"MJRA310",50285,50876,50285,50876,Speaker::Vic},
    {"MJRA315",81912,83474,82280,83474,Speaker::Vic},
    {"MJRA325",110068,110856,110068,110856,Speaker::Uncertain},
    {"MLNB102",16570,18945,16570,16972,Speaker::Vic},
    {"MLNB102",16570,18945,17858,18945,Speaker::Vic},
    {"MLNB121",78649,81956,78649,79072,Speaker::Vic},
    {"MLNB121",78649,81956,79303,79696,Speaker::Vic},
    {"MLNB121",78649,81956,80524,80913,Speaker::Vic},
    {"MLNB121",78649,81956,81045,81956,Speaker::Vic},
    {"MLNB122",83210,84102,83210,84102,Speaker::Other},
    {"MLNB212",47200,48456,47200,48456,Speaker::Vic},
    {"MLNB402",2080,2427,2080,2427,Speaker::Vic},
    {"MLNB406",8763,10850,8763,10850,Speaker::Vic},
    {"MLNB408",19460,20508,19460,20508,Speaker::Vic},
    {"MLNB413",33188,33980,33188,33980,Speaker::Other},
    {"MLNB509",27926,29592,27926,29592,Speaker::Other},
    {"MLNB510",29592,30714,29680,30665,Speaker::Vic},
    {"MLNB521",72207,72726,72207,72726,Speaker::Vic},
    {"MLNB523",35480,36556,35480,36556,Speaker::Vic},
    {"MLNC111",45878,48120,45878,48120,Speaker::Uncertain},
    {"MLNC301",3332,6769,3332,6769,Speaker::Vic},
    {"MLNC310",38645,39000,38645,39000,Speaker::Vic},
    {"MLNC317",81984,82702,81984,82702,Speaker::Vic},
    {"MLNC403",8238,9587,8238,9587,Speaker::Other},
    {"MLNC405",11280,11942,11280,11942,Speaker::Other},
    {"MLNC514",77883,78511,77883,78511,Speaker::Vic},
    {"MLNC609",40422,45745,40422,45745,Speaker::Other},
    {"MLNC624",103037,103971,103037,103971,Speaker::Vic},
    {"MLNC802",10535,11372,10535,11372,Speaker::Vic},
    {"MLNC804",14877,15517,14877,15517,Speaker::Vic},
    {"MLNC808",40927,41691,40927,41691,Speaker::Vic},
    {"MLNC811",46812,47196,46812,47196,Speaker::Vic},
    {"MLNC813",50662,54764,50662,54764,Speaker::Vic},
    {"MLNC815",24496,25089,24496,25089,Speaker::Vic},
    {"MLNC818",38263,39725,38263,39725,Speaker::Vic},
    {"MLNCA02",1103,1973,1103,1973,Speaker::Other},
    {"MLNCA05",7626,9523,7626,9523,Speaker::Vic},
    {"MLNCA11",30146,30700,30146,30700,Speaker::Vic},
    {"MLNCA18",52720,55533,52720,55533,Speaker::Uncertain},
    {"MLNCB09",45197,47197,45197,47197,Speaker::Vic},
    {"MLUA106",23645,24271,23645,24271,Speaker::Other},
    {"MLUA115",89760,90714,89760,90714,Speaker::Vic},
    {"MLUA120",8232,9176,8232,9176,Speaker::Vic},
    {"MLUA124",22137,22813,22137,22813,Speaker::Vic},
    {"MLUA126",30592,31718,30592,31718,Speaker::Other},
    {"MLUA203",15584,18251,15584,18251,Speaker::Uncertain},
    {"MMNC208",44886,47174,45348,47174,Speaker::Vic},
    {"MMNC301",7808,8744,7808,8744,Speaker::Vic},
    {"MMNC308",49868,50800,49868,50800,Speaker::Other},
    {"MMNC311",65042,65908,65042,65908,Speaker::Vic},
    {"MMNC314",74043,74919,74043,74919,Speaker::Vic},
    {"MMNC510",31914,35519,32071,35410,Speaker::Vic},
    {"MMNC517",64087,64801,64087,64801,Speaker::Vic},
    {"MMNC609",42517,43329,42517,43329,Speaker::Other},
    {"MMNC615",63050,66752,63710,66740,Speaker::Vic},
    {"MMRA122",86957,87705,86957,87705,Speaker::Other},
    {"MMRA205",18000,18900,18000,18900,Speaker::Uncertain},
    {"MMRA212",47062,48031,47062,48031,Speaker::Other},
    {"MMRA223",19460,20200,19460,20200,Speaker::Other},
    {"MMRA224",20490,22290,20535,21005,Speaker::Vic},
    {"MMRA224",20490,22290,21520,22247,Speaker::Vic},
    {"MMRA503",11871,15988,12945,15960,Speaker::Vic},
    {"MMRA508",33872,35711,33872,34920,Speaker::Vic},
    {"MPIA105",17652,20235,17745,20235,Speaker::Vic},
    {"MPIA107",29989,34546,33710,34470,Speaker::Vic},
    {"MPIA110",61038,62345,61115,62345,Speaker::Vic},
    {"MPIA201",1322,5645,1420,1675,Speaker::Vic},
    {"MPIA201",1322,5645,2830,3475,Speaker::Vic},
    {"MPIA201",1322,5645,4675,5625,Speaker::Vic},
    {"MPIA205",22137,22887,22137,22722,Speaker::Vic},
    {"MPIA208",35922,38885,36043,36315,Speaker::Vic},
    {"MPIA208",35922,38885,36920,37275,Speaker::Vic},
    {"MPIA216",95804,96973,95975,96968,Speaker::Vic},
    {"MPIA302",9965,11390,10052,11380,Speaker::Vic},
    {"MPIA304",16652,18033,16732,18030,Speaker::Vic},
    {"MPIA310",38341,39338,38495,38764,Speaker::Vic},
    {"MPIA313",51225,52277,51225,52277,Speaker::Vic},
    {"MPIA407",27410,30704,27495,28430,Speaker::Vic},
    {"MPIA407",27410,30704,29625,30670,Speaker::Vic},
    {"MPIA409",35800,38455,36947,37438,Speaker::Vic},
    {"MRNC102",5415,6473,5415,6473,Speaker::Other},
    {"MRNC119",81511,93358,81511,93358,Speaker::Other},
    {"MRNC122",105581,106084,105581,105930,Speaker::Vic},
    {"MRNC123",106084,107614,106084,107614,Speaker::Other},
    {"MRNC124",108340,109153,108340,109153,Speaker::Vic},
    {"MRNC204",10331,11026,10331,11026,Speaker::Other},
    {"MRNC211",56670,57419,56670,57419,Speaker::Vic},
    {"MRNC213",59105,60229,59105,60229,Speaker::Vic},
    {"MRNC218",50239,51365,50239,51365,Speaker::Vic},
    {"MRNC220",71226,73164,71226,73164,Speaker::Vic},
    {"MRNC308",26872,28410,26872,28410,Speaker::Vic},
    {"MRNC315",47004,47826,47004,47826,Speaker::Vic},
    {"MRNC410",59162,62157,59162,62157,Speaker::Other},
    {"MRNC511",36714,43372,36714,43372,Speaker::Other},
    {"MRNC518",62254,63048,62254,63048,Speaker::Vic},
    {"MRNC604",14421,14888,14421,14888,Speaker::Vic},
    {"MRNC703",5585,6659,5585,6659,Speaker::Vic},
    {"MRNC713",53321,55969,53321,54650,Speaker::Vic},
    {"MUBB309",27929,31299,27929,31299,Speaker::Uncertain},
    {"MUBB402",2693,3858,2693,3858,Speaker::Other},
    {"MUBB419",59975,62996,59975,62996,Speaker::Other},
    {"MUBB421",64180,68181,64180,68181,Speaker::Other},
};

inline bool appendEditedCue(std::string_view key,uint32_t start,uint32_t end,Dialogue& output) {
    auto edit=std::lower_bound(std::begin(cueEdits),std::end(cueEdits),key,
        [](const CueEdit& item,std::string_view value){return item.key<value;});
    bool matched=false;
    for(;edit!=std::end(cueEdits)&&edit->key==key;++edit) {
        if(edit->originalStart!=start||edit->originalEnd!=end)continue;
        matched=true;
        if(edit->speaker!=Speaker::Uncertain)
            output.push_back({edit->start,edit->end,edit->speaker==Speaker::Vic});
    }
    return matched;
}
}

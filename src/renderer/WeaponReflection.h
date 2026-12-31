// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static bool VcsReflectionWeaponModel(const CModelFile& model) {
    if(gHdWeapons.owns(model))return true;
    for(const auto& asset:gWeaponAssets)
        if(&asset.model==&model)return true;
    const auto name=PickupVisualModelName(
        std::filesystem::path(model.sourcePath()).filename().string());
    if(name.empty())return false;
    for(const auto& asset:gWeaponAssets)
        if(PickupVisualModelName(asset.name)==name)return true;
    if(gActive||gDtzArchive.gameVariant()!=eDtzGameVariant::Vcs)return false;
    uint32_t modelId=0;
    if(!gDtzArchive.findModelIdByName(name,modelId))return false;
    const auto& bytes=gDtzArchive.unpackedBytes();
    for(const auto& block:gDtzArchive.dataBlocks()) {
        if(block.parser!="vcs-weapon-0x70-records"||block.rowSize!=0x70||
            block.rowCount==0||block.rowCount>64)continue;
        if(uint64_t(block.offset)+uint64_t(block.rowSize)*block.rowCount>bytes.size())continue;
        for(uint32_t row=1;row<block.rowCount;++row) {
            const size_t offset=size_t(block.offset)+size_t(row)*block.rowSize+0x60;
            const uint32_t nativeModel=uint32_t(bytes[offset])|
                (uint32_t(bytes[offset+1])<<8)|(uint32_t(bytes[offset+2])<<16)|
                (uint32_t(bytes[offset+3])<<24);
            if(nativeModel==modelId)return true;
        }
    }
    return false;
}

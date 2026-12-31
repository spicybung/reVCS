// # spicybung
// SPDX-License-Identifier: GPL-3.0-or-later

static void prepareStoriesWorld() {
    if(!WorldFiles.valid())return;
    auto files=WorldFiles.get();
    gAreaArchives=std::move(files.areas);
    gActiveAreaArchive=-1;
    ++gDtzWorldTextureGeneration;
    gNativeSceneryReport=std::move(files.report);
    gNativeSceneryStatus=std::move(files.sceneryStatus);
    gNativeSceneryNeedsRefresh=false;
    syncVcsConsoleLighting();
    std::string error;
    if(!gStoriesSky.loadNativeTimecycle(gDtzArchive.unpackedBytes(),true,gDtzArchive.isPsp(),error))
        gStoriesSkyDataStatus=error;
}

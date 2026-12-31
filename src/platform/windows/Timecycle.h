// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void loadEmbeddedVcsTimecycle() {
    HRSRC resource = FindResourceW(
        gInstance,
        MAKEINTRESOURCEW(IDR_VCS_TIMECYC),
        reinterpret_cast<LPCWSTR>(static_cast<ULONG_PTR>(10)) // RT_RCDATA = integer resource type 10
    );
    if (!resource) {
        gStoriesSkyDataStatus = "VCS lighting and weather data was not found. Using default colours.";
        return;
    }
    HGLOBAL loadedResource = LoadResource(gInstance, resource);
    DWORD resourceSize = SizeofResource(gInstance, resource);
    const char* resourceBytes = loadedResource ?
        static_cast<const char*>(LockResource(loadedResource)) : nullptr;
    if (!resourceBytes || resourceSize == 0) {
        gStoriesSkyDataStatus = "VCS lighting and weather data is empty. Using default colours.";
        return;
    }

    std::string error;
    if (!gStoriesSky.loadVcsTimecycleText(std::string(resourceBytes, resourceSize), error)) {
        gStoriesSkyDataStatus = error;
        return;
    }
    gStoriesSkyDataStatus = "Embedded VCS timecycle loaded.";
}

// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

static void setOpenGlRenderMode(eOpenGlRenderMode mode) {
    gOpenGlRenderMode = mode;
    if (gPreview) InvalidateRect(gPreview, nullptr, FALSE);
}

static bool MapViewerActive() {
    if(gActive)return false;
    if(gMode==eMode::DtzArchive)return gDtzEmbeddedPreviewKind==DtzEmbeddedPreviewKind::None;
    return gMode==eMode::ArchiveFile&&gArchiveBrowser.hasLvzContext();
}


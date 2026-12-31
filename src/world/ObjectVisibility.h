// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// # Original Soldier uses visible area 2 while drawing ordinary area-0 props. The complete native area predicate is still under investigation.
inline bool VcsScriptObjectAreaVisible(int objectArea, int visibleArea) {
    return objectArea == visibleArea || (objectArea == 0 && visibleArea == 2);
}

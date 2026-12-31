// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

class CMessageFairness {
public:
    bool prioritizeInput(bool liveTestActive, bool frameDue) const {
        return !liveTestActive && frameDue && inputMessages_ < maxInputMessages;
    }

    void dispatchedInput() {
        if (inputMessages_ < maxInputMessages) ++inputMessages_;
    }

    void renderedFrame() { inputMessages_ = 0; }
    void reset() { inputMessages_ = 0; }

private:
    static constexpr unsigned maxInputMessages = 8;
    unsigned inputMessages_ = 0;
};

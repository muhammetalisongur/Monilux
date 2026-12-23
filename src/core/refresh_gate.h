#pragma once

namespace monilux {

// Keeps one monitor reading in flight and rejects a reading that a later change made stale.
class RefreshGate {
public:
    // true: start a reading now. false: one is already on its way.
    bool request();
    // The user (or the display setup) changed something.
    void changed();
    // A reading arrived. false: it is stale, read again (request() it).
    bool accept();
    bool pending() const { return pending_; }

private:
    bool pending_ = false;
    bool stale_ = false;
};

}  // namespace monilux

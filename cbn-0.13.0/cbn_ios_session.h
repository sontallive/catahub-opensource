#pragma once
#include <memory>

// The process-global loader owns raw game/map/grid listener pointers and worker
// futures. Join workers before restarting its lifetime; never retain references
// to a destroyed game in the next embedded session.
template<class Loader> void cbn_ios_reset_loader(Loader &loader) {
    loader.drain_lazy_loads();
    std::destroy_at(&loader);
    std::construct_at(&loader);
}

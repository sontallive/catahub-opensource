#pragma once
#include <memory>
#include <utility>

// Cache constructors capture resource/profile paths. Recreate after each session,
// including failed initialization, rather than retaining the first profile forever.
template<class T> class cata_ios_session_cache {
    std::unique_ptr<T> value;
public:
    template<class... Args> T &get(Args &&...args) {
        if (!value) value = std::make_unique<T>(std::forward<Args>(args)...);
        return *value;
    }
    void reset() noexcept { value.reset(); }
};

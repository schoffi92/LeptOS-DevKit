#ifndef BACKENDS_LEPTOS_H
#define BACKENDS_LEPTOS_H

#include "base.h"

/* LeptOS's playback service, audiod, through libgfx's <audio.h>
 * (ports/openal). */
struct LeptosBackendFactory final : public BackendFactory {
public:
    auto init() -> bool final;

    auto querySupport(BackendType type) -> bool final;

    auto enumerate(BackendType type) -> std::vector<std::string> final;

    auto createBackend(DeviceBase *device, BackendType type) -> BackendPtr final;

    static auto getFactory() -> BackendFactory&;
};

#endif /* BACKENDS_LEPTOS_H */

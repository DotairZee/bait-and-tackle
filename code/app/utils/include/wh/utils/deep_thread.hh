// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <memory>

namespace wh::utils {

// A thread with a stack deep enough to play or load a match on: 8 MB, on
// Windows the size the program's own is linked with (wormhead's is 8 MB too).
// A thread left to the system's choice has 512 KB on macOS, which a match
// played ahead overruns. Destroying it waits for its work, which must not
// throw.
class DeepThread {
public:
    // Throws std::system_error when the system has no thread to give.
    explicit DeepThread(std::function<void()>&& work);

private:
    struct Running;

    struct Join {
        void operator()(Running* running) const;
    };

    std::unique_ptr<Running, Join> running_;
};

}  // namespace wh::utils

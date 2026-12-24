#pragma once
// The launcher's pictures, all of them made here, by arithmetic, when it
// starts: nothing of the game's is in it.
#include "canvas.h"

namespace scenery
{
    inline constexpr int kDrift = 40;       // columns a panel's pictures have beside the ones shown

    // Opaque, for behind everything.
    void Backdrop(ui::Picture& out, int width, int height);
    // What is far (opaque) and what is near (its colours times its opacity),
    // each kDrift wider than the panel.
    void City(ui::Picture& far, ui::Picture& near, int width, int height);
    void Woods(ui::Picture& far, ui::Picture& near, int width, int height);
}

#pragma once

namespace particles {
// Session preference. Gameplay simulation and script handles remain active.
inline bool enabled = true;
inline bool flames = true;
inline bool visible(bool flame) { return flame ? flames : enabled; }
}

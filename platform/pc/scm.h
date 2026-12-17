#pragma once

namespace scm { class Vm; struct WorldRules; }

namespace pc_scm {
scm::Vm& runtime();
const scm::WorldRules& rules();
bool controlEnabled();
}

#pragma once
#include <functional>

namespace avocado_bridge {
// Called by the vendored CDROM when it wants to raise the CDROM IRQ line
// (on a new pending interrupt, i.e. edge triggered).
extern std::function<void()> trigger_cdrom_interrupt;
}

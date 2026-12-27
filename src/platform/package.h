#pragma once

namespace monilux {

// Running from an MSIX package. Windows then keeps what is written to the registry to the
// package itself: a Run entry starts nothing and the night light never hears of a change.
bool is_packaged();

// The startup task of the package's manifest, which takes the place of the Run entry.
bool startup_task_enabled();
// False when Windows does not allow it: the user turned it off there, or a policy did.
bool set_startup_task(bool enabled);

}  // namespace monilux

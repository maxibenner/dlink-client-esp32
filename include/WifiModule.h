#pragma once

namespace WifiModule {
// Return false from progress() to cancel association.
enum class Connection { Connected, Cancelled, Failed };
Connection connect(bool (*progress)());
void disconnect();
}

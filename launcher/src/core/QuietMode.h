#pragma once

// While a game runs in its own window the launcher steps aside (Reloaded, plan 2).
namespace QuietMode {
void enter();
void leave();
bool active();
}

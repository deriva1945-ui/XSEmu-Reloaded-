#pragma once

#include <QString>

class QWidget;
class Services;
struct RunnerSpec;

// XSEmu Reloaded: the editor of larp's controls.ini (core/ControlsIni): the shared file or one game's
// own, each key with what the example file says of it. Opened from the runner's card on Runners.
// titleId: the game to start on; empty: the shared file.
void openControlsEditor(QWidget* window, Services& services, const RunnerSpec& spec, const QString& titleId = {});

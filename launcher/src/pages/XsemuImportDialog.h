#pragma once

// XSEmu Reloaded: "Import from XSEmu": what the original XSEmu launcher kept on this PC (XsemuImport),
// listed with its sizes, then copied on a worker thread, each file checked, with its progress and what
// it did. Opened from the Runners page and from the installs Quick Start and Runners find.

class QWidget;
class Services;

// Whether an XSEmu folder is on this PC (cheap: no walk).
bool xsemuImportAvailable();
void openXsemuImport(QWidget* window, Services& services);

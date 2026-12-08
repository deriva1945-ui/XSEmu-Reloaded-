#pragma once

// XSEmu Reloaded (2026-12-08): what a release says it changes, shown in the dialog that asks before
// an update (the launcher's and a runner's), so nothing is installed without the player having seen it.
//
//   d->body()->addWidget(ReleaseNotes::make(entry.notes, entry.pageUrl));

#include <QString>

class QWidget;

namespace ReleaseNotes {

// A heading, the release's notes (Markdown, scrollable, links open in the browser) and a link to its
// page. With no notes it says the release published none, and still links its page when there is one.
QWidget* make(const QString& markdown, const QString& pageUrl);

}

#pragma once

class QWidget;
class Services;
struct RunnerSpec;

// XSEmu Reloaded: the problems the runner's issue tracker has open for this PC's graphics card
// (KnownIssues). The search goes out only when this opens, with the card's model and nothing else.
void openKnownIssues(QWidget* window, Services& services, const RunnerSpec& spec);

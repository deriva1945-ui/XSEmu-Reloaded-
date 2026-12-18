#pragma once

#include "widgets/PlayRail.h"

#include <QList>
#include <QString>

struct Game;
class Services;

// "Antes de jugar": what a game needs before Play, node by node (Runner, Gamepad, Shaders, Saves,
// Mods), with the amber note when only the shaders are short. The game's details page draws it as the
// rail; the library's list sums it up in five cells and a word, and its card draws the rail too.
//   const PlayReadiness::Result r = PlayReadiness::compute(services, game);
//   rail->setNodes(r.nodes);
namespace PlayReadiness {

enum Node { Runner = 0, Gamepad = 1, Shaders = 2, Saves = 3, Mods = 4 };

struct Result {
    QList<PlayRail::Node> nodes;
    QString note;       // empty: no note
    QString noteAction; // "Warm up now" when the launcher warms up
    bool runs = false;  // the runner the game starts with is installed and can run
};

Result compute(Services& s, const Game& game);

// The list's one word on it: "Ready", "Almost ready", "No shaders yet", "Runner not installed"...
QString summary(const Result& r);

}

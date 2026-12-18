#include "PlayReadiness.h"

#include "app/Services.h"
#include "core/Format.h"
#include "core/Language.h"
#include "core/ModLibrary.h"
#include "core/Paths.h"
#include "core/PcCheck.h"
#include "core/SaveSnapshots.h"
#include "core/ShaderCacheInfo.h"

namespace PlayReadiness {

namespace {

QString lowerFirst(const QString& s)
{
    return s.isEmpty() ? s : s.at(0).toLower() + s.mid(1);
}

}

Result compute(Services& s, const Game& g)
{
    using N = PlayRail::Node;
    using St = PlayRail::State;
    Result out;
    const QString id = g.titleId();
    const RunnerSpec* runner = s.emulator.runnerFor(g);
    const TitleShaderState state = shownShaderState(s.settings, id, s.settings.recentWarmups(), s.shaderCache.snapshot());
    QString cacheState;
    switch (state) {
    case TitleShaderState::Ready: cacheState = XT("Ready"); break;
    case TitleShaderState::NeverWarmed: cacheState = XT("Empty"); break;
    case TitleShaderState::LastRunIncomplete: cacheState = XT("Last warm-up stopped part way"); break;
    case TitleShaderState::LastRunFailed: cacheState = XT("Last warm-up failed"); break;
    case TitleShaderState::ProfileChanged: cacheState = XT("Run profile changed since the last warm-up"); break;
    case TitleShaderState::Unknown:
        cacheState = s.settings.xsemuWarmup() ? XT("Not warmed up from this launcher") : XT("Built while the game runs");
        break;
    }
    out.runs = runner && s.runners.isRunnable(runner->id);
    out.nodes << N{XT("Runner"), runner ? runner->name : XT("No runner"), out.runs ? St::Done : St::Pending, 0};
    St shaders = St::Pending;
    double part = 0;
    switch (state) {
    case TitleShaderState::Ready: shaders = St::Done; break;
    case TitleShaderState::LastRunIncomplete: shaders = St::Partial; part = 0.5; break;
    case TitleShaderState::Unknown: shaders = s.settings.xsemuWarmup() ? St::Pending : St::Done; break;
    default: break;
    }
    // the gamepad: XInput's own count, read now (a pad plugged in later shows at the next refresh)
    const int pads = PcCheck::connectedGamepads();
    out.nodes << N{XT("Gamepad"), pads > 0 ? XT("Gamepad connected") : XT("Keyboard and mouse"), pads > 0 ? St::Done : St::Pending, 0};
    out.nodes << N{XT("Shaders"), cacheState, shaders, part};
    // the saves: when the last copy of them was taken (SaveSnapshots, the history on the Saves page)
    QDateTime lastCopy;
    for (const SaveSnapshots::Snapshot& c : SaveSnapshots::list(Paths::launcherDataDir(), id))
        lastCopy = qMax(lastCopy, c.at);
    out.nodes << N{XT("Saves"), lastCopy.isValid() ? XT("Last copy %1").arg(lowerFirst(Format::ago(lastCopy))) : XT("No copy yet"),
                   lastCopy.isValid() ? St::Done : St::Pending, 0};
    // the mods: how many are on for this game (the mod menu counts when it is on)
    int modsOn = 0;
    for (const ModSlot& slot : ModLibrary(Paths::modsDir()).order(id))
        modsOn += slot.enabled ? 1 : 0;
    out.nodes << N{XT("Mods"), modsOn > 0 ? XT("Active: %1").arg(modsOn) : XT("None active"), modsOn > 0 ? St::Done : St::Pending, 0};
    // the amber note: the game can be played, only the shaders are short
    if (shaders != St::Done && out.runs) {
        out.note = XT("You can play now. The shaders still missing are compiled while you play, so there may be stutter the first few times.");
        out.noteAction = s.settings.xsemuWarmup() ? XT("Warm up now") : QString();
    }
    return out;
}

QString summary(const Result& r)
{
    using St = PlayRail::State;
    if (r.nodes.size() <= Shaders)
        return {};
    if (r.nodes[Runner].state != St::Done)
        return r.nodes[Runner].detail == XT("No runner") ? XT("No runner") : XT("Runner not installed");
    switch (r.nodes[Shaders].state) {
    case St::Done: return XT("Ready");
    case St::Partial: return XT("Almost ready");
    case St::Pending: return XT("No shaders yet");
    }
    return {};
}

}

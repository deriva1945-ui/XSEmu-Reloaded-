#include "core/PresentWatch.h"
#include "core/Language.h"

#include <QtGlobal>
#include <cstring>

#ifdef Q_OS_WIN
#include <windows.h>
#include <evntcons.h>
#include <evntrace.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#endif

namespace {
constexpr quint16 kBlit = 166;
constexpr quint16 kFlip = 168;
constexpr quint16 kPresentHistoryDetailed = 215;
constexpr quint16 kIndependentFlip = 266;
constexpr quint32 kModelRedirectedFlip = 2;
constexpr quint32 kModelRedirectedBlt = 3;
constexpr quint32 kModelRedirectedVistaBlt = 4;
constexpr quint32 kModelFlipManager = 9;
constexpr quint64 kMinPresents = 30; // fewer than this says nothing
} // namespace

PresentWatch::Counts& PresentWatch::Counts::operator+=(const Counts& o)
{
    composedFlip += o.composedFlip;
    composedCopy += o.composedCopy;
    flipManager += o.flipManager;
    exclusiveFlip += o.exclusiveFlip;
    independentFlip += o.independentFlip;
    return *this;
}

void PresentWatch::count(Counts& counts, quint16 eventId, const unsigned char* data, quint32 size, bool pointer64)
{
    const quint32 ptr = pointer64 ? 8 : 4;
    auto u32 = [&](quint32 at, quint32* out) {
        if (!data || quint64(at) + 4 > size)
            return false;
        std::memcpy(out, data + at, 4);
        return true;
    };
    switch (eventId) {
    case kPresentHistoryDetailed: {
        // hAdapter, Token (pointers), then Model
        quint32 model = 0;
        if (!u32(2 * ptr, &model))
            return;
        if (model == kModelRedirectedFlip)
            ++counts.composedFlip;
        else if (model == kModelRedirectedBlt || model == kModelRedirectedVistaBlt)
            ++counts.composedCopy;
        else if (model == kModelFlipManager)
            ++counts.flipManager;
        return;
    }
    case kBlit: {
        // hwnd, pDmaBuffer, PresentHistoryToken (8 bytes), hSourceAllocation, hDestAllocation, bSubmit, bRedirectedPresent
        quint32 redirected = 0;
        if (u32(4 * ptr + 8 + 4, &redirected) && redirected)
            ++counts.composedCopy;
        return;
    }
    case kFlip:
        ++counts.exclusiveFlip;
        return;
    case kIndependentFlip:
        ++counts.independentFlip;
        return;
    default:
        return;
    }
}

PresentWatch::Mode PresentWatch::classify(const Counts& game)
{
    const quint64 total = game.presents();
    if (total < kMinPresents)
        return Mode::Unknown;
    auto most = [total](quint64 n) { return n * 2 >= total; };
    if (most(game.exclusiveFlip))
        return Mode::ExclusiveFlip;
    if (most(game.flipManager))
        return Mode::FlipManager;
    if (most(game.composedCopy))
        return Mode::ComposedCopy;
    if (most(game.composedFlip))
        return game.independentFlip * 2 >= game.composedFlip ? Mode::IndependentFlip : Mode::ComposedFlip;
    // no mode has half: the biggest one
    const quint64 top = qMax(qMax(game.exclusiveFlip, game.flipManager), qMax(game.composedCopy, game.composedFlip));
    if (top == game.composedCopy)
        return Mode::ComposedCopy;
    if (top == game.composedFlip)
        return Mode::ComposedFlip;
    return top == game.exclusiveFlip ? Mode::ExclusiveFlip : Mode::FlipManager;
}

QString PresentWatch::key(Mode mode)
{
    switch (mode) {
    case Mode::ExclusiveFlip: return QStringLiteral("exclusiveFlip");
    case Mode::IndependentFlip: return QStringLiteral("independentFlip");
    case Mode::ComposedFlip: return QStringLiteral("composedFlip");
    case Mode::ComposedCopy: return QStringLiteral("composedCopy");
    case Mode::FlipManager: return QStringLiteral("flipManager");
    case Mode::Unknown: break;
    }
    return QStringLiteral("unknown");
}

PresentWatch::Mode PresentWatch::fromKey(const QString& k)
{
    for (Mode m : {Mode::ExclusiveFlip, Mode::IndependentFlip, Mode::ComposedFlip, Mode::ComposedCopy, Mode::FlipManager})
        if (key(m) == k)
            return m;
    return Mode::Unknown;
}

QString PresentWatch::describe(Mode mode)
{
    switch (mode) {
    case Mode::ExclusiveFlip:
        return XT("Exclusive full screen: the game puts its frames on the screen itself.");
    case Mode::IndependentFlip:
        return XT("Independent flip (likely): the frames go straight to the screen, as in full screen.");
    case Mode::ComposedFlip:
        return XT("Composed by Windows: the desktop adds a step to each frame, which can add delay and uneven frame pacing.");
    case Mode::ComposedCopy:
        return XT("Copied into the desktop: the slowest way, often uneven; borderless full screen usually avoids it.");
    case Mode::FlipManager:
        return XT("Windows' hardware flip queue: the frames go to the screen without the desktop's step.");
    case Mode::Unknown:
        break;
    }
    return XT("Not measured: too few frames were seen.");
}

QJsonObject PresentWatch::toJson(Mode mode, const Counts& game)
{
    return QJsonObject{
        {QStringLiteral("mode"), key(mode)},
        {QStringLiteral("presents"), double(game.presents())},
        {QStringLiteral("composedFlip"), double(game.composedFlip)},
        {QStringLiteral("composedCopy"), double(game.composedCopy)},
        {QStringLiteral("flipManager"), double(game.flipManager)},
        {QStringLiteral("exclusiveFlip"), double(game.exclusiveFlip)},
        {QStringLiteral("independentFlip"), double(game.independentFlip)},
    };
}

#ifdef Q_OS_WIN
namespace {
// Microsoft-Windows-DxgKrnl {802EC45A-1E99-4B83-9920-87C98277BA9D}
constexpr GUID kDxgKrnl = {0x802ec45a, 0x1e99, 0x4b83, {0x99, 0x20, 0x87, 0xc9, 0x82, 0x77, 0xba, 0x9d}};
constexpr ULONGLONG kPresentKeyword = 0x8000000;

std::vector<unsigned char> sessionProperties()
{
    const size_t nameBytes = (wcslen(PresentWatch::kSessionName) + 1) * sizeof(wchar_t);
    std::vector<unsigned char> buf(sizeof(EVENT_TRACE_PROPERTIES) + nameBytes + 1024 * sizeof(wchar_t), 0);
    auto* p = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(buf.data());
    p->Wnode.BufferSize = ULONG(buf.size());
    p->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    p->Wnode.ClientContext = 1; // QPC
    p->BufferSize = 64;         // KB
    p->MinimumBuffers = 4;
    p->MaximumBuffers = 16;
    p->FlushTimer = 1;
    p->LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
    p->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
    return buf;
}
} // namespace

struct PresentWatch::Impl {
    TRACEHANDLE session = 0;
    TRACEHANDLE trace = INVALID_PROCESSTRACE_HANDLE;
    std::thread worker;
    std::mutex lock;
    QHash<quint32, Counts> byPid;
    QSet<quint32> game;
    std::atomic<quint64> independent{0};

    static void WINAPI onEvent(PEVENT_RECORD e)
    {
        auto* self = static_cast<Impl*>(e->UserContext);
        if (!self || !IsEqualGUID(e->EventHeader.ProviderId, kDxgKrnl))
            return;
        const quint16 id = e->EventHeader.EventDescriptor.Id;
        if (id == kIndependentFlip) {
            self->independent.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        if (id != kBlit && id != kFlip && id != kPresentHistoryDetailed)
            return;
        const bool pointer64 = (e->EventHeader.Flags & EVENT_HEADER_FLAG_64_BIT_HEADER) != 0;
        std::lock_guard<std::mutex> g(self->lock);
        PresentWatch::count(self->byPid[e->EventHeader.ProcessId], id, static_cast<const unsigned char*>(e->UserData), e->UserDataLength, pointer64);
    }
};

PresentWatch::PresentWatch() : d(std::make_unique<Impl>()) {}

PresentWatch::~PresentWatch()
{
    if (running())
        stop();
}

void PresentWatch::stopLeftover()
{
    std::vector<unsigned char> props = sessionProperties();
    ControlTraceW(0, kSessionName, reinterpret_cast<EVENT_TRACE_PROPERTIES*>(props.data()), EVENT_TRACE_CONTROL_STOP);
}

PresentWatch::Start PresentWatch::start(QString* error)
{
    if (running())
        return Start::Started;
    {
        std::lock_guard<std::mutex> g(d->lock);
        d->byPid.clear();
        d->game.clear();
    }
    d->independent = 0;
    std::vector<unsigned char> props = sessionProperties();
    ULONG status = StartTraceW(&d->session, kSessionName, reinterpret_cast<EVENT_TRACE_PROPERTIES*>(props.data()));
    if (status == ERROR_ALREADY_EXISTS) {
        stopLeftover();
        props = sessionProperties();
        status = StartTraceW(&d->session, kSessionName, reinterpret_cast<EVENT_TRACE_PROPERTIES*>(props.data()));
    }
    if (status == ERROR_ACCESS_DENIED) {
        d->session = 0;
        if (error)
            *error = XT("Windows only lets administrators and Performance Log Users read how frames reach the screen.");
        return Start::NoPermission;
    }
    if (status != ERROR_SUCCESS) {
        d->session = 0;
        if (error)
            *error = XT("Windows did not start the measurement (error %1).").arg(status);
        return Start::Failed;
    }
    // only the events above, of the Present keyword
    USHORT ids[] = {kBlit, kFlip, kPresentHistoryDetailed, kIndependentFlip};
    std::vector<unsigned char> filterBuf(sizeof(EVENT_FILTER_EVENT_ID) + sizeof(ids), 0);
    auto* filter = reinterpret_cast<EVENT_FILTER_EVENT_ID*>(filterBuf.data());
    filter->FilterIn = TRUE;
    filter->Count = USHORT(std::size(ids));
    std::memcpy(filter->Events, ids, sizeof(ids));
    EVENT_FILTER_DESCRIPTOR desc{};
    desc.Ptr = ULONGLONG(reinterpret_cast<ULONG_PTR>(filter));
    desc.Size = ULONG(sizeof(EVENT_FILTER_EVENT_ID) + sizeof(ids) - sizeof(USHORT));
    desc.Type = EVENT_FILTER_TYPE_EVENT_ID;
    ENABLE_TRACE_PARAMETERS params{};
    params.Version = ENABLE_TRACE_PARAMETERS_VERSION_2;
    params.EnableFilterDesc = &desc;
    params.FilterDescCount = 1;
    status = EnableTraceEx2(d->session, &kDxgKrnl, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_INFORMATION, kPresentKeyword, 0, 0, &params);
    if (status != ERROR_SUCCESS) {
        stopLeftover();
        d->session = 0;
        if (error)
            *error = XT("Windows did not start the measurement (error %1).").arg(status);
        return status == ERROR_ACCESS_DENIED ? Start::NoPermission : Start::Failed;
    }
    EVENT_TRACE_LOGFILEW log{};
    log.LoggerName = const_cast<LPWSTR>(kSessionName);
    log.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
    log.EventRecordCallback = &Impl::onEvent;
    log.Context = d.get();
    d->trace = OpenTraceW(&log);
    if (d->trace == INVALID_PROCESSTRACE_HANDLE) {
        const DWORD e = GetLastError();
        stopLeftover();
        d->session = 0;
        if (error)
            *error = XT("Windows did not start the measurement (error %1).").arg(e);
        return e == ERROR_ACCESS_DENIED ? Start::NoPermission : Start::Failed;
    }
    TRACEHANDLE trace = d->trace;
    d->worker = std::thread([trace] {
        TRACEHANDLE h = trace;
        ProcessTrace(&h, 1, nullptr, nullptr); // returns once the session stops
    });
    return Start::Started;
}

bool PresentWatch::running() const
{
    return d->session != 0;
}

void PresentWatch::notePids(const QList<qint64>& pids)
{
    std::lock_guard<std::mutex> g(d->lock);
    for (const qint64 pid : pids)
        d->game.insert(quint32(pid));
}

PresentWatch::Counts PresentWatch::stop()
{
    Counts out;
    if (!running())
        return out;
    std::vector<unsigned char> props = sessionProperties();
    ControlTraceW(d->session, nullptr, reinterpret_cast<EVENT_TRACE_PROPERTIES*>(props.data()), EVENT_TRACE_CONTROL_STOP);
    if (d->trace != INVALID_PROCESSTRACE_HANDLE)
        CloseTrace(d->trace);
    if (d->worker.joinable())
        d->worker.join();
    d->trace = INVALID_PROCESSTRACE_HANDLE;
    d->session = 0;
    std::lock_guard<std::mutex> g(d->lock);
    for (auto it = d->byPid.cbegin(); it != d->byPid.cend(); ++it) {
        if (d->game.contains(it.key()))
            out += it.value();
    }
    out.independentFlip = d->independent.load();
    return out;
}
#else
struct PresentWatch::Impl {};
PresentWatch::PresentWatch() : d(std::make_unique<Impl>()) {}
PresentWatch::~PresentWatch() = default;
void PresentWatch::stopLeftover() {}
PresentWatch::Start PresentWatch::start(QString* error)
{
    if (error)
        *error = XT("Only Windows can say how frames reach the screen.");
    return Start::NotSupported;
}
bool PresentWatch::running() const { return false; }
void PresentWatch::notePids(const QList<qint64>&) {}
PresentWatch::Counts PresentWatch::stop() { return {}; }
#endif

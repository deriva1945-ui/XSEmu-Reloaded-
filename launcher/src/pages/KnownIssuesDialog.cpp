#include "KnownIssuesDialog.h"

#include "app/Services.h"
#include "core/HardwareInfo.h"
#include "core/KnownIssues.h"
#include "core/Language.h"
#include "core/Runner.h"
#include "widgets/Button.h"
#include "widgets/Dialog.h"
#include "widgets/Spinner.h"
#include "widgets/Text.h"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QUrlQuery>
#include <QVBoxLayout>

void openKnownIssues(QWidget* window, Services& services, const RunnerSpec& spec)
{
    const HardwareInfo& hw = services.hardware.info();
    auto* d = new Dialog(window, 560);
    d->setObjectName(QStringLiteral("knownIssuesDialog"));
    d->setTitle(XT("Known problems for your graphics card"));
    const QString model = KnownIssues::model(hw.gpuName);
    auto* lead = new Label(model.isEmpty() ? XT("Open issues of %1 about %2 cards, on GitHub.").arg(spec.name, QStringLiteral("AMD"))
                                           : XT("Open issues of %1 that name the %2, on GitHub. Only the card's model is sent in the search.").arg(spec.name, model),
                           Label::Style::Small, Theme::Role::Text2);
    lead->setWordWrap(true);
    d->body()->addWidget(lead);
    d->body()->addSpacing(8);
    auto* list = new QWidget;
    auto* lv = new QVBoxLayout(list);
    lv->setContentsMargins(0, 0, 0, 0);
    lv->setSpacing(8);
    auto* waiting = new Label(XT("Looking…"), Label::Style::Small, Theme::Role::Text3);
    lv->addWidget(waiting);
    d->body()->addWidget(list);

    const QUrl search = KnownIssues::searchUrl(spec.repo, hw.gpuName, hw.gpuVendorId);
    auto* close = new Button(XT("Close"), Button::Variant::Secondary, Button::Size::Small);
    QObject::connect(close, &Button::clicked, d, &Dialog::dismiss);
    if (search.isValid()) {
        auto* web = new Button(XT("Open on GitHub"), Button::Variant::Secondary, Button::Size::Small, QStringLiteral("external"));
        // the same search on the website
        QUrl page(QStringLiteral("https://github.com/%1/issues").arg(spec.repo));
        QUrlQuery q;
        q.addQueryItem(QStringLiteral("q"), QUrlQuery(search).queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded).remove(QStringLiteral("repo:%1 ").arg(spec.repo)));
        page.setQuery(q);
        QObject::connect(web, &Button::clicked, d, [page] { QDesktopServices::openUrl(page); });
        d->addButton(web);
    }
    d->addButton(close);
    d->open();

    auto* issues = new KnownIssues(d);
    QObject::connect(issues, &KnownIssues::found, d, [lv, waiting](const QList<KnownIssues::Issue>& found, const QString& error) {
        if (!error.isEmpty()) {
            waiting->setText(XT("The search could not be made: %1").arg(error));
            waiting->setRole(Theme::Role::Danger);
            return;
        }
        if (found.isEmpty()) {
            waiting->setText(XT("No open issues name this card."));
            return;
        }
        waiting->setText(XT("Open issues: %1").arg(found.size()));
        for (const KnownIssues::Issue& i : found.mid(0, 10)) {
            auto* row = new QWidget;
            auto* h = new QHBoxLayout(row);
            h->setContentsMargins(0, 0, 0, 0);
            h->setSpacing(10);
            auto* title = new Label(QStringLiteral("#%1 %2").arg(i.number).arg(i.title), Label::Style::Small, Theme::Role::Text);
            title->setWordWrap(true);
            h->addWidget(title, 1);
            auto* when = new Label(i.updated, Label::Style::Caption, Theme::Role::Text3);
            h->addWidget(when);
            auto* open = new Button(XT("Open"), Button::Variant::Link, Button::Size::Tiny, QStringLiteral("external"));
            open->setAccessibleName(XT("Open issue %1").arg(i.number));
            const QUrl url = i.url;
            QObject::connect(open, &Button::clicked, row, [url] { QDesktopServices::openUrl(url); });
            h->addWidget(open);
            lv->addWidget(row);
        }
    });
    if (!issues->look(spec.repo, hw.gpuName, hw.gpuVendorId)) {
        waiting->setText(XT("This PC's graphics card has no model to search for."));
    }
}

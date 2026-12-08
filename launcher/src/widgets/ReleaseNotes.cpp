#include "ReleaseNotes.h"

#include "core/Language.h"
#include "theme/Theme.h"
#include "widgets/Text.h"

#include <QTextBrowser>
#include <QVBoxLayout>

namespace ReleaseNotes {

QWidget* make(const QString& markdown, const QString& pageUrl)
{
    auto* box = new QWidget;
    box->setObjectName(QStringLiteral("releaseNotes"));
    auto* v = new QVBoxLayout(box);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(6);
    v->addWidget(new Label(XT("What changes in this version"), Label::Style::BodyMedium));
    const QString notes = markdown.trimmed();
    if (notes.isEmpty()) {
        auto* none = new Label(XT("This release published no notes."), Label::Style::Small, Theme::Role::Text2);
        none->setWordWrap(true);
        v->addWidget(none);
    } else {
        auto* text = new QTextBrowser;
        text->setObjectName(QStringLiteral("releaseNotesText"));
        text->setOpenExternalLinks(true);
        text->setReadOnly(true);
        // the notes are the publisher's words: shown as text, never as HTML that could load anything
        text->setMarkdown(notes);
        text->setMinimumHeight(120);
        text->setMaximumHeight(240);
        text->setFont(Theme::font(Metrics::TextSm));
        v->addWidget(text);
    }
    if (!pageUrl.isEmpty()) {
        auto* link = new Label(QStringLiteral("<a href=\"%1\">%2</a>").arg(pageUrl.toHtmlEscaped(), XT("Open the release page")),
                               Label::Style::Small, Theme::Role::AccentText);
        link->setTextFormat(Qt::RichText);
        link->setOpenExternalLinks(true);
        v->addWidget(link);
    }
    return box;
}

}

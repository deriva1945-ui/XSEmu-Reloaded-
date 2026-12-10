#include "OfferLine.h"

#include "Button.h"
#include "Text.h"
#include "core/Language.h"

#include <QHBoxLayout>

OfferLine::OfferLine(const QString& text, const QString& yes, QWidget* parent)
    : QWidget(parent)
    , m_yes(new Button(yes, Button::Variant::Link, Button::Size::Small))
    , m_no(new Button(XT("No thanks"), Button::Variant::Link, Button::Size::Small))
{
    setAccessibleName(text);
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    auto* label = new Label(text, Label::Style::Small, Theme::Role::Text2);
    label->setWordWrap(true);
    row->addWidget(label, 1);
    m_yes->setObjectName(QStringLiteral("offerYes"));
    m_no->setObjectName(QStringLiteral("offerNo"));
    m_yes->setAccessibleDescription(text);
    m_no->setAccessibleDescription(text);
    row->addWidget(m_yes);
    row->addWidget(m_no);
    connect(m_yes, &Button::clicked, this, [this] {
        hide();
        emit accepted();
    });
    connect(m_no, &Button::clicked, this, [this] {
        hide();
        emit declined();
    });
}

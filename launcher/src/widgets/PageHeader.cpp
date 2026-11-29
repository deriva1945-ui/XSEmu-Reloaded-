#include "PageHeader.h"

#include "Text.h"
#include "theme/Theme.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

PageHeader::PageHeader(const QString& title, QWidget* parent)
    : QWidget(parent)
    , m_outer(new QVBoxLayout(this))
    , m_leading(new QVBoxLayout)
    , m_row(new QHBoxLayout)
    , m_actions(new QWidget)
    , m_actionsRow(new QHBoxLayout(m_actions))
    , m_title(new Label(title, Label::Style::PageTitle))
    , m_subtitle(new Label({}, Label::Style::Body, Theme::Role::Text2))
{
    m_outer->setContentsMargins(0, 0, 0, Metrics::S8);
    m_outer->setSpacing(0);
    m_leading->setContentsMargins(0, 0, 0, 0);
    m_leading->setSpacing(0);
    m_outer->addLayout(m_leading);
    m_row->setContentsMargins(0, 0, 0, 0);
    m_row->setSpacing(8);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(4);
    titles->addWidget(m_title);
    m_subtitle->setWordWrap(true);
    titles->addWidget(m_subtitle);
    m_row->addLayout(titles, 1);
    m_actionsRow->setContentsMargins(0, 0, 0, 0);
    m_actionsRow->setSpacing(8);
    m_actions->setLayout(m_actionsRow);
    m_row->addWidget(m_actions, 0, Qt::AlignVCenter);
    m_outer->addLayout(m_row);
    m_subtitle->hide();
}

void PageHeader::setTitle(const QString& title) { m_title->setText(title); }

void PageHeader::setSubtitle(const QString& subtitle)
{
    m_subtitle->setText(subtitle);
    m_subtitle->setVisible(!subtitle.isEmpty());
}

void PageHeader::addAction(QWidget* w)
{
    m_actionsRow->addWidget(w, 0, Qt::AlignVCenter);
}

void PageHeader::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    // the actions sit beside the title while both fit; under it when they would run off the page
    const int title = qMax(m_title->sizeHint().width(), 160);
    const bool stacked = width() < title + m_row->spacing() + m_actions->sizeHint().width();
    if (stacked == m_stacked)
        return;
    m_stacked = stacked;
    if (stacked) {
        m_row->removeWidget(m_actions);
        m_outer->addWidget(m_actions);
        m_actionsRow->setContentsMargins(0, 10, 0, 0);
    } else {
        m_outer->removeWidget(m_actions);
        m_row->addWidget(m_actions, 0, Qt::AlignVCenter);
        m_actionsRow->setContentsMargins(0, 0, 0, 0);
    }
}

void PageHeader::addLeading(QWidget* w)
{
    m_leading->addWidget(w, 0, Qt::AlignLeft);
    m_leading->setContentsMargins(0, 0, 0, Metrics::S4);
}

void PageHeader::setBottomSpacing(int px)
{
    m_outer->setContentsMargins(0, 0, 0, px);
}

#pragma once

#include <QWidget>

class Button;
class Label;

// XSEmu Reloaded: a feature offered once, at its moment, in one quiet line inside the page, never a
// dialog: "A gamepad is connected. Pick games with it in TV mode?  Open TV mode · No thanks". Either
// answer hides it; the caller records that it was offered (AppSettings::setOffered) so it never comes
// back, and the feature stays where it always is.
class OfferLine : public QWidget {
    Q_OBJECT
public:
    OfferLine(const QString& text, const QString& yes, QWidget* parent = nullptr);
    Button* yesButton() const { return m_yes; }
    Button* noButton() const { return m_no; }

signals:
    void accepted();
    void declined();

private:
    Button* m_yes;
    Button* m_no;
};

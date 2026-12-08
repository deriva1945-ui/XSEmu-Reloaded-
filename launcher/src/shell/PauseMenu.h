#pragma once

#include <QWidget>

class Button;
class EmulatorController;
class GamepadInput;
class Label;

// XSEmu Reloaded: the menu a gamepad opens while a game runs (Back + Start held for a second, Settings →
// While playing). A small window over the game, always on top: Back to the game, Close the game (the
// runner's own orderly stop) and Force close (ended now, for a runner that no longer answers). Up and
// Down choose, A takes, B goes back; the keyboard's arrows, Enter and Escape do the same. While it is
// open it reads the pads itself (60 ms), and stops when it closes.
class PauseMenu : public QWidget {
    Q_OBJECT
public:
    explicit PauseMenu(EmulatorController& emulator, QWidget* parent = nullptr);
    void open(const QString& gameName);
    int current() const { return m_current; }
    void choose(int index);   // moves the choice (tests, the pad, the keyboard)
    void activate();          // takes the current choice

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    EmulatorController& m_emulator;
    GamepadInput* m_pad;
    Label* m_title;
    QList<Button*> m_buttons;
    int m_current = 0;
};

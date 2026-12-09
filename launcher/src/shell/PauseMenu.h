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
// With Pause on (Settings → While playing, GamePause) it also offers Pause, which first says in a line
// what a pause may do (no dialog) and pauses at the second A; while the game is paused the menu stays,
// offering Resume, Close the game and Force close, and B resumes too.
class PauseMenu : public QWidget {
    Q_OBJECT
public:
    explicit PauseMenu(EmulatorController& emulator, QWidget* parent = nullptr);
    void open(const QString& gameName);
    int current() const { return m_current; } // among the rows shown
    void choose(int index);   // moves the choice (tests, the pad, the keyboard)
    void activate();          // takes the current choice
    // the rows shown, by what they do: back, resume, pause, stop, force
    QStringList actions() const;
    QString currentAction() const { return actions().value(m_current); }

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void refresh();  // the rows for the game's state now (paused or not, Pause offered or not)
    void goBack();   // B or Escape: back to the game, resumed if it was paused

private:
    EmulatorController& m_emulator;
    GamepadInput* m_pad;
    Label* m_title;
    QList<Button*> m_buttons; // back, pause, stop, force (the first reads Resume while paused)
    QList<int> m_shown;       // which of them show now, in order
    Label* m_confirm;         // what a pause may do, asked once before it
    bool m_armed = false;     // Pause was taken once: the next A pauses
    int m_current = 0;
};

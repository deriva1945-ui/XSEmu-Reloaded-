#pragma once

#include <QElapsedTimer>
#include <QPoint>
#include <QTimer>
#include <QWidget>

class Button;
class CoverThumb;
class Label;
class QPropertyAnimation;
class Services;

// The bar over a third-party runner's own game window (such runners are never embedded): the game,
// the runner, how long it has run, the frame rate the runner's title shows (and its pipelines while it
// loads them), Show XSEmu Reloaded and Stop. A frameless tool window on a solid background, against the
// top edge of the runner's window and centred, until dragged. It never puts itself over the game: it
// shows with the mouse at the top of the game's window or with Ctrl+Shift+H (Windows), which also hides
// it at once, and fades out after kVisibleMs without the mouse over it. It follows the game only while a
// runner plays in its own window (its timer is off otherwise), and reads the title only while shown.
// With Pause on (Settings → While playing) it offers Pause: the first click turns the button into a line
// saying what a pause may do, the second pauses (GamePause); while paused it stays shown with Resume.
class FloatingBar : public QWidget {
    Q_OBJECT
public:
    explicit FloatingBar(Services& services);
    ~FloatingBar() override;

    static constexpr int kVisibleMs = 4000;

    // Screenshot fixtures only: show it without a runner window to follow.
    void showForScreenshot();
    // what Ctrl+Shift+H does: show it over the game, or hide it
    void toggle();
    bool polling() const { return m_poll.isActive(); }

signals:
    void showLauncher();

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;

private:
    void sync();
    void place();
    void reveal();   // show (fading in) and start the time it stays
    void fadeOut();  // fade, then hide; it comes back with reveal()
    void readTitle(); // the frame rate and pipelines in the runner's window title
    void onPause();   // Pause (asked first), or Resume while paused
    void disarm();    // the question before a pause goes back to Pause

    Services& m_s;
    QWidget* m_pill;
    CoverThumb* m_cover;
    Label* m_title;
    Label* m_runner;
    Label* m_time;
    Label* m_stats;
    Button* m_show;
    Button* m_stop;
    Button* m_pause;
    bool m_armed = false;
    QTimer m_disarm;
    QTimer m_poll;
    QElapsedTimer m_since; // since it was last revealed
    QPropertyAnimation* m_fade;
    QString m_coverTitle;
    QPoint m_dragFrom;
    bool m_dragging = false;
    bool m_moved = false;
    bool m_revealed = false;  // shown, or fading in; false while hidden or fading out
    bool m_hotkey = false;
    bool m_screenshot = false;
    int m_titleTick = 0;
};

#pragma once

#include "theme/Theme.h"

#include <QList>
#include <QWidget>

class Button;
class Label;
class QGridLayout;

// "Trama + Carril": the road to Play as a row of square nodes on a line made of 3 px cells on a 4 px
// pitch (the PixelBar's own). Each node is a step the game needs (the runner, the shaders...): a check
// when it is done, a partly filled square when it is under way, an empty one when it is not. A
// node's text wraps under its square, so nothing overlaps whatever the language or the width.
//   rail->setNodes({{XT("Runner"), name, PlayRail::State::Done}, {XT("Shaders"), text, PlayRail::State::Partial, 0.82}});
class PlayRail : public QWidget {
    Q_OBJECT
public:
    enum class State { Done, Partial, Pending };
    struct Node {
        QString title;
        QString detail;
        State state = State::Pending;
        double fraction = 0; // of a Partial node, 0..1
    };

    explicit PlayRail(QWidget* parent = nullptr);
    void setNodes(const QList<Node>& nodes);
    int nodeCount() const { return m_nodes.size(); }
    State state(int index) const { return m_nodes.at(index).state; }
    // the text of each node, for the tests
    QList<Label*> titles() const { return m_titles; }
    QList<Label*> details() const { return m_details; }
    QList<QWidget*> marks() const { return m_marks; }
    // The amber note under the line ("You can play now..."): its text and one action; empty text hides it.
    void setNote(const QString& text, const QString& action = {});
    Label* noteText() const { return m_noteText; }
    Button* noteAction() const { return m_noteAction; }
    bool noteVisible() const;

signals:
    void nodeActivated(int index); // a click (or Enter/Space) on a node's square or text
    void noteActionClicked();

protected:
    void paintEvent(QPaintEvent*) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    class Mark;
    class Note;
    QList<Node> m_nodes;
    QGridLayout* m_grid;
    QList<QWidget*> m_marks;
    QList<Label*> m_titles;
    QList<Label*> m_details;
    Note* m_note;
    Label* m_noteText;
    Button* m_noteAction;
};

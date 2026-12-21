#pragma once

#include "tabengine/Player.h"

#include <QElapsedTimer>
#include <QObject>
#include <QThread>

#include <atomic>

// What a TabPlayer is heard through: the computer's sound output, fed by its
// Player from a thread of its own (so a busy window doesn't make it stutter).
class TabAudio : public QObject
{
    Q_OBJECT
public:
    explicit TabAudio(tabengine::Player *player, QObject *parent = nullptr);
    ~TabAudio() override;

    bool running() const { return m_running; }
    bool start(QString *error); // (again: nothing)
    void stop();
    // The Player's frame that's being heard now.
    qint64 heard() const;

signals:
    void failed(const QString &why); // the output went away

private:
    class Output;
    tabengine::Player *m_player;
    QThread m_thread;
    Output *m_output = nullptr; // lives in the thread
    bool m_running = false;
    // written by the thread: a frame, and when it was heard
    std::atomic<qint64> m_frame{ 0 }, m_when{ 0 };
    QElapsedTimer m_clock;
};

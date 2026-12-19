#pragma once

// The Assistant's conversations, kept with the project so they can be read
// again, gone on with, and referred to (by you, or by the Assistant itself
// through the Studio's tools: assistant_chats).
//
// A project's chats are in a folder beside it named after it: money.w95proj
// has money.chats/, one conversation in each <id>.json (the transcript, who
// answered, and what it takes to go on: Claude Code's session, or Ollama's
// messages) with a readable <id>.md beside it. Pictures aren't kept.

#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace AssistantChats {

QString folder(const QString &projectPath);
// newest first: [{ id, title, started, updated, provider, model, entries }]
QVariantList list(const QString &projectPath);
// the whole chat ({} if there's none)
QVariantMap load(const QString &projectPath, const QString &id);
// kept (a new one gets an id: when it began); returns its id, "" if it couldn't be written
QString save(const QString &projectPath, const QVariantMap &chat);
bool remove(const QString &projectPath, const QString &id);
// a chat as text: who said what, the tools it used
QString text(const QVariantMap &chat);

} // namespace AssistantChats

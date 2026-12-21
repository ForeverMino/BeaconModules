#include "noterepository.h"

#include <QDateTime>
#include <QDebug>
#include <QSqlError>
#include <QSqlQuery>

#include "databasemanager.h"

namespace Beacon::Notes
{
    bool NoteRepository::initialize()
    {
        if (!Beacon::DatabaseManager::initialize()) return false;

        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        if (!query.exec(QStringLiteral(
                "CREATE TABLE IF NOT EXISTS notes ("
                "noteId INTEGER PRIMARY KEY AUTOINCREMENT,"
                "noteName TEXT NOT NULL,"
                "creationDate TEXT NOT NULL,"
                "updatedDate TEXT NOT NULL,"
                "noteContent TEXT NOT NULL"
                ")")))
        {
            qWarning() << "NoteRepository:" << query.lastError().text();
            return false;
        }

        if (!query.exec(QStringLiteral(
                "CREATE TABLE IF NOT EXISTS note_attachments ("
                "attachmentId INTEGER PRIMARY KEY AUTOINCREMENT,"
                "noteId INTEGER NOT NULL,"
                "fileName TEXT NOT NULL,"
                "filePath TEXT NOT NULL,"
                "addedDate TEXT NOT NULL,"
                "attachmentType TEXT NOT NULL,"
                "FOREIGN KEY (noteId) REFERENCES notes(noteId) ON DELETE CASCADE"
                ")")))
        {
            qWarning() << "NoteRepository:" << query.lastError().text();
            return false;
        }

        return true;
    }

    std::vector<Note> NoteRepository::loadAllNotes()
    {
        std::vector<Note> result;

        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral(
            "SELECT noteId, noteName, creationDate, updatedDate, noteContent "
            "FROM notes ORDER BY noteId ASC"));

        if (!query.exec())
        {
            qWarning() << "NoteRepository::loadAllNotes:" << query.lastError().text();
            return result;
        }

        while (query.next())
        {
            Note currentNote;
            currentNote.noteId = query.value(0).toInt();
            currentNote.noteName = query.value(1).toString();
            currentNote.creationDate = QDateTime::fromString(query.value(2).toString(), Qt::ISODate);
            currentNote.updatedDate = QDateTime::fromString(query.value(3).toString(), Qt::ISODate);
            currentNote.noteContent = query.value(4).toString();
            result.push_back(std::move(currentNote));
        }

        return result;
    }

    int NoteRepository::insertNote(const Note& note)
    {
        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral(
            "INSERT INTO notes (noteName, creationDate, updatedDate, noteContent) "
            "VALUES (:noteName, :creationDate, :updatedDate, :noteContent)"));
        query.bindValue(QStringLiteral(":noteName"), note.noteName);
        query.bindValue(QStringLiteral(":creationDate"), note.creationDate.toString(Qt::ISODate));
        query.bindValue(QStringLiteral(":updatedDate"), note.updatedDate.toString(Qt::ISODate));
        query.bindValue(QStringLiteral(":noteContent"), note.noteContent);

        if (!query.exec())
        {
            qWarning() << "NoteRepository::insertNote:" << query.lastError().text();
            return -1;
        }

        return query.lastInsertId().toInt();
    }

    bool NoteRepository::updateNote(const Note& note)
    {
        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral(
            "UPDATE notes SET noteName = :noteName, updatedDate = :updatedDate, "
            "noteContent = :noteContent WHERE noteId = :noteId"));
        query.bindValue(QStringLiteral(":noteId"), note.noteId);
        query.bindValue(QStringLiteral(":noteName"), note.noteName);
        query.bindValue(QStringLiteral(":updatedDate"), note.updatedDate.toString(Qt::ISODate));
        query.bindValue(QStringLiteral(":noteContent"), note.noteContent);

        if (!query.exec())
        {
            qWarning() << "NoteRepository::updateNote:" << query.lastError().text();
            return false;
        }

        return true;
    }

    bool NoteRepository::deleteNote(int noteId)
    {
        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral("DELETE FROM notes WHERE noteId = :noteId"));
        query.bindValue(QStringLiteral(":noteId"), noteId);

        if (!query.exec())
        {
            qWarning() << "NoteRepository::deleteNote:" << query.lastError().text();
            return false;
        }

        return true;
    }

    std::vector<NoteAttachment> NoteRepository::loadAttachmentsForNote(int noteId)
    {
        std::vector<NoteAttachment> result;

        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral(
            "SELECT attachmentId, noteId, fileName, filePath, addedDate, attachmentType "
            "FROM note_attachments WHERE noteId = :noteId ORDER BY attachmentId ASC"));
        query.bindValue(QStringLiteral(":noteId"), noteId);

        if (!query.exec())
        {
            qWarning() << "NoteRepository::loadAttachmentsForNote:" << query.lastError().text();
            return result;
        }

        while (query.next())
        {
            NoteAttachment attachment;
            attachment.attachmentId = query.value(0).toInt();
            attachment.noteId = query.value(1).toInt();
            attachment.fileName = query.value(2).toString();
            attachment.filePath = query.value(3).toString();
            attachment.addedDate = QDateTime::fromString(query.value(4).toString(), Qt::ISODate);
            attachment.fileType = attachmentTypeFromString(query.value(5).toString());
            result.push_back(std::move(attachment));
        }

        return result;
    }

    int NoteRepository::insertAttachment(const NoteAttachment& attachment)
    {
        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral(
            "INSERT INTO note_attachments (noteId, fileName, filePath, addedDate, attachmentType) "
            "VALUES (:noteId, :fileName, :filePath, :addedDate, :attachmentType)"));
        query.bindValue(QStringLiteral(":noteId"), attachment.noteId);
        query.bindValue(QStringLiteral(":fileName"), attachment.fileName);
        query.bindValue(QStringLiteral(":filePath"), attachment.filePath);
        query.bindValue(QStringLiteral(":addedDate"), attachment.addedDate.toString(Qt::ISODate));
        query.bindValue(QStringLiteral(":attachmentType"), attachmentTypeToString(attachment.fileType));

        if (!query.exec())
        {
            qWarning() << "NoteRepository::insertAttachment:" << query.lastError().text();
            return -1;
        }

        return query.lastInsertId().toInt();
    }

    bool NoteRepository::deleteAttachment(int attachmentId)
    {
        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral("DELETE FROM note_attachments WHERE attachmentId = :attachmentId"));
        query.bindValue(QStringLiteral(":attachmentId"), attachmentId);

        if (!query.exec())
        {
            qWarning() << "NoteRepository::deleteAttachment:" << query.lastError().text();
            return false;
        }

        return true;
    }
} // namespace Beacon::Notes

#include "noterepository.h"

#include <QDebug>
#include <QMetaType>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <utility>

#include "databasemanager.h"

namespace Beacon::Notes
{
    namespace
    {
        QVariant nullableNotebookId(int notebookId)
        {
            return (notebookId > 0) ? QVariant(notebookId) : QVariant(QMetaType(QMetaType::Int));
        }

        QString nonNullText(const QString& value)
        {
            return value.isNull() ? QStringLiteral("") : value;
        }

        QString serializeTags(const QStringList& tags)
        {
            QStringList cleaned;
            cleaned.reserve(tags.size());
            for (const QString& tag : tags)
            {
                const QString trimmed = tag.trimmed();
                if (!trimmed.isEmpty())
                {
                    cleaned.append(trimmed);
                }
            }
            if (cleaned.isEmpty()) return QStringLiteral("");
            return cleaned.join(QLatin1Char(','));
        }

        QStringList deserializeTags(const QString& raw)
        {
            QStringList result;
            for (const QString& part : raw.split(QLatin1Char(','), Qt::SkipEmptyParts))
            {
                const QString trimmed = part.trimmed();
                if (!trimmed.isEmpty())
                {
                    result.append(trimmed);
                }
            }
            return result;
        }
    } // namespace

    // --- Schema & Migrations ---

    bool NoteRepository::initialize()
    {
        if (!Beacon::DatabaseManager::initialize()) return false;

        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        if (!query.exec(QStringLiteral(
                "CREATE TABLE IF NOT EXISTS notebooks ("
                "notebookId INTEGER PRIMARY KEY AUTOINCREMENT,"
                "name TEXT NOT NULL,"
                "colorHex TEXT NOT NULL DEFAULT '#2E8B82',"
                "sortOrder INTEGER NOT NULL DEFAULT 0,"
                "createdAt TEXT NOT NULL"
                ")")))
        {
            qWarning() << "NoteRepository: failed creating notebooks table:" << query.lastError().text();
            return false;
        }

        if (!query.exec(QStringLiteral(
                "CREATE TABLE IF NOT EXISTS notes ("
                "noteId INTEGER PRIMARY KEY AUTOINCREMENT,"
                "noteName TEXT NOT NULL,"
                "creationDate TEXT NOT NULL,"
                "updatedDate TEXT NOT NULL,"
                "noteContent TEXT NOT NULL,"
                "notebookId INTEGER NULL,"
                "isPinned INTEGER NOT NULL DEFAULT 0,"
                "tags TEXT NOT NULL DEFAULT '',"
                "colorHex TEXT NOT NULL DEFAULT '',"
                "FOREIGN KEY (notebookId) REFERENCES notebooks(notebookId) ON DELETE SET NULL"
                ")")))
        {
            qWarning() << "NoteRepository: failed creating notes table:" << query.lastError().text();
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
            qWarning() << "NoteRepository: failed creating note_attachments table:" << query.lastError().text();
            return false;
        }

        // Idempotent column migrations for existing v1 databases
        QSet<QString> existingColumns;
        if (!query.exec(QStringLiteral("PRAGMA table_info(notes)")))
        {
            qWarning() << "NoteRepository: failed inspecting notes schema:" << query.lastError().text();
            return false;
        }
        while (query.next())
        {
            existingColumns.insert(query.value(1).toString());
        }

        auto ensureColumn = [&](const QString& colName, const QString& definition) -> bool {
            if (!existingColumns.contains(colName)
                && !query.exec(QStringLiteral("ALTER TABLE notes ADD COLUMN %1 %2").arg(colName, definition)))
            {
                qWarning() << "NoteRepository: failed migrating notes." << colName << ":" << query.lastError().text();
                return false;
            }
            return true;
        };

        if (!ensureColumn(QStringLiteral("notebookId"), QStringLiteral("INTEGER NULL"))
            || !ensureColumn(QStringLiteral("isPinned"), QStringLiteral("INTEGER NOT NULL DEFAULT 0"))
            || !ensureColumn(QStringLiteral("tags"), QStringLiteral("TEXT NOT NULL DEFAULT ''"))
            || !ensureColumn(QStringLiteral("colorHex"), QStringLiteral("TEXT NOT NULL DEFAULT ''")))
        {
            return false;
        }

        query.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_notes_notebook ON notes(notebookId)"));
        query.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_notes_pinned_updated ON notes(isPinned, updatedDate)"));
        query.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_note_attachments_note ON note_attachments(noteId)"));

        return true;
    }

    // --- Notes CRUD ---

    std::vector<Note> NoteRepository::loadAllNotes()
    {
        std::vector<Note> result;

        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);
        query.setForwardOnly(true);

        query.prepare(QStringLiteral(
            "SELECT noteId, noteName, creationDate, updatedDate, noteContent, notebookId, isPinned, tags, colorHex "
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
            currentNote.creationDate = QDateTime::fromString(query.value(2).toString(), Qt::ISODateWithMs);
            currentNote.updatedDate = QDateTime::fromString(query.value(3).toString(), Qt::ISODateWithMs);
            currentNote.noteContent = query.value(4).toString();
            currentNote.notebookId = query.value(5).isNull() ? 0 : query.value(5).toInt();
            currentNote.isPinned = query.value(6).toInt() != 0;
            currentNote.tags = deserializeTags(query.value(7).toString());
            currentNote.colorHex = query.value(8).toString().trimmed();
            currentNote.plainText = stripHtmlToPlainText(currentNote.noteContent);
            result.push_back(std::move(currentNote));
        }

        return result;
    }

    int NoteRepository::insertNote(const Note& note)
    {
        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral(
            "INSERT INTO notes (noteName, creationDate, updatedDate, noteContent, notebookId, isPinned, tags, colorHex) "
            "VALUES (:noteName, :creationDate, :updatedDate, :noteContent, :notebookId, :isPinned, :tags, :colorHex)"));
        query.bindValue(QStringLiteral(":noteName"), nonNullText(note.noteName));
        query.bindValue(QStringLiteral(":creationDate"), note.creationDate.toString(Qt::ISODateWithMs));
        query.bindValue(QStringLiteral(":updatedDate"), note.updatedDate.toString(Qt::ISODateWithMs));
        query.bindValue(QStringLiteral(":noteContent"), nonNullText(note.noteContent));
        query.bindValue(QStringLiteral(":notebookId"), nullableNotebookId(note.notebookId));
        query.bindValue(QStringLiteral(":isPinned"), note.isPinned ? 1 : 0);
        query.bindValue(QStringLiteral(":tags"), serializeTags(note.tags));
        query.bindValue(QStringLiteral(":colorHex"), nonNullText(note.colorHex.trimmed()));

        if (!query.exec())
        {
            qWarning() << "NoteRepository::insertNote:" << query.lastError().text();
            return -1;
        }

        return query.lastInsertId().toInt();
    }

    bool NoteRepository::insertNoteWithId(const Note& note)
    {
        if (note.noteId <= 0) return false;

        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral(
            "INSERT INTO notes (noteId, noteName, creationDate, updatedDate, noteContent, notebookId, isPinned, tags, colorHex) "
            "VALUES (:noteId, :noteName, :creationDate, :updatedDate, :noteContent, :notebookId, :isPinned, :tags, :colorHex)"));
        query.bindValue(QStringLiteral(":noteId"), note.noteId);
        query.bindValue(QStringLiteral(":noteName"), nonNullText(note.noteName));
        query.bindValue(QStringLiteral(":creationDate"), note.creationDate.toString(Qt::ISODateWithMs));
        query.bindValue(QStringLiteral(":updatedDate"), note.updatedDate.toString(Qt::ISODateWithMs));
        query.bindValue(QStringLiteral(":noteContent"), nonNullText(note.noteContent));
        query.bindValue(QStringLiteral(":notebookId"), nullableNotebookId(note.notebookId));
        query.bindValue(QStringLiteral(":isPinned"), note.isPinned ? 1 : 0);
        query.bindValue(QStringLiteral(":tags"), serializeTags(note.tags));
        query.bindValue(QStringLiteral(":colorHex"), nonNullText(note.colorHex.trimmed()));

        if (!query.exec())
        {
            qWarning() << "NoteRepository::insertNoteWithId:" << query.lastError().text();
            return false;
        }

        return true;
    }

    bool NoteRepository::updateNote(const Note& note)
    {
        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral(
            "UPDATE notes SET noteName = :noteName, updatedDate = :updatedDate, "
            "noteContent = :noteContent, notebookId = :notebookId, isPinned = :isPinned, tags = :tags, colorHex = :colorHex "
            "WHERE noteId = :noteId"));
        query.bindValue(QStringLiteral(":noteId"), note.noteId);
        query.bindValue(QStringLiteral(":noteName"), nonNullText(note.noteName));
        query.bindValue(QStringLiteral(":updatedDate"), note.updatedDate.toString(Qt::ISODateWithMs));
        query.bindValue(QStringLiteral(":noteContent"), nonNullText(note.noteContent));
        query.bindValue(QStringLiteral(":notebookId"), nullableNotebookId(note.notebookId));
        query.bindValue(QStringLiteral(":isPinned"), note.isPinned ? 1 : 0);
        query.bindValue(QStringLiteral(":tags"), serializeTags(note.tags));
        query.bindValue(QStringLiteral(":colorHex"), nonNullText(note.colorHex.trimmed()));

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

    // --- Notebooks CRUD ---

    std::vector<Notebook> NoteRepository::loadAllNotebooks()
    {
        std::vector<Notebook> result;

        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);
        query.setForwardOnly(true);

        if (!query.exec(QStringLiteral(
                "SELECT nb.notebookId, nb.name, nb.colorHex, nb.sortOrder, nb.createdAt, "
                "COUNT(n.noteId) AS noteCount "
                "FROM notebooks nb "
                "LEFT JOIN notes n ON n.notebookId = nb.notebookId "
                "GROUP BY nb.notebookId "
                "ORDER BY nb.sortOrder ASC, nb.notebookId ASC")))
        {
            qWarning() << "NoteRepository::loadAllNotebooks:" << query.lastError().text();
            return result;
        }

        while (query.next())
        {
            Notebook nb;
            nb.notebookId = query.value(0).toInt();
            nb.name = query.value(1).toString();
            nb.colorHex = query.value(2).toString();
            nb.sortOrder = query.value(3).toInt();
            nb.createdAt = QDateTime::fromString(query.value(4).toString(), Qt::ISODateWithMs);
            nb.noteCount = query.value(5).toInt();
            result.push_back(std::move(nb));
        }

        return result;
    }

    int NoteRepository::insertNotebook(const Notebook& notebook)
    {
        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral(
            "INSERT INTO notebooks (name, colorHex, sortOrder, createdAt) "
            "VALUES (:name, :colorHex, :sortOrder, :createdAt)"));
        query.bindValue(QStringLiteral(":name"), notebook.name.trimmed());
        query.bindValue(QStringLiteral(":colorHex"), notebook.colorHex);
        query.bindValue(QStringLiteral(":sortOrder"), notebook.sortOrder);
        query.bindValue(QStringLiteral(":createdAt"), notebook.createdAt.toString(Qt::ISODateWithMs));

        if (!query.exec())
        {
            qWarning() << "NoteRepository::insertNotebook:" << query.lastError().text();
            return -1;
        }

        return query.lastInsertId().toInt();
    }

    bool NoteRepository::updateNotebook(const Notebook& notebook)
    {
        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);

        query.prepare(QStringLiteral(
            "UPDATE notebooks SET name = :name, colorHex = :colorHex, sortOrder = :sortOrder "
            "WHERE notebookId = :notebookId"));
        query.bindValue(QStringLiteral(":notebookId"), notebook.notebookId);
        query.bindValue(QStringLiteral(":name"), notebook.name.trimmed());
        query.bindValue(QStringLiteral(":colorHex"), notebook.colorHex);
        query.bindValue(QStringLiteral(":sortOrder"), notebook.sortOrder);

        if (!query.exec())
        {
            qWarning() << "NoteRepository::updateNotebook:" << query.lastError().text();
            return false;
        }

        return true;
    }

    bool NoteRepository::deleteNotebook(int notebookId)
    {
        QSqlDatabase db = Beacon::DatabaseManager::database();
        const bool startedTx = db.transaction();
        QSqlQuery query(db);

        // Explicitly detach notes so migrated databases (without retroactive FK) stay consistent
        query.prepare(QStringLiteral("UPDATE notes SET notebookId = NULL WHERE notebookId = :notebookId"));
        query.bindValue(QStringLiteral(":notebookId"), notebookId);
        if (!query.exec())
        {
            qWarning() << "NoteRepository::deleteNotebook (detach notes):" << query.lastError().text();
            if (startedTx) db.rollback();
            return false;
        }

        query.prepare(QStringLiteral("DELETE FROM notebooks WHERE notebookId = :notebookId"));
        query.bindValue(QStringLiteral(":notebookId"), notebookId);

        if (!query.exec())
        {
            qWarning() << "NoteRepository::deleteNotebook:" << query.lastError().text();
            if (startedTx) db.rollback();
            return false;
        }

        if (startedTx && !db.commit())
        {
            qWarning() << "NoteRepository::deleteNotebook (commit):" << db.lastError().text();
            db.rollback();
            return false;
        }

        return true;
    }

    // --- Attachments CRUD ---

    std::vector<NoteAttachment> NoteRepository::loadAttachmentsForNote(int noteId)
    {
        std::vector<NoteAttachment> result;

        QSqlDatabase db = Beacon::DatabaseManager::database();
        QSqlQuery query(db);
        query.setForwardOnly(true);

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
            attachment.addedDate = QDateTime::fromString(query.value(4).toString(), Qt::ISODateWithMs);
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
        query.bindValue(QStringLiteral(":addedDate"), attachment.addedDate.toString(Qt::ISODateWithMs));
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

#ifndef NOTEREPOSITORY_H
#define NOTEREPOSITORY_H

#include <vector>

#include "notetypes.h"

namespace Beacon::Notes
{
    // Stateless SQLite persistence layer for notes and attachments.
    class NoteRepository
    {
    public:
        static bool initialize();

        // Notes CRUD
        static std::vector<Note> loadAllNotes();
        static int insertNote(const Note& note);
        static bool updateNote(const Note& note);
        static bool deleteNote(int noteId);

        // Attachments CRUD
        static std::vector<NoteAttachment> loadAttachmentsForNote(int noteId);
        static int insertAttachment(const NoteAttachment& attachment);
        static bool deleteAttachment(int attachmentId);
    };
} // namespace Beacon::Notes

#endif // NOTEREPOSITORY_H

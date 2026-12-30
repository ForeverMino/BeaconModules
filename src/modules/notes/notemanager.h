#ifndef NOTEMANAGER_H
#define NOTEMANAGER_H

#include <QColor>
#include <QHash>
#include <QQmlEngine>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <optional>
#include <unordered_map>
#include <vector>

#include "attachmentlistmodel.h"
#include "debouncedsaver.h"
#include "notebooklistmodel.h"
#include "notefilterproxymodel.h"
#include "notelistmodel.h"

namespace Beacon::Notes
{
    // QML singleton coordinating notes, notebooks, tags, attachments, and debounced persistence.
    class NoteManager : public QObject
    {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON

        // Models
        Q_PROPERTY(Beacon::Notes::NoteListModel* noteListModel READ getNoteListModel CONSTANT)
        Q_PROPERTY(Beacon::Notes::NoteFilterProxyModel* noteProxyModel READ getNoteProxyModel CONSTANT)
        Q_PROPERTY(Beacon::Notes::NotebookListModel* notebookListModel READ getNotebookListModel CONSTANT)
        Q_PROPERTY(Beacon::Notes::AttachmentListModel* attachmentListModel READ getAttachmentListModel CONSTANT)

        // Navigation & Filtering
        Q_PROPERTY(int currentView READ currentView NOTIFY filterStateChanged)
        Q_PROPERTY(int selectedNotebookId READ selectedNotebookId NOTIFY filterStateChanged)
        Q_PROPERTY(QString tagFilter READ tagFilter NOTIFY filterStateChanged)
        Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY filterStateChanged)
        Q_PROPERTY(int sortMode READ sortMode NOTIFY filterStateChanged)

        // Counts, Tags & Undo State
        Q_PROPERTY(int allNotesCount READ allNotesCount NOTIFY countsChanged)
        Q_PROPERTY(int pinnedCount READ pinnedCount NOTIFY countsChanged)
        Q_PROPERTY(QStringList availableTags READ availableTags NOTIFY tagsChanged)
        Q_PROPERTY(int selectedAttachmentCount READ selectedAttachmentCount NOTIFY selectedAttachmentCountChanged)
        Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoStateChanged)
        Q_PROPERTY(QString undoMessage READ undoMessage NOTIFY undoStateChanged)

    public:
        explicit NoteManager(QObject* parent = nullptr);
        ~NoteManager() override;

        // Model Accessors
        NoteListModel* getNoteListModel() { return &m_noteListModel; }
        NoteFilterProxyModel* getNoteProxyModel() { return &m_noteProxyModel; }
        NotebookListModel* getNotebookListModel() { return &m_notebookListModel; }
        AttachmentListModel* getAttachmentListModel() { return &m_attachmentListModel; }

        // Navigation & Filter Getters
        int currentView() const { return static_cast<int>(m_noteProxyModel.viewMode()); }
        int selectedNotebookId() const { return m_noteProxyModel.notebookFilter(); }
        QString tagFilter() const { return m_noteProxyModel.tagFilter(); }
        QString searchQuery() const { return m_noteProxyModel.searchQuery(); }
        int sortMode() const { return static_cast<int>(m_noteProxyModel.sortMode()); }

        // Counts, Tags & Undo Getters
        int allNotesCount() const { return m_allNotesCount; }
        int pinnedCount() const { return m_pinnedCount; }
        QStringList availableTags() const { return m_availableTags; }
        int selectedAttachmentCount() const { return m_attachmentListModel.rowCount(); }
        bool canUndo() const { return m_undoSnapshot.has_value(); }
        QString undoMessage() const { return m_undoSnapshot ? m_undoSnapshot->message : QString(); }

        // Navigation & Filtering
        Q_INVOKABLE void selectView(int viewMode);
        Q_INVOKABLE void selectNotebook(int notebookId);
        Q_INVOKABLE void setTagFilter(const QString& tag);
        Q_INVOKABLE void setSearchQuery(const QString& query);
        Q_INVOKABLE void setSortMode(int sortMode);
        Q_INVOKABLE void clearFilters();

        // Notes CRUD & Organization
        Q_INVOKABLE bool createNote(const QString& noteName, const QString& colorHex = {});
        Q_INVOKABLE int createNoteAndReturnId(const QString& noteName, const QString& colorHex = {});
        Q_INVOKABLE QString noteTitleById(int noteId) const;
        Q_INVOKABLE QString getNoteContent(int noteId) const;
        Q_INVOKABLE bool deleteNote(int noteId);
        Q_INVOKABLE int undoDeleteNote();
        Q_INVOKABLE void dismissUndo();
        Q_INVOKABLE bool changeNoteName(int noteId, const QString& noteName);
        Q_INVOKABLE bool updateNote(int noteId, const QString& newContent);
        Q_INVOKABLE void selectNote(int noteId);
        Q_INVOKABLE bool toggleNotePinned(int noteId);
        Q_INVOKABLE bool setNoteNotebook(int noteId, int notebookId);
        Q_INVOKABLE bool setNoteColor(int noteId, const QString& colorHex);
        Q_INVOKABLE bool addTagToNote(int noteId, const QString& tag);
        Q_INVOKABLE bool removeTagFromNote(int noteId, const QString& tag);
        Q_INVOKABLE QVariantMap getNoteDetails(int noteId) const;
        Q_INVOKABLE QVariantList searchForQuickSwitcher(const QString& query, int maxResults = 24, int kindFilter = 0) const;

        // Notebooks CRUD
        Q_INVOKABLE int createNotebook(const QString& name, const QString& colorHex = QStringLiteral("#2E8B82"));
        Q_INVOKABLE bool updateNotebook(int notebookId, const QString& name, const QString& colorHex);
        Q_INVOKABLE bool deleteNotebook(int notebookId);

        // Tags
        Q_INVOKABLE bool addCustomTag(const QString& tag, const QString& colorHex = {});
        Q_INVOKABLE bool removeCustomTag(const QString& tag);
        Q_INVOKABLE QString tagColorHex(const QString& tag) const;

        // Attachments
        Q_INVOKABLE QString attachFile(int noteId,
                                       const QUrl& fileUrl,
                                       bool isDarkMode = false,
                                       const QColor& accentColor = QColor(0x2E, 0x8B, 0x82));
        Q_INVOKABLE QString attachVoiceNote(int noteId,
                                            const QString& tempAudioPath);
        Q_INVOKABLE bool refreshThumbnails(int noteId,
                                           bool isDarkMode,
                                           const QColor& accentColor);
        Q_INVOKABLE bool recolorAttachmentThumbnail(const QString& filePath,
                                                    bool isDarkMode,
                                                    const QColor& badgeColor,
                                                    const QString& footerColorHex = {});
        Q_INVOKABLE bool removeAttachment(int attachmentId);
        Q_INVOKABLE bool removeAttachmentByPath(const QString& filePath);
        Q_INVOKABLE static void openAttachment(const QString& filePath);

        // Export
        Q_INVOKABLE bool exportNoteToMarkdown(int noteId, const QUrl& destUrl) const;
        Q_INVOKABLE bool exportNoteToPdf(int noteId, const QUrl& destUrl) const;

    signals:
        void filterStateChanged();
        void countsChanged();
        void tagsChanged();
        void noteMetadataChanged(int noteId);
        void selectedAttachmentCountChanged();
        void undoStateChanged();

    private:
        struct UndoSnapshot
        {
            Note note;
            std::vector<NoteAttachment> attachments;
            QString message;
        };

        void recomputeCounts();
        std::vector<NoteAttachment> pruneOrphanedAttachments(int noteId) const;
        void purgeUndoAttachments() const;
        void loadTags();
        void saveCustomTags() const;
        void loadThumbThemeKeys();
        void saveThumbThemeKeys() const;

        // m_debouncedSaver must be declared after m_noteListModel so it flushes before model teardown
        NoteListModel m_noteListModel;
        NoteFilterProxyModel m_noteProxyModel;
        NotebookListModel m_notebookListModel;
        AttachmentListModel m_attachmentListModel;
        Beacon::DebouncedSaver m_debouncedSaver;

        std::unordered_map<int, QString> m_noteThumbThemeKey;
        int m_selectedNoteId{0};
        bool m_refreshingThumbnails{false};
        int m_allNotesCount{0};
        int m_pinnedCount{0};
        QStringList m_availableTags;
        QHash<QString, QString> m_tagColors;
        std::optional<UndoSnapshot> m_undoSnapshot;
        QTimer m_undoTimer;
    };
} // namespace Beacon::Notes

#endif // NOTEMANAGER_H

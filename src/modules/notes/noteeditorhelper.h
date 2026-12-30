#ifndef BEACONMODULES_NOTEEDITORHELPER_H
#define BEACONMODULES_NOTEEDITORHELPER_H

#include <QColor>
#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QQuickTextDocument>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTimer>
#include <QVariantMap>
#include <qqmlintegration.h>
#include <vector>

namespace Beacon::Notes
{
    // Provides rich-text formatting, live word/reading stats, find-in-note, and inline #NoteLink badges for TextArea.
    class NoteEditorHelper : public QObject
    {
        Q_OBJECT
        QML_ELEMENT

        // Bound from QML TextArea
        Q_PROPERTY(QQuickTextDocument* document READ document WRITE setDocument NOTIFY documentChanged)
        Q_PROPERTY(int cursorPosition READ cursorPosition WRITE setCursorPosition NOTIFY cursorPositionChanged)
        Q_PROPERTY(int selectionStart READ selectionStart WRITE setSelectionStart NOTIFY selectionChanged)
        Q_PROPERTY(int selectionEnd READ selectionEnd WRITE setSelectionEnd NOTIFY selectionChanged)
        Q_PROPERTY(bool loading READ loading WRITE setLoading NOTIFY loadingChanged)
        Q_PROPERTY(QString hoveredLink READ hoveredLink WRITE setHoveredLink NOTIFY hoveredLinkChanged)
        Q_PROPERTY(qreal viewportWidth READ viewportWidth WRITE setViewportWidth NOTIFY viewportWidthChanged)

        // Live formatting state at current cursor/selection
        Q_PROPERTY(bool bold READ bold NOTIFY formatStateChanged)
        Q_PROPERTY(bool italic READ italic NOTIFY formatStateChanged)
        Q_PROPERTY(bool underline READ underline NOTIFY formatStateChanged)
        Q_PROPERTY(bool strikeout READ strikeout NOTIFY formatStateChanged)
        Q_PROPERTY(bool highlighted READ highlighted NOTIFY formatStateChanged)
        Q_PROPERTY(bool inlineCode READ inlineCode NOTIFY formatStateChanged)
        Q_PROPERTY(int headingLevel READ headingLevel NOTIFY formatStateChanged)
        Q_PROPERTY(int listStyle READ listStyle NOTIFY formatStateChanged)

        // Live document statistics
        Q_PROPERTY(int wordCount READ wordCount NOTIFY statsChanged)
        Q_PROPERTY(int characterCount READ characterCount NOTIFY statsChanged)
        Q_PROPERTY(int readingMinutes READ readingMinutes NOTIFY statsChanged)

        // Find-in-Note state
        Q_PROPERTY(QString findQuery READ findQuery NOTIFY findStateChanged)
        Q_PROPERTY(int findMatchCount READ findMatchCount NOTIFY findStateChanged)
        Q_PROPERTY(int findCurrentIndex READ findCurrentIndex NOTIFY findStateChanged)

        // Inline #NoteLink & @TaskLink mention state
        Q_PROPERTY(bool noteMentionActive READ noteMentionActive NOTIFY noteMentionChanged)
        Q_PROPERTY(QString noteMentionQuery READ noteMentionQuery NOTIFY noteMentionChanged)
        Q_PROPERTY(int noteMentionStartPos READ noteMentionStartPos NOTIFY noteMentionChanged)
        Q_PROPERTY(QString mentionTrigger READ mentionTrigger NOTIFY noteMentionChanged)

        // Inline WhatsApp-style Voice Note overlay anchors
        Q_PROPERTY(QVariantList voiceNotes READ voiceNotes NOTIFY voiceNotesChanged)

    public:
        explicit NoteEditorHelper(QObject* parent = nullptr);

        // Document & Selection Accessors
        QQuickTextDocument* document() const { return m_document.data(); }
        void setDocument(QQuickTextDocument* document);

        int cursorPosition() const { return m_cursorPosition; }
        void setCursorPosition(int position);

        int selectionStart() const { return m_selectionStart; }
        void setSelectionStart(int start);

        int selectionEnd() const { return m_selectionEnd; }
        void setSelectionEnd(int end);

        bool loading() const { return m_loading; }
        void setLoading(bool loading);

        QString hoveredLink() const { return m_hoveredLink; }
        void setHoveredLink(const QString& link);

        qreal viewportWidth() const { return m_viewportWidth; }
        void setViewportWidth(qreal width);

        // Formatting State Getters
        bool bold() const { return m_bold; }
        bool italic() const { return m_italic; }
        bool underline() const { return m_underline; }
        bool strikeout() const { return m_strikeout; }
        bool highlighted() const { return m_highlighted; }
        bool inlineCode() const { return m_inlineCode; }
        int headingLevel() const { return m_headingLevel; }
        int listStyle() const { return m_listStyle; }

        // Stats Getters
        int wordCount() const { return m_wordCount; }
        int characterCount() const { return m_characterCount; }
        int readingMinutes() const { return m_readingMinutes; }

        // Find-in-Note Getters
        QString findQuery() const { return m_findQuery; }
        int findMatchCount() const { return static_cast<int>(m_findMatches.size()); }
        int findCurrentIndex() const { return m_findCurrentIndex; }

        // Inline Note & Task Mention Getters
        bool noteMentionActive() const { return m_noteMentionActive; }
        QString noteMentionQuery() const { return m_noteMentionQuery; }
        int noteMentionStartPos() const { return m_noteMentionStartPos; }
        QString mentionTrigger() const { return m_mentionTrigger; }
        QVariantList voiceNotes() const { return m_voiceNotes; }

        // Rich-Text Formatting Actions
        Q_INVOKABLE void toggleBold();
        Q_INVOKABLE void toggleItalic();
        Q_INVOKABLE void toggleUnderline();
        Q_INVOKABLE void toggleStrikeout();
        Q_INVOKABLE void setHeadingLevel(int level);
        Q_INVOKABLE void toggleList(int style);
        Q_INVOKABLE void toggleInlineCode(const QColor& bgColor);
        Q_INVOKABLE void toggleHighlight(const QColor& highlightColor);
        Q_INVOKABLE void indentSelection(bool outdent = false);

        // Right-click Context Inspection & Attachment/Tag Actions
        Q_INVOKABLE QVariantMap inspectContextAt(int charPosition, const QString& linkAtCursor) const;
        Q_INVOKABLE void setAttachmentColors(int blockPosition,
                                             const QString& filePath,
                                             const QString& badgeColorHex,
                                             const QString& footerColorHex);
        Q_INVOKABLE void removeFragmentAt(int startPos, int endPos);

        // Stats, Find-in-Note & Image Resource Actions
        Q_INVOKABLE void refreshStats();
        Q_INVOKABLE void setFindQuery(const QString& query);
        Q_INVOKABLE void findNext();
        Q_INVOKABLE void findPrevious();
        Q_INVOKABLE void clearFind();
        Q_INVOKABLE void prepareHtmlImages(const QString& html, bool isDarkMode, qreal dpr = 1.0);
        Q_INVOKABLE void preloadDocumentImages(bool isDarkMode, qreal dpr = 1.0);
        Q_INVOKABLE void reloadDocumentImages(bool isDarkMode, qreal dpr = 1.0);
        Q_INVOKABLE void insertCenteredAttachmentHtml(const QString& html);
        Q_INVOKABLE void removeAttachmentFromDocument(const QString& filePath);

        // Inline Note & Task Mention Actions
        Q_INVOKABLE void insertNoteLink(int noteId, const QString& noteTitle,
                                        const QColor& linkColor, bool isDarkMode = false, qreal dpr = 1.0);
        Q_INVOKABLE void insertTaskLink(int taskId, const QString& taskTitle,
                                        const QColor& linkColor, bool isDarkMode = false, qreal dpr = 1.0);
        Q_INVOKABLE void dismissNoteMention();

    signals:
        void documentChanged();
        void cursorPositionChanged();
        void selectionChanged();
        void loadingChanged();
        void hoveredLinkChanged();
        void viewportWidthChanged();
        void formatStateChanged();
        void statsChanged();
        void findStateChanged();
        void contentEdited();
        void focusEditorRequested();
        void selectRangeRequested(int start, int end);
        void noteMentionChanged();
        void voiceNotesChanged();

    private:
        struct MatchRange
        {
            int start{0};
            int end{0};
        };

        QTextDocument* textDocument() const;
        QTextCursor activeCursor() const;
        void applyInlineFormat(const QTextCharFormat& fmt, bool clearBackground = false);
        void clearPendingFormat();
        void refreshFormatState();
        void rebuildFindMatches();
        void syncUndoRedoCounters();
        void loadDocumentImagesInternal(bool isDarkMode, qreal dpr, bool forceReload);
        bool normalizeAttachmentBlocks();
        void refreshVoiceNotes();
        void stepHoverAnimation();
        void onContentsChange(int position, int charsRemoved, int charsAdded);
        void onContentsChanged();
        void updateNoteMentionState();
        void insertInlineBadge(const QString& prefix, const QString& displayTitle,
                               const QString& href, const QColor& linkColor, bool isDarkMode, qreal dpr);

        QPointer<QQuickTextDocument> m_document;
        int m_cursorPosition{0};
        int m_selectionStart{0};
        int m_selectionEnd{0};

        // Pending character format for typing ahead when no text is selected
        QTextCharFormat m_pendingFormat;
        bool m_pendingClearBg{false};
        bool m_hasPendingFormat{false};
        int m_pendingPos{-1};
        bool m_applyingPending{false};
        bool m_loading{false};
        quint64 m_loadGeneration{0};
        int m_lastUndoSteps{0};
        int m_lastRedoSteps{0};

        // Cached display theme, DPR, viewport width & smooth 60fps hover fade state for inline tags & attachments
        bool m_isDarkMode{false};
        qreal m_devicePixelRatio{1.0};
        qreal m_viewportWidth{0.0};
        QString m_hoveredLink;
        QHash<QString, qreal> m_linkHoverProgress;
        QHash<QString, QImage> m_baseAttachmentImages;
        QTimer m_hoverTimer;
        QElapsedTimer m_hoverElapsed;
        QTimer m_statsTimer;

        bool m_bold{false};
        bool m_italic{false};
        bool m_underline{false};
        bool m_strikeout{false};
        bool m_highlighted{false};
        bool m_inlineCode{false};
        int m_headingLevel{0};
        int m_listStyle{0};

        int m_wordCount{0};
        int m_characterCount{0};
        int m_readingMinutes{0};

        QString m_findQuery;
        std::vector<MatchRange> m_findMatches;
        int m_findCurrentIndex{0};

        bool m_noteMentionActive{false};
        QString m_noteMentionQuery;
        QString m_mentionTrigger;
        int m_noteMentionStartPos{-1};
        int m_noteMentionDismissedPos{-1};
        QVariantList m_voiceNotes;
    };
} // namespace Beacon::Notes

#endif // BEACONMODULES_NOTEEDITORHELPER_H

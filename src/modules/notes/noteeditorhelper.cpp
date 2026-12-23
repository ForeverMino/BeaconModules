#include "noteeditorhelper.h"

#include <QFont>
#include <QMetaObject>
#include <QPointer>
#include <QTextBlockFormat>
#include <QTextDocument>
#include <QTextList>
#include <algorithm>
#include <array>

namespace Beacon::Notes
{
    namespace
    {
        // Pixel sizes for H1-H5 headings relative to 15px body text
        constexpr std::array kHeadingPixelSizes = {0, 28, 24, 21, 18, 16};

        QStringList defaultBodyFamilies(const QTextDocument* doc)
        {
            const QFont font = doc->defaultFont();
            return font.families().isEmpty() ? QStringList{font.family()} : font.families();
        }

        // Builds a clean normal-body char format matching the document's default font
        QTextCharFormat defaultBodyCharFormat(const QTextDocument* doc)
        {
            QTextCharFormat fmt;
            fmt.setFontFamilies(defaultBodyFamilies(doc));
            fmt.setFontWeight(QFont::Normal);
            fmt.setFontItalic(false);
            fmt.setFontUnderline(false);
            fmt.setFontStrikeOut(false);
            fmt.setFontFixedPitch(false);
            fmt.setBackground(Qt::NoBrush);
            fmt.setProperty(QTextFormat::FontSizeAdjustment, 0);
            if (const QFont defaultFont = doc->defaultFont(); defaultFont.pixelSize() > 0)
            {
                fmt.setProperty(QTextFormat::FontPixelSize, defaultFont.pixelSize());
            }
            else if (defaultFont.pointSizeF() > 0)
            {
                fmt.setFontPointSize(defaultFont.pointSizeF());
            }
            return fmt;
        }

        // Resets a block's heading, list indent, and block character format back to normal body text
        void resetBlockToBody(const QTextBlock& block)
        {
            if (!block.isValid()) return;

            QTextCursor bc(block);
            if (QTextList* list = bc.currentList())
            {
                list->remove(block);
            }

            QTextBlockFormat bf = bc.blockFormat();
            bf.setHeadingLevel(0);
            bf.setIndent(0);
            bc.setBlockFormat(bf);

            QTextCharFormat bcf = bc.blockCharFormat();
            bcf.clearProperty(QTextFormat::FontSizeAdjustment);
            bcf.clearProperty(QTextFormat::FontPointSize);
            bcf.clearProperty(QTextFormat::FontPixelSize);
            bcf.setFontWeight(QFont::Normal);
            bcf.setFontItalic(false);
            bcf.setFontUnderline(false);
            bcf.setFontStrikeOut(false);
            bcf.setFontFixedPitch(false);
            bcf.setBackground(Qt::NoBrush);
            bcf.setFontFamilies(defaultBodyFamilies(block.document()));
            bc.setBlockCharFormat(bcf);
        }
    } // namespace

    NoteEditorHelper::NoteEditorHelper(QObject* parent)
        : QObject(parent)
    {
    }

    // --- Document & Cursor Plumbing ---

    void NoteEditorHelper::setDocument(QQuickTextDocument* document)
    {
        if (m_document == document) return;

        if (const QTextDocument* oldDoc = textDocument())
        {
            static_cast<void>(oldDoc->disconnect(this));
        }

        clearPendingFormat();
        ++m_loadGeneration;
        m_document = document;

        if (const QTextDocument* newDoc = textDocument())
        {
            connect(newDoc, &QTextDocument::contentsChange, this, &NoteEditorHelper::onContentsChange);
            connect(newDoc, &QTextDocument::contentsChanged, this, &NoteEditorHelper::onContentsChanged);
        }

        emit documentChanged();

        refreshFormatState();
        refreshStats();
    }

    void NoteEditorHelper::setCursorPosition(const int position)
    {
        if (m_cursorPosition == position) return;
        m_cursorPosition = position;
        if (m_hasPendingFormat && m_cursorPosition != m_pendingPos)
        {
            clearPendingFormat();
        }
        emit cursorPositionChanged();
        refreshFormatState();
    }

    void NoteEditorHelper::setSelectionStart(const int start)
    {
        if (m_selectionStart == start) return;
        m_selectionStart = start;
        if (m_selectionStart != m_selectionEnd)
        {
            clearPendingFormat();
        }
        emit selectionChanged();
        refreshFormatState();
    }

    void NoteEditorHelper::setSelectionEnd(const int end)
    {
        if (m_selectionEnd == end) return;
        m_selectionEnd = end;
        if (m_selectionStart != m_selectionEnd)
        {
            clearPendingFormat();
        }
        emit selectionChanged();
        refreshFormatState();
    }

    void NoteEditorHelper::setLoading(const bool loading)
    {
        if (m_loading == loading) return;
        m_loading = loading;
        if (m_loading)
        {
            ++m_loadGeneration;
        }
        clearPendingFormat();
        emit loadingChanged();

        if (!m_loading)
        {
            refreshFormatState();
            refreshStats();
        }
    }

    QTextDocument* NoteEditorHelper::textDocument() const
    {
        return m_document ? m_document->textDocument() : nullptr;
    }

    QTextCursor NoteEditorHelper::activeCursor() const
    {
        QTextDocument* doc = textDocument();
        if (!doc) return {};

        QTextCursor cursor(doc);
        const int maxPos = std::max(0, doc->characterCount() - 1);

        if (m_selectionStart != m_selectionEnd)
        {
            cursor.setPosition(std::clamp(m_selectionStart, 0, maxPos));
            cursor.setPosition(std::clamp(m_selectionEnd, 0, maxPos), QTextCursor::KeepAnchor);
        }
        else
        {
            cursor.setPosition(std::clamp(m_cursorPosition, 0, maxPos));
        }

        return cursor;
    }

    void NoteEditorHelper::clearPendingFormat()
    {
        m_hasPendingFormat = false;
        m_pendingPos = -1;
        m_pendingFormat = QTextCharFormat();
    }

    void NoteEditorHelper::onContentsChange(const int position, const int charsRemoved, const int charsAdded)
    {
        if (m_applyingPending || m_loading)
        {
            if (m_loading) clearPendingFormat();
            return;
        }

        // Clearing the entire document resets ghost heading/inline formatting on block 0
        if (const QTextDocument* doc = textDocument(); doc && charsRemoved > 0 && doc->characterCount() <= 1)
        {
            clearPendingFormat();
            QPointer docPtr = textDocument();
            const quint64 gen = m_loadGeneration;
            QMetaObject::invokeMethod(
                this,
                [this, docPtr, gen]
                {
                    if (m_loading || gen != m_loadGeneration || !docPtr || docPtr != textDocument()
                        || docPtr->characterCount() > 1)
                    {
                        return;
                    }
                    const QTextBlock first = docPtr->firstBlock();
                    if (!first.isValid()) return;

                    m_applyingPending = true;
                    QTextCursor cursor(first);
                    cursor.joinPreviousEditBlock();
                    resetBlockToBody(first);
                    cursor.endEditBlock();
                    m_applyingPending = false;

                    m_pendingFormat = defaultBodyCharFormat(docPtr);
                    m_hasPendingFormat = true;
                    m_pendingPos = 0;

                    refreshFormatState();
                    emit contentEdited();
                },
                Qt::QueuedConnection);
            return;
        }

        // Pressing Enter at the end of a heading starts the new empty line as normal body text
        if (const QTextDocument* doc = textDocument();
            doc && charsRemoved == 0 && charsAdded == 1 && doc->characterAt(position) == QChar::ParagraphSeparator)
        {
            const QTextBlock prevBlock = doc->findBlock(position);
            if (const QTextBlock nextBlock = doc->findBlock(position + 1);
                prevBlock.isValid() && nextBlock.isValid()
                && prevBlock.blockFormat().headingLevel() > 0
                && nextBlock.blockFormat().headingLevel() > 0
                && nextBlock.length() <= 1)
            {
                clearPendingFormat();
                QPointer docPtr = textDocument();
                const quint64 gen = m_loadGeneration;
                const int nextBlockPos = position + 1;
                QMetaObject::invokeMethod(
                    this,
                    [this, docPtr, gen, nextBlockPos]
                    {
                        if (m_loading || gen != m_loadGeneration || !docPtr || docPtr != textDocument()) return;
                        const QTextBlock block = docPtr->findBlock(nextBlockPos);
                        if (!block.isValid() || block.length() > 1) return;

                        m_applyingPending = true;
                        QTextCursor cursor(block);
                        cursor.joinPreviousEditBlock();
                        resetBlockToBody(block);
                        cursor.endEditBlock();
                        m_applyingPending = false;

                        m_pendingFormat = defaultBodyCharFormat(docPtr);
                        m_hasPendingFormat = true;
                        m_pendingPos = nextBlockPos;

                        refreshFormatState();
                        emit contentEdited();
                    },
                    Qt::QueuedConnection);
                return;
            }
        }

        if (m_hasPendingFormat && charsAdded > 0 && position == m_pendingPos)
        {
            const QTextCharFormat pending = m_pendingFormat;
            clearPendingFormat();

            QPointer docPtr = textDocument();
            const quint64 gen = m_loadGeneration;
            QMetaObject::invokeMethod(
                this,
                [this, docPtr, gen, position, charsAdded, pending]
                {
                    if (m_loading || gen != m_loadGeneration || !docPtr || docPtr != textDocument()) return;
                    const int maxPos = std::max(0, docPtr->characterCount() - 1);
                    const int start = std::clamp(position, 0, maxPos);
                    const int end = std::clamp(position + charsAdded, 0, maxPos);
                    if (end <= start) return;

                    m_applyingPending = true;
                    QTextCursor cursor(docPtr);
                    cursor.setPosition(start);
                    cursor.setPosition(end, QTextCursor::KeepAnchor);
                    cursor.joinPreviousEditBlock();
                    cursor.mergeCharFormat(pending);
                    cursor.endEditBlock();
                    m_applyingPending = false;

                    refreshFormatState();
                    emit contentEdited();
                },
                Qt::QueuedConnection);
        }
        else if (charsRemoved > 0 || charsAdded > 0)
        {
            clearPendingFormat();
        }
    }

    void NoteEditorHelper::onContentsChanged()
    {
        if (m_applyingPending || m_loading) return;

        refreshFormatState();
        refreshStats();

        if (!m_findQuery.isEmpty())
        {
            rebuildFindMatches();
            if (m_findMatches.empty())
            {
                m_findCurrentIndex = 0;
            }
            else if (m_findCurrentIndex <= 0 || m_findCurrentIndex > static_cast<int>(m_findMatches.size()))
            {
                m_findCurrentIndex = std::clamp(m_findCurrentIndex, 1, static_cast<int>(m_findMatches.size()));
            }
            emit findStateChanged();
        }
    }

    void NoteEditorHelper::refreshFormatState()
    {
        bool newBold = false;
        bool newItalic = false;
        bool newUnderline = false;
        bool newStrikeout = false;
        bool newInlineCode = false;
        bool newHighlighted = false;
        int newHeadingLevel = 0;
        int newListStyle = 0;

        if (const QTextCursor cursor = activeCursor(); !cursor.isNull())
        {
            QTextCharFormat cf = cursor.charFormat();
            if (m_hasPendingFormat && !cursor.hasSelection() && m_cursorPosition == m_pendingPos)
            {
                cf.merge(m_pendingFormat);
            }

            newBold = cf.fontWeight() >= QFont::Bold;
            newItalic = cf.fontItalic();
            newUnderline = cf.fontUnderline();
            newStrikeout = cf.fontStrikeOut();
            newInlineCode = cf.fontFixedPitch();
            newHighlighted = !newInlineCode
                && cf.background().style() != Qt::NoBrush
                && cf.background().color().alpha() > 0;
            newHeadingLevel = cursor.blockFormat().headingLevel();

            if (const QTextList* list = cursor.currentList())
            {
                if (const auto style = list->format().style(); style == QTextListFormat::ListDisc)
                {
                    newListStyle = 1;
                }
                else if (style == QTextListFormat::ListDecimal)
                {
                    newListStyle = 2;
                }
            }
        }

        if (m_bold != newBold || m_italic != newItalic || m_underline != newUnderline
            || m_strikeout != newStrikeout || m_inlineCode != newInlineCode
            || m_highlighted != newHighlighted || m_headingLevel != newHeadingLevel
            || m_listStyle != newListStyle)
        {
            m_bold = newBold;
            m_italic = newItalic;
            m_underline = newUnderline;
            m_strikeout = newStrikeout;
            m_inlineCode = newInlineCode;
            m_highlighted = newHighlighted;
            m_headingLevel = newHeadingLevel;
            m_listStyle = newListStyle;
            emit formatStateChanged();
        }
    }

    // --- Inline Character Formatting ---

    void NoteEditorHelper::applyInlineFormat(const QTextCharFormat& fmt)
    {
        QTextCursor cursor = activeCursor();
        if (cursor.isNull()) return;

        // If no selection, format the surrounding word only when the caret sits strictly inside it
        if (!cursor.hasSelection())
        {
            QTextCursor wordCursor = cursor;
            wordCursor.select(QTextCursor::WordUnderCursor);
            if (!wordCursor.selectedText().trimmed().isEmpty()
                && cursor.position() > wordCursor.selectionStart()
                && cursor.position() < wordCursor.selectionEnd())
            {
                cursor = wordCursor;
            }
        }

        bool modifiedDocument = false;
        if (cursor.hasSelection())
        {
            clearPendingFormat();
            m_applyingPending = true;
            cursor.mergeCharFormat(fmt);
            m_applyingPending = false;
            modifiedDocument = true;
        }
        else
        {
            if (cursor.block().length() <= 1)
            {
                m_applyingPending = true;
                cursor.mergeBlockCharFormat(fmt);
                m_applyingPending = false;
            }

            if (!m_hasPendingFormat || m_pendingPos != m_cursorPosition)
            {
                m_pendingFormat = fmt;
            }
            else
            {
                m_pendingFormat.merge(fmt);
            }
            m_hasPendingFormat = true;
            m_pendingPos = m_cursorPosition;
        }

        refreshFormatState();
        if (modifiedDocument)
        {
            emit contentEdited();
        }
        else
        {
            emit focusEditorRequested();
        }
    }

    void NoteEditorHelper::toggleBold()
    {
        QTextCharFormat fmt;
        fmt.setFontWeight(m_bold ? QFont::Normal : QFont::Bold);
        applyInlineFormat(fmt);
    }

    void NoteEditorHelper::toggleItalic()
    {
        QTextCharFormat fmt;
        fmt.setFontItalic(!m_italic);
        applyInlineFormat(fmt);
    }

    void NoteEditorHelper::toggleUnderline()
    {
        QTextCharFormat fmt;
        fmt.setFontUnderline(!m_underline);
        applyInlineFormat(fmt);
    }

    void NoteEditorHelper::toggleStrikeout()
    {
        QTextCharFormat fmt;
        fmt.setFontStrikeOut(!m_strikeout);
        applyInlineFormat(fmt);
    }

    void NoteEditorHelper::toggleInlineCode(const QColor& bgColor)
    {
        const QTextDocument* doc = textDocument();
        if (!doc) return;

        QTextCharFormat fmt;
        if (!m_inlineCode)
        {
            fmt.setFontFamilies({QStringLiteral("JetBrains Mono")});
            fmt.setFontFixedPitch(true);
            fmt.setBackground(bgColor);
        }
        else
        {
            fmt.setFontFamilies(defaultBodyFamilies(doc));
            fmt.setFontFixedPitch(false);
            fmt.setBackground(Qt::NoBrush);
        }

        applyInlineFormat(fmt);
    }

    void NoteEditorHelper::toggleHighlight(const QColor& highlightColor)
    {
        const QTextDocument* doc = textDocument();
        if (!doc) return;

        QTextCharFormat fmt;
        if (!m_highlighted)
        {
            if (m_inlineCode)
            {
                fmt.setFontFamilies(defaultBodyFamilies(doc));
                fmt.setFontFixedPitch(false);
            }
            fmt.setBackground(highlightColor);
        }
        else
        {
            fmt.setBackground(Qt::NoBrush);
        }

        applyInlineFormat(fmt);
    }

    // --- Block Formatting (Headings & Lists) ---

    void NoteEditorHelper::setHeadingLevel(const int level)
    {
        QTextDocument* doc = textDocument();
        if (!doc) return;

        const int targetLevel = std::clamp(level, 0, 5);
        const QTextCursor cursor = activeCursor();
        if (cursor.isNull()) return;

        // Span full blocks covered by cursor/selection without touching preceding blocks
        const int selStart = cursor.selectionStart();
        const int selEnd = cursor.selectionEnd();
        const bool hadSelection = cursor.hasSelection();

        QTextCursor blockCursor(doc);
        blockCursor.setPosition(selStart);
        blockCursor.movePosition(QTextCursor::StartOfBlock);
        blockCursor.setPosition(selEnd, QTextCursor::KeepAnchor);
        blockCursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);

        QTextBlockFormat blockFmt;
        blockFmt.setHeadingLevel(targetLevel);

        QTextCharFormat charFmt;
        charFmt.setFontWeight(targetLevel > 0 ? QFont::Bold : QFont::Normal);
        charFmt.setProperty(QTextFormat::FontSizeAdjustment, 0);
        if (targetLevel > 0)
        {
            charFmt.setProperty(QTextFormat::FontPixelSize, kHeadingPixelSizes[static_cast<size_t>(targetLevel)]);
        }
        else if (const QFont defaultFont = doc->defaultFont(); defaultFont.pixelSize() > 0)
        {
            charFmt.setProperty(QTextFormat::FontPixelSize, defaultFont.pixelSize());
        }
        else if (defaultFont.pointSizeF() > 0)
        {
            charFmt.setFontPointSize(defaultFont.pointSizeF());
        }

        m_applyingPending = true;
        blockCursor.beginEditBlock();
        blockCursor.mergeBlockFormat(blockFmt);

        if (targetLevel == 0)
        {
            QTextBlock block = doc->findBlock(blockCursor.selectionStart());
            const QTextBlock endBlock = doc->findBlock(blockCursor.selectionEnd());
            while (block.isValid())
            {
                QTextCursor bc(block);
                QTextCharFormat bcf = bc.blockCharFormat();
                bcf.clearProperty(QTextFormat::FontSizeAdjustment);
                bcf.clearProperty(QTextFormat::FontPointSize);
                bcf.clearProperty(QTextFormat::FontPixelSize);
                bcf.setFontWeight(QFont::Normal);
                bc.setBlockCharFormat(bcf);
                if (block == endBlock) break;
                block = block.next();
            }
        }
        else
        {
            blockCursor.mergeBlockCharFormat(charFmt);
        }

        if (blockCursor.hasSelection())
        {
            blockCursor.mergeCharFormat(charFmt);
        }

        blockCursor.endEditBlock();
        m_applyingPending = false;

        // Keep pending typing format aligned on empty blocks
        if (!hadSelection && cursor.block().length() <= 1)
        {
            if (!m_hasPendingFormat || m_pendingPos != m_cursorPosition)
            {
                m_pendingFormat = charFmt;
            }
            else
            {
                m_pendingFormat.merge(charFmt);
            }
            m_hasPendingFormat = true;
            m_pendingPos = m_cursorPosition;
        }
        else
        {
            clearPendingFormat();
        }

        refreshFormatState();
        emit contentEdited();
    }

    void NoteEditorHelper::toggleList(const int style)
    {
        const QTextDocument* doc = textDocument();
        if (!doc) return;

        QTextCursor cursor = activeCursor();
        if (cursor.isNull()) return;

        const auto desiredStyle = style == 2 ? QTextListFormat::ListDecimal : QTextListFormat::ListDisc;

        m_applyingPending = true;
        cursor.beginEditBlock();

        if (QTextList* existingList = cursor.currentList())
        {
            if (style == 0 || existingList->format().style() == desiredStyle)
            {
                QTextBlock block = doc->findBlock(cursor.selectionStart());
                const QTextBlock endBlock = doc->findBlock(cursor.selectionEnd());
                while (block.isValid())
                {
                    if (QTextList* blockList = block.textList())
                    {
                        blockList->remove(block);
                    }
                    QTextCursor bc(block);
                    QTextBlockFormat bf;
                    bf.setIndent(0);
                    bc.mergeBlockFormat(bf);
                    if (block == endBlock) break;
                    block = block.next();
                }
            }
            else
            {
                QTextListFormat lf = existingList->format();
                lf.setStyle(desiredStyle);
                existingList->setFormat(lf);
            }
        }
        else if (style == 1 || style == 2)
        {
            QTextListFormat lf;
            lf.setStyle(desiredStyle);
            cursor.createList(lf);
        }

        cursor.endEditBlock();
        m_applyingPending = false;
        refreshFormatState();
        emit contentEdited();
    }

    // --- Live Document Stats ---

    void NoteEditorHelper::refreshStats()
    {
        int newChars = 0;
        int newWords = 0;
        int newMins = 0;

        if (const QTextDocument* doc = textDocument())
        {
            const QString plain = doc->toPlainText();
            bool inWord = false;
            for (const QChar ch : plain)
            {
                if (ch == QChar::ObjectReplacementCharacter)
                {
                    inWord = false;
                    continue;
                }
                ++newChars;
                if (ch.isSpace())
                {
                    inWord = false;
                }
                else if (!inWord)
                {
                    inWord = true;
                    ++newWords;
                }
            }

            if (newWords > 0)
            {
                newMins = std::max(1, (newWords + 199) / 200);
            }
        }

        if (m_wordCount != newWords || m_characterCount != newChars || m_readingMinutes != newMins)
        {
            m_wordCount = newWords;
            m_characterCount = newChars;
            m_readingMinutes = newMins;
            emit statsChanged();
        }
    }

    // --- Find-in-Note ---

    void NoteEditorHelper::setFindQuery(const QString& query)
    {
        m_findQuery = query;
        rebuildFindMatches();
        if (!m_findMatches.empty())
        {
            m_findCurrentIndex = 1;
            emit selectRangeRequested(m_findMatches[0].start, m_findMatches[0].end);
        }
        else
        {
            m_findCurrentIndex = 0;
        }

        emit findStateChanged();
    }

    void NoteEditorHelper::findNext()
    {
        rebuildFindMatches();
        if (m_findMatches.empty())
        {
            m_findCurrentIndex = 0;
            emit findStateChanged();
            return;
        }

        m_findCurrentIndex = m_findCurrentIndex % static_cast<int>(m_findMatches.size()) + 1;
        const auto [start, end] = m_findMatches[static_cast<size_t>(m_findCurrentIndex - 1)];
        emit findStateChanged();
        emit selectRangeRequested(start, end);
    }

    void NoteEditorHelper::findPrevious()
    {
        rebuildFindMatches();
        if (m_findMatches.empty())
        {
            m_findCurrentIndex = 0;
            emit findStateChanged();
            return;
        }

        m_findCurrentIndex = m_findCurrentIndex <= 1 ? static_cast<int>(m_findMatches.size()) : m_findCurrentIndex - 1;
        const auto [start, end] = m_findMatches[static_cast<size_t>(m_findCurrentIndex - 1)];
        emit findStateChanged();
        emit selectRangeRequested(start, end);
    }

    void NoteEditorHelper::clearFind()
    {
        if (m_findQuery.isEmpty() && m_findMatches.empty() && m_findCurrentIndex == 0) return;

        m_findQuery.clear();
        m_findMatches.clear();
        m_findCurrentIndex = 0;
        emit findStateChanged();
    }

    void NoteEditorHelper::rebuildFindMatches()
    {
        m_findMatches.clear();
        const QTextDocument* doc = textDocument();
        if (!doc || m_findQuery.isEmpty()) return;

        QTextCursor match = doc->find(m_findQuery, 0);
        while (!match.isNull())
        {
            m_findMatches.push_back({.start = match.selectionStart(), .end = match.selectionEnd()});
            match = doc->find(m_findQuery, match.selectionEnd());
        }
    }
} // namespace Beacon::Notes

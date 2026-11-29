#include "worksheettexteditoritem.h"
#include "worksheet.h"
#include "worksheetentry.h"
#include "lib/renderer.h"
#include "lib/session.h"
#include "worksheetcursor.h"
#include "worksheetview.h"
#include "settings.h"

#include <KColorScheme>
#include <KSyntaxHighlighting/Repository>
#include <KActionCollection>

#include <QApplication>
#include <QClipboard>
#include <QAbstractTextDocumentLayout>
#include <QTextBlock>
#include <QTextLine>
#include <QTimer>
#include <QGraphicsSceneResizeEvent>
#include <QPainter>
#include <QScrollBar>
#include <QAction>
#include <QMimeData>
#include <QColorDialog>
#include <QFontDatabase>

WorksheetTextEditorItem::WorksheetTextEditorItem(EditorMode initialMode, WorksheetEntry* parentEntry, QGraphicsItem* parent)
    : QGraphicsProxyWidget(parent),m_mode(initialMode)
{
    m_editor = KTextEditor::Editor::instance();
    m_document = m_editor->createDocument(nullptr);
    m_view = m_document->createView(nullptr);

    m_view->setAttribute(Qt::WA_TranslucentBackground, true);
    m_view->setAnnotationBorderVisible(false);
    m_view->setStatusBarEnabled(false);

    m_view->setConfigValue(QStringLiteral("scrollbar-minimap"), false);
    m_view->setConfigValue(QStringLiteral("scrollbar-preview"), false);
    m_view->setConfigValue(QStringLiteral("folding-bar"), false);
    m_view->setConfigValue(QStringLiteral("folding-preview"), false);
    m_view->setConfigValue(QStringLiteral("line-numbers"), false);

#if KCOREADDONS_VERSION >= QT_VERSION_CHECK(6, 20, 0)
    m_view->setConfigValue(QStringLiteral("disable-current-line-highlight-if-inactive"), true);
    m_view->setConfigValue(QStringLiteral("hide-cursor-if-inactive"), true);
    m_view->setConfigValue(QStringLiteral("disable-bracket-match-highlight-if-inactive"), true);
#endif

    if (m_view)
    {
        if (QScrollBar* vScrollBar = m_view->verticalScrollBar())
            vScrollBar->setFixedWidth(0);
        if (QScrollBar* hScrollBar = m_view->horizontalScrollBar())
            hScrollBar->setFixedHeight(0);
    }

    setWidget(m_view);
    setAcceptDrops(true);

    setFocusPolicy(Qt::StrongFocus);
    m_view->setFocusPolicy(Qt::StrongFocus);
    m_view->setFocus();

    QFont fixedFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    m_view->setFont(fixedFont);
    m_currentFont = fixedFont;
    m_currentFontPointSize = m_currentFont.pointSize() > 0 ? m_currentFont.pointSize() : 10;

    setupLineHeight();

    const auto theme = m_view->theme();

    if (theme.isValid())
        m_themeDefaultBackgroundColor = theme.editorColor(KSyntaxHighlighting::Theme::BackgroundColor);
    else
    {
        const auto& repository = KTextEditor::Editor::instance()->repository();
        const auto& defaultTheme = repository.defaultTheme();
        m_themeDefaultBackgroundColor = defaultTheme.editorColor(KSyntaxHighlighting::Theme::BackgroundColor);
    }

    const bool isEditable = (m_mode == EditorMode::Editable);
    m_document->setReadWrite(isEditable);
    if(isEditable)
    {
        // defer connection after initial creation/load was completed
        QTimer::singleShot(0, this, [this, parentEntry] ()
        {
            connect(this, &WorksheetTextEditorItem::sizeChanged, parentEntry, &WorksheetEntry::recalculateSize);
        });
    }

    connect(m_document, &KTextEditor::Document::textChanged, this, &WorksheetTextEditorItem::testSize);
    connect(m_view, &KTextEditor::View::selectionChanged, this, &WorksheetTextEditorItem::selectionChanged);
    connect(QApplication::clipboard(), &QClipboard::dataChanged, this, &WorksheetTextEditorItem::clipboardChanged);
    connect(m_document, &KTextEditor::Document::readWriteChanged, this, [this]()
    {
        selectionChanged();
        clipboardChanged();
    });
    connect(m_view->actionCollection()->action(QStringLiteral("edit_undo")), &QAction::changed, this, [this]()
    {
        Q_EMIT undoAvailable(isUndoAvailable());
    });
    connect(m_view->actionCollection()->action(QStringLiteral("edit_redo")), &QAction::changed, this, [this]()
    {
        Q_EMIT redoAvailable(isRedoAvailable());
    });

    connect(m_view, &KTextEditor::View::cursorPositionChanged, this, [this]()
    {
        auto cursor = m_view->cursorPosition();
        if (!cursor.isValid())
            return;

        const int lineLength = m_document->lineLength(cursor.line());
        const QString textLine = m_document->text(KTextEditor::Range(cursor.line(), 0, cursor.line(), lineLength));

        static QRegularExpression urlRegex(QStringLiteral("https?://[^\\s]+"));
        auto match = urlRegex.match(textLine);
        if(match.hasMatch())
            QApplication::setOverrideCursor(Qt::PointingHandCursor);
        else
            QApplication::restoreOverrideCursor();
    });

    connect(this, &WorksheetTextEditorItem::menuCreated, parentEntry, &WorksheetEntry::populateMenu, Qt::DirectConnection);
    connect(this, &WorksheetTextEditorItem::deleteEntry, [parentEntry](){ parentEntry->startRemoving(); });

    connect(this, &WorksheetTextEditorItem::receivedFocus, this, [this]()
    {
        if(!m_view->hasFocus())
            m_view->setFocus();
    });

    const auto& viewRect = m_view->contentsRect();
    m_size = QSizeF(viewRect.width(), viewRect.height());

    if (m_view->isVisible())
        m_view->setFocus();

    m_view->installEventFilter(this);
}

WorksheetTextEditorItem::~WorksheetTextEditorItem()
{
    if(worksheet() && this == worksheet()->LastFocusedTextItem())
        worksheet()->updateFocusedTextItem(static_cast<WorksheetTextEditorItem*>(nullptr));
    if(worksheet())
        worksheet()->removeRequestedWidth(this);
    if (m_customCompleter)
        delete m_customCompleter;
}

KTextEditor::View* WorksheetTextEditorItem::view() const
{
    return m_view;
}

KTextEditor::Document* WorksheetTextEditorItem::document() const
{
    return m_document;
}

QString WorksheetTextEditorItem::toPlainText() const
{
    return m_document? m_document->text() : QString();
}

void WorksheetTextEditorItem::setPlainText(const QString& text)
{
    m_document->setText(text);
}

void WorksheetTextEditorItem::clear()
{
    m_document->clear();
}

void WorksheetTextEditorItem::insertText(const QString& text)
{
    m_document->insertText(m_view->cursorPosition(), text);
}

void WorksheetTextEditorItem::clearSelection()
{
    m_view->setSelection(KTextEditor::Range::invalid());
    selectionChanged();
}

void WorksheetTextEditorItem::setBackgroundColor(const QColor& color)
{
    QColor bgColorToApply = color.isValid() ? color : m_themeDefaultBackgroundColor;
    QPalette pal = m_view->palette();
    pal.setColor(QPalette::Base, bgColorToApply);
    m_view->setPalette(pal);

    m_view->setConfigValue(QStringLiteral("background-color"), bgColorToApply.name());
}

QColor WorksheetTextEditorItem::backgroundColor() const
{
    if (m_view)
        return m_view->palette().color(QPalette::Base);
    return QColor();
}

void WorksheetTextEditorItem::setDefaultTextColor(const QColor& color)
{
    if (m_defaultTextColorRange)
    {
        delete m_defaultTextColorRange;
        m_defaultTextColorRange = nullptr;
    }

    m_defaultTextColor = color;

    if (color.isValid())
    {
        m_defaultTextColorAttribute = KTextEditor::Attribute::Ptr(new KTextEditor::Attribute());
        m_defaultTextColorAttribute->setForeground(color);

        m_defaultTextColorRange = m_document->newMovingRange(m_document->documentRange());
        m_defaultTextColorRange->setAttribute(m_defaultTextColorAttribute);
    }
    else if (m_defaultTextColorAttribute)
        m_defaultTextColorAttribute->clear();

    m_view->update();
}


QColor WorksheetTextEditorItem::defaultTextColor() const
{
    if (m_defaultTextColor.isValid())
        return m_defaultTextColor;
    return m_themeDefaultTextColor;
}

void WorksheetTextEditorItem::setupLineHeight()
{
    if (!m_view || !m_document)
        return;

    QFont font = m_view->font();
    if (font.pointSize() < 10)
    {
        font.setPointSize(10);
        m_currentFontPointSize = 10;
        m_view->setFont(font);
        m_currentFont = font;
    }
    else
    {
        m_currentFontPointSize = font.pointSize();
        m_currentFont = font;
    }
    m_view->setConfigValue(QStringLiteral("font"), m_currentFont);
    QFontMetrics metrics(m_view->font());
    int minHeight = metrics.height();
    m_view->setMinimumHeight(minHeight);
}

QRectF WorksheetTextEditorItem::cursorRect() const
{
    if (!m_view)
        return QRectF();

    const int lineHeight = m_view->fontMetrics().height();
    const auto& selection = m_view->selectionRange();

    if (!selection.isValid() || selection.isEmpty())
    {
        const QPoint cursorPoint = m_view->cursorToCoordinate(m_view->cursorPosition());
        return QRectF(cursorPoint.x(), cursorPoint.y(), 1, lineHeight);
    }

    const QPoint startPoint = m_view->cursorToCoordinate(selection.start());
    const QPoint endPoint = m_view->cursorToCoordinate(selection.end());

    if (selection.start().line() == selection.end().line())
        return QRectF(startPoint, endPoint).normalized().adjusted(0, 0, 0, lineHeight);

    qreal selectionTop = qMin(startPoint.y(), endPoint.y());
    qreal selectionBottom = qMax(startPoint.y(), endPoint.y()) + lineHeight;
    return QRectF(0, selectionTop, m_view->width(), selectionBottom - selectionTop);
}

QRectF WorksheetTextEditorItem::sceneCursorRect() const
{
    return mapRectToScene(cursorRect());
}

void WorksheetTextEditorItem::setFocusAt(int pos, qreal x)
{
    KTextEditor::Cursor cursor = m_view->cursorPosition();

    if (pos == TopLeft)
        cursor.setPosition(0, 0);
    else if (pos == BottomRight)
    {
        int lastLine = m_document->lines() - 1;
        int lastColumn = m_document->line(lastLine).length();
        cursor.setPosition(lastLine, lastColumn);
    }
    else
    {
        int targetLine = (pos == TopCoord) ? 0 : (m_document->lines() - 1);
        QString lineText = m_document->line(targetLine);

        int targetColumn = 0;
        QFontMetrics metrics(m_view->font());
        int widthAccumulated = 0;
        for (int col = 0; col < lineText.length(); ++col)
        {
            int charWidth = metrics.horizontalAdvance(lineText[col]);
            if (widthAccumulated + charWidth / 2 >= x)
            {
                targetColumn = col;
                break;
            }
            widthAccumulated += charWidth;
        }
        if (widthAccumulated < x)
            targetColumn = lineText.length();

        cursor.setPosition(targetLine, targetColumn);
    }

    m_view->setCursorPosition(cursor);
    Q_EMIT cursorPositionChanged(cursor);
    m_view->setFocus();
}

bool WorksheetTextEditorItem::isEditable() const
{
    return m_document && m_document->isReadWrite();
}

void WorksheetTextEditorItem::setReadOnly(bool readOnly)
{
    m_mode = readOnly ? ReadOnly : Editable;
    m_document->setReadWrite(!readOnly);
}

bool WorksheetTextEditorItem::isReadOnly() const
{
    return !isEditable();
}

void WorksheetTextEditorItem::setDoubleClickBehaviour(DoubleClickEventBehaviour behaviour)
{
    m_dblClickBehaviour = behaviour;
}

bool WorksheetTextEditorItem::completionEnabled() const
{
    return m_completionEnabled;
}

void WorksheetTextEditorItem::enableCompletion(bool enable)
{
    m_completionEnabled = enable;
}

bool WorksheetTextEditorItem::completionActive() const
{
    return m_completionActive;
}

void WorksheetTextEditorItem::activateCompletion(bool activate)
{
    m_completionActive = activate;
}

void WorksheetTextEditorItem::setSyntaxHighlightingMode(const QString& modeName)
{
    if(m_document)
        m_document->setHighlightingMode(modeName);
}

QString WorksheetTextEditorItem::syntaxHighlightingMode() const
{
    if(m_document)
        return m_document->highlightingMode();
    return QString();
}

void WorksheetTextEditorItem::setDragEnabled(bool enabled)
{
    m_dragEnabled = enabled;
}

bool WorksheetTextEditorItem::isDragEnabled() const
{
    return m_dragEnabled;
}

void WorksheetTextEditorItem::populateMenu(QMenu* menu, QPointF globalPos)
{
    auto* cut = KStandardAction::cut(this, &WorksheetTextEditorItem::cut, menu);
    auto* copy = KStandardAction::copy(this, &WorksheetTextEditorItem::copy, menu);
    auto* paste = KStandardAction::paste(this, &WorksheetTextEditorItem::paste, menu);

    cut->setEnabled(isCutAvailable());
    copy->setEnabled(isCopyAvailable());
    paste->setEnabled(isPasteAvailable());

    bool actionAdded = false;
    if(isEditable())
    {
        menu->addAction(cut);
        actionAdded = true;
    }

    if(!m_dragEnabled)
    {
        menu->addAction(copy);
        actionAdded = true;
    }

    if(isEditable())
    {
        menu->addAction(paste);
        actionAdded = true;
    }

    if(actionAdded)
        menu->addSeparator();

    Q_EMIT menuCreated(menu, mapToParent(globalPos));
}

double WorksheetTextEditorItem::width() const
{
    return m_view->width();
}

double WorksheetTextEditorItem::height() const
{
    return m_view ? m_view->height() : 0;
}

QSizeF WorksheetTextEditorItem::estimateContentSize(qreal maxWidth) const
{
    if (!m_document || !m_view)
        return QSizeF();

    constexpr int TopPadding = 1;
    constexpr int BottomPadding = 1;

    const QFontMetricsF fm(m_view->font());
    qreal maxLineWidth = 0;
    qreal totalHeight = 0;

    const int lineCount = qMax(1, m_document->lines());
    for (int i = 0; i < lineCount; ++i)
    {
        QString textLine = m_document->line(i);
        QTextLayout layout(textLine, m_view->font());
        layout.beginLayout();
        while (true)
        {
            QTextLine line = layout.createLine();
            if (!line.isValid())
                break;
            if (maxWidth > 0)
                line.setLineWidth(maxWidth);
            line.setPosition(QPointF(0, totalHeight));
            totalHeight += line.height();
            maxLineWidth = qMax<qreal>(maxLineWidth, line.naturalTextWidth());
        }
        layout.endLayout();
    }

    if (maxWidth > 0)
        maxLineWidth = qMin<qreal>(maxLineWidth, maxWidth);

    totalHeight += TopPadding + BottomPadding;

    return QSizeF(qMax(maxLineWidth, 1.0), qMax(totalHeight, fm.lineSpacing() + TopPadding + BottomPadding));
}

qreal WorksheetTextEditorItem::setItemGeometry(qreal x, qreal y, qreal w, bool centered)
{
    prepareGeometryChange();

    QSizeF contentSize = estimateContentSize(w);

    if(contentSize.width() < w && centered)
        setPos(x + w/2 - contentSize.width()/2, y);
    else
        setPos(x, y);

    m_size = contentSize;

    resize(w, contentSize.height());
    worksheet()->setRequestedWidth(this, scenePos().x() + contentSize.width() - 10);

    return contentSize.height();
}

Worksheet* WorksheetTextEditorItem::worksheet()
{
    return qobject_cast<Worksheet*>(scene());
}

WorksheetView* WorksheetTextEditorItem::worksheetView()
{
    return worksheet()->worksheetView();
}

WorksheetEntry* WorksheetTextEditorItem::worksheetEntry()
{
    return m_parentEntry;
}

bool WorksheetTextEditorItem::isUndoAvailable() const
{
    const auto* action = m_view->actionCollection()->action(QStringLiteral("edit_undo"));
    return isEditable() && action && action->isEnabled();
}

bool WorksheetTextEditorItem::isRedoAvailable() const
{
    const auto* action = m_view->actionCollection()->action(QStringLiteral("edit_redo"));
    return isEditable() && action && action->isEnabled();
}

bool WorksheetTextEditorItem::isCutAvailable() const
{
    return isEditable() && m_view && m_view->selection();
}

bool WorksheetTextEditorItem::isCopyAvailable() const
{
    return !m_dragEnabled && m_view && m_view->selection();
}

bool WorksheetTextEditorItem::isPasteAvailable() const
{
    return isEditable() && !QApplication::clipboard()->text().isEmpty();
}

KTextEditor::Range WorksheetTextEditorItem::search(const QString& pattern, KTextEditor::SearchOptions options, const KTextEditor::Cursor& start)
{
    if (!m_document)
        return KTextEditor::Range::invalid();

    KTextEditor::Range searchRange;
    if (start.isValid())
    {
        if (options & KTextEditor::Backwards)
            searchRange = KTextEditor::Range(KTextEditor::Cursor(0, 0), start);
        else
            searchRange = KTextEditor::Range(start, m_document->documentEnd());
    }
    else
        searchRange = KTextEditor::Range::invalid();

    const auto& matches = m_document->searchText(searchRange, pattern, options);

    if (matches.isEmpty())
        return KTextEditor::Range::invalid();

    return (options & KTextEditor::Backwards) ? matches.last() : matches.first();
}

bool WorksheetTextEditorItem::replace(const QString& replacement)
{
    if (!isEditable() || !m_view->selection())
        return false;

    const auto& selection = m_view->selectionRange();
    if (selection.isValid() && !selection.isEmpty())
    {
        m_document->replaceText(selection, replacement);
        m_view->setSelection(KTextEditor::Range::invalid());
        return true;
    }
    return false;
}

void WorksheetTextEditorItem::replaceAll(const QString& pattern, const QString& replacement, KTextEditor::SearchOptions options)
{
    if (!isEditable() || pattern.isEmpty())
        return;
    options &= ~KTextEditor::SearchOption::Backwards;

    KTextEditor::Cursor searchStartCursor(0, 0);
    while (true) {
        const auto& foundRange = search(pattern, options, searchStartCursor);
        if (!foundRange.isValid())
            break;
        m_document->replaceText(foundRange, replacement);
        searchStartCursor.setPosition(foundRange.start().line(), foundRange.start().column() + replacement.length());
    }
}

void WorksheetTextEditorItem::setTextBackgroundColor()
{
    if (!m_view || !m_document)
        return;
    QColor current = backgroundColor();
    QColor chosen = QColorDialog::getColor(current, worksheetView());
    if (!chosen.isValid())
        return;
    setBackgroundColor(chosen);
}

void WorksheetTextEditorItem::setTextBold(bool bold)
{
    if (!m_view)
        return;
    m_currentFont.setBold(bold);
    applyFontState();
}

void WorksheetTextEditorItem::setTextItalic(bool italic)
{
    if (!m_view)
        return;
    m_currentFont.setItalic(italic);
    applyFontState();
}

void WorksheetTextEditorItem::setTextUnderline(bool underline)
{
    if (!m_view)
        return;
    m_currentFont.setUnderline(underline);
    applyFontState();
}

void WorksheetTextEditorItem::setTextStrikeOut(bool strikeOut)
{
    if (!m_view)
        return;
    m_currentFont.setStrikeOut(strikeOut);
    applyFontState();
}

void WorksheetTextEditorItem::setAlignment(Qt::Alignment alignment)
{
    Q_UNUSED(alignment);
}

void WorksheetTextEditorItem::setFontFamily(const QString& family)
{
    if (!m_view)
        return;
    if (!family.isEmpty())
        m_currentFont.setFamily(family);
    applyFontState();
}

void WorksheetTextEditorItem::setFontSize(int size)
{
    if (!m_view || size <= 0)
        return;
    m_currentFontPointSize = size;
    m_currentFont.setPointSize(m_currentFontPointSize);
    applyFontState();
}

void WorksheetTextEditorItem::applyFontState()
{
    m_currentFont.setPointSize(m_currentFontPointSize);
    m_view->setFont(m_currentFont);
    m_view->setConfigValue(QStringLiteral("font"), m_currentFont);

    testSize();
}

void WorksheetTextEditorItem::setFont(const QFont& font)
{
    if (!m_view)
        return;

    if (font.pointSize() > 0)
        m_currentFontPointSize = font.pointSize();

    m_currentFont = font;
    m_currentFont.setPointSize(m_currentFontPointSize);
    applyFontState();
}

void WorksheetTextEditorItem::setTheme(const QString& themeName)
{
    if (!m_view) return;

    m_view->setConfigValue(QStringLiteral("theme"), themeName);

    const auto& theme = m_view->theme();
    if (theme.isValid())
        m_themeDefaultBackgroundColor = theme.editorColor(KSyntaxHighlighting::Theme::BackgroundColor);

    setBackgroundColor(QColor());
}


void WorksheetTextEditorItem::increaseFontSize()
{
    if (!m_view)
        return;

    const auto& sizes = QFontDatabase::pointSizes(m_currentFont.family());
    if (sizes.isEmpty())
    {
        setFontSize(m_currentFontPointSize + 1);
        return;
    }

    for (int i = 0; i < sizes.size(); ++i)
    {
        if (m_currentFontPointSize >= sizes.at(i) && (i + 1 < sizes.size()))
        {
            if (m_currentFontPointSize < sizes.at(i+1)) {
                setFontSize(sizes.at(i + 1));
                return;
            }
        }
    }
    setFontSize(m_currentFontPointSize + 1);
}

void WorksheetTextEditorItem::decreaseFontSize()
{
    if (!m_view)
        return;

    const auto& sizes = QFontDatabase::pointSizes(m_currentFont.family());
    if (sizes.isEmpty())
    {
        if (m_currentFontPointSize > 1)
            setFontSize(m_currentFontPointSize - 1);
        return;
    }

    for (int i = sizes.size() - 1; i >= 0; --i)
    {
        if (m_currentFontPointSize <= sizes.at(i) && (i - 1 >= 0))
        {
            if (m_currentFontPointSize > sizes.at(i-1))
            {
                setFontSize(sizes.at(i - 1));
                return;
            }
        }
    }

    if (m_currentFontPointSize > 1)
        setFontSize(m_currentFontPointSize - 1);
}

void WorksheetTextEditorItem::undo()
{
    triggerEditorAction(QStringLiteral("edit_undo"));
}

void WorksheetTextEditorItem::redo()
{
    triggerEditorAction(QStringLiteral("edit_redo"));
}

void WorksheetTextEditorItem::cut()
{
    triggerEditorAction(QStringLiteral("edit_cut"));
}

void WorksheetTextEditorItem::copy()
{
    triggerEditorAction(QStringLiteral("edit_copy"));
}

void WorksheetTextEditorItem::paste()
{
    triggerEditorAction(QStringLiteral("edit_paste"));
}

void WorksheetTextEditorItem::selectionChanged()
{
    Q_EMIT copyAvailable(isCopyAvailable());
    Q_EMIT cutAvailable(isCutAvailable());
}

void WorksheetTextEditorItem::testSize()
{
    if (worksheet()->isLoadingFromFile())
    {
        resetScrollPosition();
        return;
    }

    qreal currentContentWidth = m_view->contentsRect().width();
    if (currentContentWidth <= 0)
        return;

    QSizeF requiredSize = estimateContentSize(currentContentWidth);

    if (requiredSize.height() != m_size.height() || requiredSize.width() != m_size.width())
    {
        m_size = requiredSize;
        Q_EMIT sizeChanged();
    }

    resetScrollPosition();

    qreal newWidth = scenePos().x() + m_size.width() - 10;
    worksheet()->setRequestedWidth(this, newWidth);
}

void WorksheetTextEditorItem::clipboardChanged()
{
    Q_EMIT pasteAvailable(isPasteAvailable());
}

bool WorksheetTextEditorItem::eventFilter(QObject* object, QEvent* event)
{
    if (event->type() == QEvent::ShortcutOverride)
    {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (editingActionForKey(keyEvent))
        {
            event->accept();
            return true;
        }
    }

    if (event->type() == QEvent::KeyPress)
    {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (auto* action = editingActionForKey(keyEvent))
        {
            triggerEditorAction(action->objectName());
            keyEvent->accept();
            return true;
        }

        if (object == m_customCompleter)
        {
            if (m_customCompleter->isVisible())
            {
                QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
                int key = keyEvent->key();
                switch (key)
                {
                    case Qt::Key_Up:
                    case Qt::Key_Down:
                    {
                        int count = m_customCompleter->count();
                        if (count > 0)
                        {
                            int currentRow = m_customCompleter->currentRow();
                            currentRow += (keyEvent->key() == Qt::Key_Up) ? -1 : 1;
                            m_customCompleter->setCurrentRow((currentRow + count) % count);
                        }
                        return true;
                    }
                    case Qt::Key_Enter:
                    case Qt::Key_Return:
                        if (m_completionModel)
                            m_completionModel->abortCompletion();
                        if (keyEvent->modifiers() & Qt::ShiftModifier)
                        {
                            m_customCompleter->hide();
                            m_view->setFocus();
                            QApplication::sendEvent(m_view, event);
                            return true;
                        }
                        // Enter/Return accepts the selected completion
                        [[fallthrough]];
                    case Qt::Key_Tab:
                        onCompleterItemSelected();
                        return true;
                    case Qt::Key_Escape:
                        if (m_customCompleter && m_customCompleter->isVisible())
                            m_customCompleter->hide();
                        return true;
                    case Qt::Key_Backspace:
                    {
                        KTextEditor::Range selection = m_view->selectionRange();
                        if (selection.isValid())
                        {
                            m_document->removeText(selection);
                            m_view->removeSelection();
                        }
                        else
                        {
                            KTextEditor::Cursor cursor = m_view->cursorPosition();
                            if (cursor.column() > 0)
                            {
                                KTextEditor::Range range(cursor.line(), cursor.column() - 1, cursor.line(), cursor.column());
                                m_document->removeText(range);
                            }
                            else if (cursor.line() > 0)
                            {
                                int prevLineLength = m_document->lineLength(cursor.line() - 1);
                                KTextEditor::Range range(cursor.line() - 1, prevLineLength, cursor.line(), 0);
                                m_document->removeText(range);
                            }
                        }
                        if (m_customCompleter && m_customCompleter->isVisible())
                            m_customCompleter->hide();
                        return true;
                    }
                    case Qt::Key_Space:
                        if (m_customCompleter && m_customCompleter->isVisible())
                            m_customCompleter->hide();
                        // Continue with normal text insertion for the space.
                        [[fallthrough]];
                    default:
                    {
                        QString text = keyEvent->text();
                        if (!text.isEmpty())
                        {
                            m_document->insertText(m_view->cursorPosition(), text);
                            QChar c = text.at(0);
                            bool isIdentifierPart = c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('.');

                            if (!isIdentifierPart)
                            {
                                m_customCompleter->hide();
                                m_completionModel->abortCompletion();
                            }
                            else
                            {
                                KTextEditor::Range range = m_view->document()->wordRangeAt(m_view->cursorPosition());
                                m_completionModel->completionInvoked(m_view, range, KTextEditor::CodeCompletionModel::AutomaticInvocation);
                            }

                            return true;
                        }
                    }
                }
            }
        }

        else if (object == m_view)
        {
            QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);

            if (keyEvent->key() == Qt::Key_Enter || keyEvent->key() == Qt::Key_Return)
            {
                if (m_completionModel)
                    m_completionModel->abortCompletion();
            }

            bool completionActive = m_view->isCompletionActive();
            bool customCompleterVisible = m_customCompleter && m_customCompleter->isVisible();

            if (completionActive || customCompleterVisible)
            {
                if (completionActive)
                    m_view->abortCompletion();

                if (customCompleterVisible)
                {
                    if (m_customCompleter && m_customCompleter->isVisible())
                        m_customCompleter->hide();
                }
            }
            return false;
        }
    }
    else if (event->type() == QEvent::MouseButtonPress)
    {
        if (m_customCompleter && m_customCompleter->isVisible())
            m_customCompleter->hide();
    }

    return QGraphicsProxyWidget::eventFilter(object, event);
}

void WorksheetTextEditorItem::keyPressEvent(QKeyEvent* event)
{
    worksheet()->updateFocusedTextItem(this);
    const int key = event->key();
    const auto modifiers = event->modifiers();
    worksheet()->resetEntryCursor();

    if (!m_view)
    {
        QGraphicsProxyWidget::keyPressEvent(event);
        return;
    }

    if (!m_view->hasFocus())
        m_view->setFocus();

    if (!worksheet()->isReadOnly() && modifiers == Qt::ControlModifier
        && (key == Qt::Key_Up || key == Qt::Key_Down))
    {
        auto* entry = qobject_cast<WorksheetEntry*>(parentObject());
        if (entry)
        {
            if (key == Qt::Key_Up)
                entry->moveToPrevious();
            else
                entry->moveToNext();
        }

        event->accept();
        return;
    }

    if (auto* action = editingActionForKey(event))
    {
        triggerEditorAction(action->objectName());
        event->accept();
        return;
    }

    QString actionName;
    const KTextEditor::Cursor cursor = m_view->cursorPosition();
    const bool isSimpleNav = (modifiers == Qt::NoModifier) || ((modifiers & Qt::ShiftModifier) && !(modifiers & ~Qt::ShiftModifier));

    switch (key)
    {
        case Qt::Key_Up:
            if (isSimpleNav && modifiers == Qt::NoModifier && cursor.line() == 0)
            {
                Q_EMIT moveToPrevious(BottomRight, 0);
                event->accept();
                return;
            }
            if (modifiers & Qt::ControlModifier)
                actionName = QStringLiteral("scroll_line_up");
        else
            actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_line_up") : QStringLiteral("move_line_up");
        break;

        case Qt::Key_Down:
            if (isSimpleNav && modifiers == Qt::NoModifier && cursor.line() == m_document->lines() - 1)
            {
                Q_EMIT moveToNext(TopLeft, 0);
                event->accept();
                return;
            }
            if (modifiers & Qt::ControlModifier)
                actionName = QStringLiteral("scroll_line_down");
        else
            actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_line_down") : QStringLiteral("move_line_down");
        break;

        case Qt::Key_Left:
            if (isSimpleNav && modifiers == Qt::NoModifier && cursor.line() == 0 && cursor.column() == 0)
            {
                Q_EMIT moveToPrevious(BottomRight, 0);
                event->accept();
                return;
            }
            if (modifiers & Qt::ControlModifier)
                actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_word_left") : QStringLiteral("word_left");
        else
            actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_char_left") : QStringLiteral("move_cursor_left");
        break;

        case Qt::Key_Right:
            if (isSimpleNav && modifiers == Qt::NoModifier && cursor == m_document->documentEnd())
            {
                Q_EMIT moveToNext(TopLeft, 0);
                event->accept();
                return;
            }
            if (modifiers & Qt::ControlModifier)
                actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_word_right") : QStringLiteral("word_right");
        else
            actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_char_right") : QStringLiteral("move_cursor_right");
        break;


        case Qt::Key_Home:
            if (modifiers & Qt::ControlModifier)
                actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_top") : QStringLiteral("top");
        else
            actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_beginning_of_line") : QStringLiteral("beginning_of_line");
        break;

        case Qt::Key_End:
            if (modifiers & Qt::ControlModifier)
                actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_bottom") : QStringLiteral("bottom");
        else
            actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_end_of_line") : QStringLiteral("end_of_line");
        break;

        case Qt::Key_PageUp:
            actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_page_up") : QStringLiteral("scroll_page_up");
            break;

        case Qt::Key_PageDown:
            actionName = (modifiers & Qt::ShiftModifier) ? QStringLiteral("select_page_down") : QStringLiteral("scroll_page_down");
            break;

        case Qt::Key_Backspace:
            actionName = (modifiers & Qt::ControlModifier) ? QStringLiteral("delete_word_left") : QStringLiteral("backspace");
            break;

        case Qt::Key_Delete:
            actionName = (modifiers & Qt::ControlModifier) ? QStringLiteral("delete_word_right") : QStringLiteral("delete_next_character");
            break;
    }

    if (!actionName.isEmpty() && m_view->actionCollection())
    {
        if (QAction* action = m_view->actionCollection()->action(actionName))
        {
            action->trigger();
            event->accept();
            return;
        }
    }

    QGraphicsProxyWidget::keyPressEvent(event);
}

void WorksheetTextEditorItem::focusInEvent(QFocusEvent* event)
{
    worksheet()->resetEntryCursor();
    if (m_view)
        m_view->setFocus(event->reason());
    QGraphicsProxyWidget::focusInEvent(event);
    worksheet()->updateFocusedTextItem(this);
    Q_EMIT receivedFocus(this);

    if(m_document->isReadWrite() && !m_completionModel)
    {
        m_completionModel = new CantorCompletionModel(this);
        m_view->registerCompletionModel(m_completionModel);
        connect(m_completionModel, &CantorCompletionModel::modelIsReady, this, &WorksheetTextEditorItem::showCustomCompleter);

        auto* currentSession = session();
        auto* model = currentSession ? currentSession->variableModel() : nullptr;
        if (model) {
            connect(model, &Cantor::DefaultVariableModel::initialModelPopulated, this, [this]() {
                if (m_view && m_document)
                {
                    KTextEditor::Range range = m_document->wordRangeAt(m_view->cursorPosition());
                    m_completionModel->completionInvoked(m_view, range, KTextEditor::CodeCompletionModel::AutomaticInvocation);
                }
            });
        }
    }
}

void WorksheetTextEditorItem::focusOutEvent(QFocusEvent* event)
{
    QApplication::activePopupWidget() ;
    QGraphicsProxyWidget::focusOutEvent(event);
    Q_EMIT cursorPositionChanged(KTextEditor::Cursor::invalid());
}

void WorksheetTextEditorItem::mousePressEvent(QGraphicsSceneMouseEvent* event)
{
    worksheet()->updateFocusedTextItem(this);
    QGraphicsProxyWidget::mousePressEvent(event);
    KTextEditor::View* view = m_view;

    KTextEditor::Cursor cursor = view->cursorPosition();
    bool hadSelectionBefore = view->selectionRange().isValid();

    if(event->button() == Qt::MiddleButton && QApplication::clipboard()->supportsSelection() && !event->isAccepted())
        event->accept();
    if(m_dragEnabled && event->button() == Qt::LeftButton)
        event->accept();

    KTextEditor::Cursor cursorAfter = view->cursorPosition();
    bool hasSelectionAfter = view->selectionRange().isValid();

    if(cursor != cursorAfter)
        Q_EMIT cursorPositionChanged(cursorAfter);
    if(hadSelectionBefore != hasSelectionAfter)
        selectionChanged();
}

void WorksheetTextEditorItem::mouseReleaseEvent(QGraphicsSceneMouseEvent* event)
{
    KTextEditor::View* view = m_view;
    KTextEditor::Cursor oldCursor;
    if (view)
        oldCursor = view->cursorPosition();

    if (isEditable() && event->button() == Qt::MiddleButton && QApplication::clipboard()->supportsSelection())
    {
        QWidget* widget = this->widget();
        if (widget)
        {
            QPointF proxyLocalPos = this->mapFromScene(event->scenePos());
            QPoint widgetPoint = widget->mapToGlobal(proxyLocalPos.toPoint());

            QMouseEvent mouseEvent(QEvent::MouseButtonRelease, widgetPoint, Qt::MiddleButton,
                                   Qt::MiddleButton, Qt::NoModifier);
            QCoreApplication::sendEvent(widget, &mouseEvent);
        }

        const QString& text = QApplication::clipboard()->text(QClipboard::Selection);
        if (view)
        {
            KTextEditor::Cursor pos = view->cursorPosition();
            view->document()->replaceText(KTextEditor::Range(pos, pos), text);
        }

    }
    else
        QGraphicsProxyWidget::mouseReleaseEvent(event);

    if (view && oldCursor != view->cursorPosition())
        Q_EMIT cursorPositionChanged(view->cursorPosition());
}

void WorksheetTextEditorItem::contextMenuEvent(QGraphicsSceneContextMenuEvent* event)
{
    QMenu* menu = worksheet()->createContextMenu();
    populateMenu(menu, event->pos());

    menu->popup(event->screenPos());
}

void WorksheetTextEditorItem::dragMoveEvent(QGraphicsSceneDragDropEvent* event)
{
    if (isEditable() && event->mimeData()->hasFormat(QLatin1String("text/plain")))
    {
        QPoint localPos = mapFromScene(event->scenePos()).toPoint();

        const auto& cursor = m_view->coordinatesToCursor(localPos);
        if(cursor.isValid())
        {
            m_view->setCursorPosition(cursor);
            Q_EMIT cursorPositionChanged(cursor);
        }
    }
}

void WorksheetTextEditorItem::dropEvent(QGraphicsSceneDragDropEvent* event)
{
    if (isEditable())
    {
        const auto& cursor = m_view->cursorPosition();
        if (event->mimeData()->hasText())
        {
            QString text = event->mimeData()->text();
            m_document->insertText(cursor, text);
        }
        event->accept();
    }
}


void WorksheetTextEditorItem::showCustomCompleter(const QList<CantorCompletionModel::CompletionItem>& matches)
{
    if (matches.isEmpty())
    {
        if (m_customCompleter && m_customCompleter->isVisible())
            m_customCompleter->hide();
        return;
    }

    if (!m_customCompleter)
    {
        m_customCompleter = new QListWidget();
        m_customCompleter->setWindowFlags(Qt::Popup);
        m_customCompleter->setFocusPolicy(Qt::NoFocus);
        m_customCompleter->installEventFilter(this);

        connect(m_customCompleter, &QListWidget::itemActivated, this, &WorksheetTextEditorItem::onCompleterItemSelected);
    }

    m_customCompleter->clear();
    for (const auto& item : matches)
    {
        m_customCompleter->addItem(item.name);
    }
    m_customCompleter->setCurrentRow(0);

    QRectF localCursorRect = cursorRect();
    QPointF scenePos = mapToScene(localCursorRect.bottomLeft());
    QPoint globalPos = worksheetView()->viewport()->mapToGlobal(worksheetView()->mapFromScene(scenePos));

    m_customCompleter->move(globalPos);
    m_customCompleter->show();
}

void WorksheetTextEditorItem::onCompleterItemSelected()
{
    if (m_completionModel)
        m_completionModel->abortCompletion();

    if (!m_customCompleter || !m_customCompleter->currentItem() || !m_completionModel)
        return;

    int currentIndex = m_customCompleter->currentRow();

    m_completionModel->executeCompletionItem(m_view, currentIndex);

    if (m_customCompleter && m_customCompleter->isVisible())
        m_customCompleter->hide();
    m_view->setFocus();
}

void WorksheetTextEditorItem::hideCompleterAndResetFocus()
{
    if (m_customCompleter && m_customCompleter->isVisible())
        m_customCompleter->hide();
    if (m_view)
        m_view->setFocus();
}

bool WorksheetTextEditorItem::sceneEvent(QEvent* event)
{

    if(event->type() == QEvent::ShortcutOverride)
    {
        QKeyEvent* kev = static_cast<QKeyEvent*>(event);
        if (kev->matches(QKeySequence::Find) || kev->matches(QKeySequence::Replace))
        {
            kev->accept();
            return true;
        }
        if (editingActionForKey(kev))
        {
            kev->accept();
            return true;
        }
        QKeySequence sqe(kev->key() | kev->modifiers());
        if(worksheet()->isShortcut(sqe))
        {
            kev->ignore();
            return false;
        }
    }
    return QGraphicsProxyWidget::sceneEvent(event);
}

void WorksheetTextEditorItem::wheelEvent(QGraphicsSceneWheelEvent* event)
{
    event->ignore();
}

void WorksheetTextEditorItem::paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget)
{
    constexpr qreal cornerRadius = 6.0;
    QRectF rect = boundingRect();

    QPainterPath path;
    path.addRoundedRect(rect, cornerRadius, cornerRadius);

    painter->save();

    painter->setRenderHint(QPainter::Antialiasing, true);

    if (worksheet())
    {
        const auto& theme = worksheet()->theme();
        QColor bgColor = theme.editorColor(KSyntaxHighlighting::Theme::EditorColorRole::BackgroundColor);

        if (bgColor.isValid())
        {
            painter->setPen(Qt::NoPen);
            painter->setBrush(bgColor);
            painter->drawPath(path);
        }
    }

    painter->setClipPath(path);

    QGraphicsProxyWidget::paint(painter, option, widget);

    painter->restore();

    if (m_view && m_view->hasFocus())
    {
        const auto& theme = worksheet()->theme();

        QColor focusColor = theme.editorColor(KSyntaxHighlighting::Theme::MarkBookmark);

        if (!focusColor.isValid())
            focusColor = theme.editorColor(KSyntaxHighlighting::Theme::TextSelection);
        if (!focusColor.isValid())
            focusColor = themeDefaultTextColor();

        QPen pen(focusColor, 0);
        pen.setStyle(Qt::CustomDashLine);
        pen.setDashPattern({2, 4});
        pen.setCapStyle(Qt::FlatCap);
        painter->save();
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->setRenderHint(QPainter::Antialiasing, true);

        painter->drawRoundedRect(rect, cornerRadius, cornerRadius);
        painter->restore();
    }
}

QPainterPath WorksheetTextEditorItem::shape() const
{
    QPainterPath path;
    path.addRoundedRect(boundingRect(), 6.0, 6.0);
    return path;
}

QPointF WorksheetTextEditorItem::localCursorPosition() const
{
    KTextEditor::Cursor Cursor = m_view->cursorPosition();
    QPoint viewLocalPos = m_view->cursorToCoordinate(Cursor);

    QPointF proxyPos = this->subWidgetRect(m_view).topLeft() + viewLocalPos;

    return proxyPos;
}

Cantor::Session* WorksheetTextEditorItem::session()
{
    return worksheet()->session();
}

QAction* WorksheetTextEditorItem::editingActionForKey(QKeyEvent* event) const
{
    const QKeySequence sequence(event->keyCombination());
    const auto* collection = m_view->actionCollection();
    for (const auto* name : {"edit_copy", "edit_cut", "edit_paste", "edit_select_all", "edit_undo", "edit_redo"})
    {
        auto* action = collection->action(QLatin1String(name));
        if (action && action->shortcuts().contains(sequence))
            return action;
    }
    return nullptr;
}

void WorksheetTextEditorItem::triggerEditorAction(const QString& name)
{
    if (m_completionModel)
        m_completionModel->abortCompletion();
    if (m_customCompleter && m_customCompleter->isVisible())
        hideCompleterAndResetFocus();
    if (auto* action = m_view->actionCollection()->action(name))
        action->trigger();
}

void WorksheetTextEditorItem::resetScrollPosition()
{
    if (m_view && m_view->verticalScrollBar())
        m_view->verticalScrollBar()->setValue(0);
}

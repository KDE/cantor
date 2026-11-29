/*
    SPDX-License-Identifier: GPL-2.0-or-later
    SPDX-FileCopyrightText: 2009 Alexander Rieder <alexanderrieder@gmail.com>
    SPDX-FileCopyrightText: 2012 Martin Kuettler <martin.kuettler@gmail.com>
*/

#include "latexentry.h"

#include "worksheet.h"
#include "lib/renderer.h"
#include "lib/jupyterutils.h"
#include "lib/latexrenderer.h"
#include "config-cantor.h"

#include <QTextCursor>
#include <QStandardPaths>
#include <QDir>
#include <QDebug>
#include <QBuffer>
#include <QUuid>
#include <QJsonValue>
#include <QJsonObject>
#include <QJsonArray>
#include <QTemporaryDir>

#include <KZip>
#include <KLocalizedString>

LatexEntry::LatexEntry(Worksheet* worksheet) : WorksheetEntry(worksheet), m_textItem(new WorksheetTextItem(this, Qt::TextEditorInteraction))
{
    m_textItem->installEventFilter(this);

    connect(m_textItem, &WorksheetTextItem::moveToPrevious, this, &LatexEntry::moveToPreviousEntry);
    connect(m_textItem, &WorksheetTextItem::moveToNext, this, &LatexEntry::moveToNextEntry);
    connect(m_textItem, SIGNAL(execute()), this, SLOT(evaluate()));
}

void LatexEntry::populateMenu(QMenu* menu, QPointF pos)
{
    bool imageSelected = false;
    QTextCursor cursor = m_textItem->textCursor();
    const QChar repl = QChar::ObjectReplacementCharacter;
    if (cursor.hasSelection()) {
        QString selection = m_textItem->textCursor().selectedText();
        imageSelected = selection.contains(repl);
    } else {
        // we need to try both the current cursor and the one after the that
        cursor = m_textItem->cursorForPosition(pos);
        for (int i = 2; i; --i) {
            int p = cursor.position();
            if (m_textItem->document()->characterAt(p-1) == repl &&
                cursor.charFormat().hasProperty(Cantor::Renderer::CantorFormula)) {
                m_textItem->setTextCursor(cursor);
                imageSelected = true;
                break;
            }
            cursor.movePosition(QTextCursor::NextCharacter);
        }
    }
    if (imageSelected) {
        menu->addAction(i18n("Show LaTeX code"), this, SLOT(resolveImagesAtCursor()));
        menu->addSeparator();
    }
    WorksheetEntry::populateMenu(menu, pos);
}

int LatexEntry::type() const
{
    return Type;
}

bool LatexEntry::isEmpty()
{
    return m_textItem->document()->isEmpty();
}

bool LatexEntry::acceptRichText()
{
    return false;
}

bool LatexEntry::focusEntry(int pos, qreal xCoord)
{
    if (aboutToBeRemoved())
        return false;
    m_textItem->setFocusAt(pos, xCoord);
    return true;
}

void LatexEntry::setContent(const QString& content)
{
    m_latex = content;
    m_textItem->setPlainText(m_latex);
    m_textItem->allowEditing();
}

WorksheetEntry::Capabilities LatexEntry::capabilities() const
{
    return CellMerging | CellSplitting;
}

bool LatexEntry::canSplitCell() const
{
    return m_textItem->isEditable();
}

bool LatexEntry::canMergeCellWith(const WorksheetEntry* other) const
{
    return qobject_cast<const LatexEntry*>(other) != nullptr;
}

bool LatexEntry::mergeCellContent(WorksheetEntry* other)
{
    auto* latexEntry = qobject_cast<LatexEntry*>(other);
    if (!latexEntry)
        return false;

    setContent(latexCode() + QLatin1Char('\n') + latexEntry->latexCode());
    return true;
}

bool LatexEntry::splitCellContent(WorksheetEntry* newEntry)
{
    auto* latexEntry = qobject_cast<LatexEntry*>(newEntry);
    if (!latexEntry || !canSplitCell())
        return false;

    const QString content = latexCode();
    const int position = m_textItem->textCursor().position();
    const auto splitPositions = cellSplitPositions(content, position);
    if (splitPositions.first < 0)
        return false;

    setContent(content.left(splitPositions.first));
    latexEntry->setContent(content.mid(splitPositions.second));
    latexEntry->setJupyterMetadata(jupyterMetadata());
    return true;
}

void LatexEntry::setContent(const QDomElement& content)
{
    const QDomElement codeElement = content.firstChildElement(QLatin1String("Code"));
    setContent(codeElement.isNull() ? content.text() : codeElement.text());
    m_textItem->document()->clearUndoRedoStacks();
}

void LatexEntry::setContent(const QDomElement& content, const KZip& file)
{
    setContent(content);

    m_textItem->document()->clear();
    QTextCursor cursor = m_textItem->textCursor();
    cursor.movePosition(QTextCursor::Start);

    QString imagePath;
    QString fileName;
    bool useLatexCode = true;

    if(content.hasAttribute(QLatin1String("filename")))
    {
        fileName = content.attribute(QLatin1String("filename"));
        const KArchiveEntry* imageEntry = file.directory()->entry(fileName);
        if (imageEntry && imageEntry->isFile() && fileName.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive))
        {
            const KArchiveFile* imageFile=static_cast<const KArchiveFile*>(imageEntry);
            const QString tempRoot = QStandardPaths::writableLocation(QStandardPaths::TempLocation);

            QTemporaryDir tempDir(QDir(tempRoot).filePath(QStringLiteral("cantor-latex-XXXXXX")));
            if (tempDir.isValid() && imageFile->copyTo(tempDir.path()))
            {
                imagePath = QDir(tempDir.path()).filePath(imageFile->name());
                tempDir.setAutoRemove(false);
            }
        }
    }

    if (content.hasAttribute(QLatin1String("image")) || !content.firstChildElement(QLatin1String("RenderedImage")).isNull())
    {
        const QDomElement imageElement = content.firstChildElement(QLatin1String("RenderedImage"));
        const QString imageData = imageElement.isNull() ? content.attribute(QLatin1String("image")) : imageElement.text();
        const QByteArray ba = QByteArray::fromBase64(imageData.toLatin1());
        QImage image;
        if (image.loadFromData(ba))
        {
            // Create unique internal url for this loaded image
            QUrl internal;
            internal.setScheme(QLatin1String("internal"));
            internal.setPath(QUuid::createUuid().toString());

            m_textItem->document()->addResource(QTextDocument::ImageResource, internal, QVariant(image));

            m_renderedFormat.setName(internal.url());
            m_renderedFormat.setWidth(imageElement.attribute(QLatin1String("width"), QString::number(image.width())).toDouble());
            m_renderedFormat.setHeight(imageElement.attribute(QLatin1String("height"), QString::number(image.height())).toDouble());

            m_renderedFormat.setProperty(Cantor::Renderer::CantorFormula, Cantor::Renderer::LatexFormula);
            if (!imagePath.isEmpty())
                m_renderedFormat.setProperty(Cantor::Renderer::ImagePath, imagePath);
            m_renderedFormat.setProperty(Cantor::Renderer::Code, m_latex);

            cursor.insertText(QString(QChar::ObjectReplacementCharacter), m_renderedFormat);
            useLatexCode = false;
            m_textItem->denyEditing();
        }
    }

    if (useLatexCode && !imagePath.isEmpty() && fileName.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive))
    {
        QString uuid = Cantor::LatexRenderer::genUuid();
        m_renderedFormat = worksheet()->renderer()->render(m_textItem->document(), QUrl::fromLocalFile(imagePath), uuid);

        if (!m_renderedFormat.name().isEmpty())
        {
            m_renderedFormat.setProperty(Cantor::Renderer::CantorFormula, Cantor::Renderer::LatexFormula);
            m_renderedFormat.setProperty(Cantor::Renderer::ImagePath, imagePath);
            m_renderedFormat.setProperty(Cantor::Renderer::Code, m_latex);

            cursor.insertText(QString(QChar::ObjectReplacementCharacter), m_renderedFormat);
            useLatexCode = false;
            m_textItem->denyEditing();
        }
    }

    if (useLatexCode)
        setContent(content);
}

void LatexEntry::setContentFromJupyter(const QJsonObject& cell)
{
    if (!Cantor::JupyterUtils::isCodeCell(cell))
        return;

    m_textItem->document()->clear();
    QTextCursor cursor = m_textItem->textCursor();
    cursor.movePosition(QTextCursor::Start);

    bool useLatexCode = true;

    QString source = Cantor::JupyterUtils::getSource(cell);
    m_latex = source.remove(QLatin1String("%%latex\n"));

    QJsonArray outputs = cell.value(Cantor::JupyterUtils::outputsKey).toArray();
    if (outputs.size() == 1 && Cantor::JupyterUtils::isJupyterDisplayOutput(outputs[0]))
    {
        const QJsonObject data = outputs[0].toObject().value(Cantor::JupyterUtils::dataKey).toObject();
        const QImage& image = Cantor::JupyterUtils::loadImage(data, Cantor::JupyterUtils::pngMime);
        if (!image.isNull())
        {
            QUrl internal;
            internal.setScheme(QLatin1String("internal"));
            internal.setPath(QUuid::createUuid().toString());

            m_textItem->document()->addResource(QTextDocument::ImageResource, internal, QVariant(image));

            m_renderedFormat.setName(internal.url());
            m_renderedFormat.setWidth(image.width());
            m_renderedFormat.setHeight(image.height());

            m_renderedFormat.setProperty(Cantor::Renderer::CantorFormula, Cantor::Renderer::LatexFormula);
            m_renderedFormat.setProperty(Cantor::Renderer::Code, m_latex);

            cursor.insertText(QString(QChar::ObjectReplacementCharacter), m_renderedFormat);
            useLatexCode = false;
            m_textItem->denyEditing();
        }
    }

    if (useLatexCode)
    {
        cursor.insertText(m_latex);
        m_latex.clear(); // We don't render image, so clear latex code cache
    }
}

QJsonValue LatexEntry::toJupyterJson()
{
    QJsonObject entry;
    entry.insert(Cantor::JupyterUtils::cellTypeKey, QLatin1String("code"));
    entry.insert(Cantor::JupyterUtils::executionCountKey, QJsonValue());

    QJsonObject metadata, cantorMetadata;
    cantorMetadata.insert(QLatin1String("latex_entry"), true);
    metadata.insert(Cantor::JupyterUtils::cantorMetadataKey, cantorMetadata);
    entry.insert(Cantor::JupyterUtils::metadataKey, metadata);

    QJsonArray outputs;

    QTextCursor cursor = m_textItem->document()->find(QString(QChar::ObjectReplacementCharacter));
    if (!cursor.isNull())
    {
        QTextImageFormat format=cursor.charFormat().toImageFormat();
        QString fileName = format.property(Cantor::Renderer::ImagePath).toString();
        bool isImageFileExists = QFile::exists(fileName);

        if (!isImageFileExists && renderLatexCode())
        {
            cursor = m_textItem->document()->find(QString(QChar::ObjectReplacementCharacter));
            format=cursor.charFormat().toImageFormat();
            fileName = format.property(Cantor::Renderer::ImagePath).toString();
            isImageFileExists = QFile::exists(fileName);
        }

        if (isImageFileExists)
        {
            QFile pdfFile(fileName);
            if (pdfFile.open(QIODevice::ReadOnly))
            {
                QByteArray ba = pdfFile.readAll();

                // Add image result with latex rendered PDF to this Jupyter code cell
                QJsonObject imageResult;
                imageResult.insert(Cantor::JupyterUtils::outputTypeKey, QLatin1String("display_data"));

                QJsonObject data;
                data.insert(QLatin1String("application/pdf"), Cantor::JupyterUtils::toJupyterMultiline(QString::fromLatin1(ba.toBase64())));
                imageResult.insert(QLatin1String("data"), data);
                imageResult.insert(Cantor::JupyterUtils::metadataKey, QJsonObject());

                outputs.append(imageResult);
            }
        }
    }
    entry.insert(Cantor::JupyterUtils::outputsKey, outputs);

    const QString& latex = latexCode();
    Cantor::JupyterUtils::setSource(entry, QLatin1String("%%latex\n") + latex);

    return entry;
}

QDomElement LatexEntry::toXml(QDomDocument& doc)
{
    QDomElement element = doc.createElement(QLatin1String("Latex"));
    QDomElement codeElement = doc.createElement(QLatin1String("Code"));
    codeElement.appendChild(doc.createTextNode(latexCode()));
    element.appendChild(codeElement);
    return element;
}

QDomElement LatexEntry::toXml(QDomDocument& doc, KZip& archive)
{
    QDomElement el = toXml(doc);

    QTextCursor cursor = m_textItem->document()->find(QString(QChar::ObjectReplacementCharacter));
    if (!cursor.isNull())
    {
        QTextImageFormat format=cursor.charFormat().toImageFormat();
        QString fileName = format.property(Cantor::Renderer::ImagePath).toString();
        if (QFile::exists(fileName))
        {
            const QUrl& url=QUrl::fromLocalFile(fileName);
            if (archive.addLocalFile(url.toLocalFile(), url.fileName()))
                el.setAttribute(QLatin1String("filename"), url.fileName());
        }

        const QImage image = m_textItem->document()->resource(QTextDocument::ImageResource, QUrl(format.name())).value<QImage>();
        if (!image.isNull())
        {
            QByteArray data;
            QBuffer buffer(&data);
            buffer.open(QIODevice::WriteOnly);
            image.save(&buffer, "PNG");

            QDomElement imageElement = doc.createElement(QLatin1String("RenderedImage"));
            imageElement.setAttribute(QLatin1String("width"), format.width());
            imageElement.setAttribute(QLatin1String("height"), format.height());
            imageElement.appendChild(doc.createTextNode(QString::fromLatin1(data.toBase64())));
            el.appendChild(imageElement);
        }
    }

    return el;
}

QString LatexEntry::toPlain(const QString& commandSep, const QString& commentStartingSeq, const QString& commentEndingSeq)
{
    Q_UNUSED(commandSep);

    if (commentStartingSeq.isEmpty())
        return QString();

    QString text = latexCode();
    if (!commentEndingSeq.isEmpty())
        return commentStartingSeq + text + commentEndingSeq + QLatin1String("\n");
    return commentStartingSeq + text.replace(QLatin1String("\n"), QLatin1String("\n") + commentStartingSeq) + QLatin1String("\n");
}

bool LatexEntry::evaluate(EvaluationOption evalOp)
{
    bool success = false;

    if (isOneImageOnly())
    {
        success = true;
    }
    else
    {
        if (m_latex == latexCode())
        {
            bool renderWasSuccessful = !m_renderedFormat.name().isEmpty();
            if (renderWasSuccessful)
            {
                QTextCursor cursor = m_textItem->textCursor();
                cursor.movePosition(QTextCursor::Start);
                cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
                cursor.insertText(QString(QChar::ObjectReplacementCharacter), m_renderedFormat);
                m_textItem->denyEditing();
            }
            else
            {
                success = renderLatexCode();
            }
        }
        else
        {
            m_latex = latexCode();
            success = renderLatexCode();
        }
    }

    qDebug()<<"rendering successful? "<<success;

    evaluateNext(evalOp);
    return success;
}

void LatexEntry::updateEntry()
{
    QTextCursor cursor = m_textItem->document()->find(QString(QChar::ObjectReplacementCharacter));
    while (!cursor.isNull())
    {
        qDebug() << "Found a formula, re-rendering using PDF renderer...";
        const QTextImageFormat format = cursor.charFormat().toImageFormat();
        const QString imagePath = format.property(Cantor::Renderer::ImagePath).toString();
        if (!imagePath.isEmpty() && QFile::exists(imagePath))
        {
            QSizeF size;
            const QImage image = worksheet()->renderer()->renderToImage(QUrl::fromLocalFile(imagePath), &size);
            if (!image.isNull())
                m_textItem->document()->addResource(QTextDocument::ImageResource, QUrl(format.name()), image);
            qDebug()<<"rendering successful? "<< !image.isNull();
        }

        cursor.movePosition(QTextCursor::NextCharacter);

        cursor = m_textItem->document()->find(QString(QChar::ObjectReplacementCharacter), cursor);
    }
}

bool LatexEntry::eventFilter(QObject* object, QEvent* event)
{
    if(object == m_textItem)
    {
        if (event->type() == QEvent::GraphicsSceneMouseDoubleClick)
        {
            // One image if we have rendered entry
            if (isOneImageOnly())
            {
                QTextCursor cursor = m_textItem->textCursor();
                if (!cursor.hasSelection())
                    cursor.movePosition(QTextCursor::PreviousCharacter, QTextCursor::KeepAnchor);

                cursor.insertText(m_textItem->resolveImages(cursor));
                m_textItem->allowEditing();
                return true;
            }
        }
        else if (event->type() == QEvent::KeyPress)
        {
            auto* key_event = static_cast<QKeyEvent*>(event);
            if (key_event->matches(QKeySequence::Cancel))
            {
                QTextCursor cursor = m_textItem->textCursor();
                cursor.movePosition(QTextCursor::Start);
                cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
                cursor.insertText(QString(QChar::ObjectReplacementCharacter), m_renderedFormat);
                m_textItem->denyEditing();
                return true;
            }
        }
    }
    return false;
}

QString LatexEntry::latexCode()
{
    QTextCursor cursor = m_textItem->textCursor();
    cursor.movePosition(QTextCursor::Start);
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);

    QString code = m_textItem->resolveImages(cursor);
    code.replace(QChar::ParagraphSeparator, QLatin1Char('\n')); //Replace the U+2029 paragraph break by a Normal Newline
    code.replace(QChar::LineSeparator, QLatin1Char('\n')); //Replace the line break by a Normal Newline
    return code;
}

bool LatexEntry::isOneImageOnly()
{
    QTextCursor cursor = m_textItem->textCursor();
    cursor.movePosition(QTextCursor::Start);
    cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);

    return (cursor.selectionEnd() == 1 && cursor.selectedText() == QString(QChar::ObjectReplacementCharacter));
}

int LatexEntry::searchText(const QString& text, const QString& pattern,
                          QTextDocument::FindFlags qt_flags)
{
    Qt::CaseSensitivity caseSensitivity;
    if (qt_flags & QTextDocument::FindCaseSensitively)
        caseSensitivity = Qt::CaseSensitive;
    else
        caseSensitivity = Qt::CaseInsensitive;

    int position;
    if (qt_flags & QTextDocument::FindBackward)
        position = text.lastIndexOf(pattern, -1, caseSensitivity);
    else
        position = text.indexOf(pattern, 0, caseSensitivity);

    return position;
}

QGraphicsObject* LatexEntry::mainTextItem() const
{
    return m_textItem;
}

bool LatexEntry::replace(const QString& replacement)
{
    QTextCursor cursor = m_textItem->textCursor();

    if (cursor.hasSelection()) {
        cursor.insertText(replacement);
        return true;
    }

    return false;
}

WorksheetCursor LatexEntry::search(const QString& pattern, unsigned flags,
                                   QTextDocument::FindFlags qt_flags,
                                   const WorksheetCursor& pos)
{
    if (!(flags & WorksheetEntry::SearchLaTeX) ||
        (pos.isValid() && pos.entry() != this))
        return WorksheetCursor();

    QTextCursor textCursor = m_textItem->search(pattern, qt_flags, pos);

    if (textCursor.isNull())
        return WorksheetCursor();
    else
        return WorksheetCursor(this, m_textItem, textCursor);
}

void LatexEntry::layOutForWidth(qreal entry_zone_x, qreal w, bool force)
{
    if (size().width() == w && m_textItem->pos().x() == entry_zone_x && !force)
        return;

    const qreal margin = worksheet()->isPrinting() ? 0 : RightMargin;

    m_textItem->setItemGeometry(entry_zone_x, 0, w - margin - entry_zone_x);
    setSize(QSizeF(m_textItem->width() + margin + entry_zone_x, m_textItem->height() + VerticalMargin));
}

bool LatexEntry::wantToEvaluate()
{
    return Cantor::LatexRenderer::isLatexAvailable() && !isOneImageOnly();
}

bool LatexEntry::renderLatexCode()
{
    if (!Cantor::LatexRenderer::isLatexAvailable())
        return false;

    bool success = false;
    const QString source = latexCode();
    QString latex = source;

    // For LaTeXEntry, always use display mode: strip delimiters and use FullEquation
    // This ensures consistent rendering for both $ and $ inputs
    latex = latex.trimmed();
    latex.remove(QLatin1String("$"));
    latex = latex.trimmed();

    m_renderedFormat = QTextImageFormat(); // clear rendered image
    Cantor::LatexRenderer* renderer = new Cantor::LatexRenderer(this);
    renderer->setLatexCode(latex);
    QColor bgColor = worksheet()->themeColor(KSyntaxHighlighting::Theme::TemplateBackground);
    QColor textColor = QColor(worksheet()->theme().textColor(KSyntaxHighlighting::Theme::Normal));
    renderer->setBackgroundColor(bgColor);
    renderer->setTextColor(textColor);
    renderer->setEquationOnly(true);
    renderer->setEquationType(Cantor::LatexRenderer::FullEquation);
    renderer->setMethod(Cantor::LatexRenderer::LatexMethod);
    renderer->renderBlocking();

    if (renderer->renderingSuccessful())
    {
        Cantor::Renderer* pdfRend = worksheet()->renderer();
        m_renderedFormat = pdfRend->render(m_textItem->document(), renderer);
        success = !m_renderedFormat.name().isEmpty();
        if (success)
            m_renderedFormat.setProperty(Cantor::Renderer::Code, source);
    }
    else
        qWarning() << "Fail to render LatexEntry with error " << renderer->errorMessage();

    if(success)
    {
        QTextCursor cursor = m_textItem->textCursor();
        cursor.movePosition(QTextCursor::Start);
        cursor.movePosition(QTextCursor::End, QTextCursor::KeepAnchor);
        cursor.insertText(QString(QChar::ObjectReplacementCharacter), m_renderedFormat);
        m_textItem->denyEditing();
    }

    delete renderer;
    return success;
}

bool LatexEntry::isConvertableToLatexEntry(const QJsonObject& cell)
{
    if (!Cantor::JupyterUtils::isCodeCell(cell))
        return false;

    const QString& source = Cantor::JupyterUtils::getSource(cell);

    return source.startsWith(QLatin1String("%%latex\n"));
}

void LatexEntry::resolveImagesAtCursor()
{
    QTextCursor cursor = m_textItem->textCursor();
    if (!cursor.hasSelection())
        cursor.movePosition(QTextCursor::PreviousCharacter, QTextCursor::KeepAnchor);
    cursor.insertText(m_textItem->resolveImages(cursor));
}

QString LatexEntry::plain() const
{
    return m_textItem->toPlainText();
}

void LatexEntry::updateAfterSettingsChanges()
{
    WorksheetEntry::updateAfterSettingsChanges();
    m_textItem->updateThemeColors();
    if (!m_renderedFormat.name().isEmpty())
    {
        renderLatexCode();
    }
}

/*
    SPDX-License-Identifier: GPL-2.0-or-later
    SPDX-FileCopyrightText: 2020 Shubham <aryan100jangid@gmail.com>
    SPDX-FileCopyrightText: 2020-2026 Alexander Semke <alexander.semke@web.de>
*/

#include "cantor_macros.h"
#include "documentationpanelwidget.h"


#include <QApplication>
#include <QCompleter>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHelpContentWidget>
#include <QHelpEngine>
#include <QHelpIndexWidget>
#include <QHelpLink>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QModelIndex>
#include <QPushButton>
#include <QShortcut>
#include <QStackedWidget>
#include <QToolButton>
#include <QWebEngineProfile>
#include <QWebEngineUrlScheme>
#include <QWebEngineView>

#include <KLocalizedString>
#include <KMessageBox>
#include <KConfigGroup>
#include <KSharedConfig>

DocumentationPanelWidget::DocumentationPanelWidget(QWidget* parent) : QWidget(parent)
{
    m_webEngineView = new QWebEngineView(this);
    m_webEngineView->page()->action(QWebEnginePage::ViewSource)->setVisible(false);
    m_webEngineView->page()->action(QWebEnginePage::OpenLinkInNewTab)->setVisible(false);
    m_webEngineView->page()->action(QWebEnginePage::OpenLinkInNewWindow)->setVisible(false);
    m_webEngineView->page()->action(QWebEnginePage::DownloadLinkToDisk)->setVisible(false);
    m_webEngineView->page()->action(QWebEnginePage::Reload)->setVisible(false);

    /////////////////////////
    // Top toolbar layout //
    ///////////////////////
    auto* home = new QPushButton(this);
    home->setIcon(QIcon::fromTheme(QLatin1String("go-home")));
    home->setToolTip(i18nc("@button go to contents page", "Go to the contents"));
    home->setEnabled(false);

    m_documentationSelector = new QComboBox(this);

    // real time searcher
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(i18nc("@info:placeholder", "Search through keywords..."));
    m_search->setClearButtonEnabled(true);

    // Add a seperator
    auto* seperator = new QFrame(this);
    seperator->setFrameShape(QFrame::VLine);
    seperator->setFrameShadow(QFrame::Sunken);

    auto* findPage = new QPushButton(this);
    findPage->setEnabled(false);
    findPage->setIcon(QIcon::fromTheme(QLatin1String("edit-find")));
    findPage->setToolTip(i18nc("@info:tooltip", "Find in text of current documentation page"));
    findPage->setShortcut(QKeySequence(/*Qt::CTRL + */Qt::Key_F3));

    auto* resetZoom = new QPushButton(this);
    resetZoom->setEnabled(false);
    resetZoom->setIcon(QIcon::fromTheme(QLatin1String("zoom-fit-best")));
    resetZoom->setToolTip(i18nc("@info:tooltip", "Reset zoom level to 100%"));

    auto* layout = new QHBoxLayout(this);
    layout->addWidget(home);
    layout->addWidget(m_documentationSelector);
    layout->addWidget(m_search);
    layout->addWidget(seperator);
    layout->addWidget(findPage);
    layout->addWidget(resetZoom);

    m_toolBarContainer = new QWidget(this);
    m_toolBarContainer->setLayout(layout);

    // Add zoom in, zoom out behaviour on SHIFT++ and SHIFT--
    auto zoomIn = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Plus), this);
    zoomIn->setContext(Qt::WidgetWithChildrenShortcut);

    connect(zoomIn, &QShortcut::activated, this, [=]{
        m_webEngineView->setZoomFactor(m_webEngineView->zoomFactor() + 0.1);
        Q_EMIT zoomFactorChanged();
    });

    auto zoomOut = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Minus), this);
    zoomOut->setContext(Qt::WidgetWithChildrenShortcut);

    connect(zoomOut, &QShortcut::activated, this, [=]{
        m_webEngineView->setZoomFactor(m_webEngineView->zoomFactor() - 0.1);
        Q_EMIT zoomFactorChanged();
    });

    connect(this, &DocumentationPanelWidget::zoomFactorChanged, [=]{
        if(m_webEngineView->zoomFactor() != 1.0)
            resetZoom->setEnabled(true);
        else
            resetZoom->setEnabled(false);
    });

    //stack widget containing the web view and the content widget (will be added later in updateBacked())
    m_stackedWidget = new QStackedWidget(this);
    m_stackedWidget->addWidget(m_webEngineView);

    //placeholder widget with "Download Documentation" button shown when no docs are available
    auto* placeholderWidget = new QWidget(this);
    auto* placeholderLayout = new QVBoxLayout(placeholderWidget);
    placeholderLayout->addStretch();

    //large icon
    auto* iconLabel = new QLabel(placeholderWidget);
    iconLabel->setPixmap(QIcon::fromTheme(QLatin1String("help-contents")).pixmap(64, 64));
    iconLabel->setAlignment(Qt::AlignCenter);
    placeholderLayout->addWidget(iconLabel);

    //info text
    auto* infoLabel = new QLabel(i18n("No documentation available for this backend."), placeholderWidget);
    infoLabel->setAlignment(Qt::AlignCenter);
    placeholderLayout->addWidget(infoLabel);

    placeholderLayout->addSpacing(10);

    //configure button
    auto* bConfigureDoc = new QPushButton(i18n("Configure Documentation..."), placeholderWidget);
    bConfigureDoc->setIcon(QIcon::fromTheme(QLatin1String("configure")));
    bConfigureDoc->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    placeholderLayout->addWidget(bConfigureDoc, 0, Qt::AlignCenter);

    placeholderLayout->addStretch();
    m_stackedWidget->addWidget(placeholderWidget);
    connect(bConfigureDoc, &QPushButton::clicked, this, [this]{ Q_EMIT requestOpenSettings(m_backend); });

    /////////////////////////////////
    // Find in Page widget layout //
    ///////////////////////////////

    // Add the Find in Page widget at the bottom, add all the widgets into a layout so that we can hide it
    auto* hideButton = new QToolButton(this);
    hideButton->setIcon(QIcon::fromTheme(QLatin1String("dialog-close")));
    hideButton->setToolTip(i18nc("@info:tooltip", "Close"));

    QLabel* label = new QLabel(this);
    label->setText(i18n("Find:"));

    m_findText = new QLineEdit(this);
    m_findText->setClearButtonEnabled(true);

    auto* next = new QToolButton(this);
    next->setIcon(QIcon::fromTheme(QLatin1String("go-down-search")));
    next->setToolTip(i18nc("@info:tooltip", "Jump to next match"));

    auto* previous = new QToolButton(this);
    previous->setIcon(QIcon::fromTheme(QLatin1String("go-up-search")));
    previous->setToolTip(i18nc("@info:tooltip", "Jump to previous match"));

    m_matchCase = new QToolButton(this);
    m_matchCase->setIcon(QIcon::fromTheme(QLatin1String("format-text-superscript")));
    m_matchCase->setToolTip(i18nc("@info:tooltip", "Match case sensitively"));
    m_matchCase->setCheckable(true);

    // Create a layout for find in text widgets
    auto* lout = new QHBoxLayout(this);
    lout->addWidget(hideButton);
    lout->addWidget(label);
    lout->addWidget(m_findText);
    lout->addWidget(next);
    lout->addWidget(previous);
    lout->addWidget(m_matchCase);

    auto* findPageWidgetContainer = new QWidget(this);
    findPageWidgetContainer->setLayout(lout);
    findPageWidgetContainer->hide();

    // Add topmost toolbar, display area and find in page widget in a Vertical layout
    auto* vlayout = new QVBoxLayout(this);
    vlayout->addWidget(m_toolBarContainer);
    vlayout->addWidget(m_stackedWidget);
    vlayout->addWidget(findPageWidgetContainer);

    connect(m_documentationSelector, QOverload<int>::of(&QComboBox::currentIndexChanged), [=] {
        updateDocumentation();
    });

    connect(m_stackedWidget, &QStackedWidget::currentChanged, [=]{
        //disable Home and Search in Page buttons when stackwidget shows contents widget, enable when shows web browser
        bool enabled = (m_stackedWidget->currentIndex() == 0); //0 = web view, 1 = content widget
        findPage->setEnabled(enabled);
        home->setEnabled(enabled);
    });

    connect(home, &QPushButton::clicked, [=]{
        m_stackedWidget->setCurrentIndex(2); //navigate to the content widget
        findPageWidgetContainer->hide();
    });

    connect(resetZoom, &QPushButton::clicked, [=]{
        m_webEngineView->setZoomFactor(1.0);
        resetZoom->setEnabled(false);
    });

    connect(m_search, &QLineEdit::returnPressed, this, &DocumentationPanelWidget::returnPressed);

    // connect statements for Find in Page text widget
    connect(findPage, &QPushButton::clicked, [=]{
        findPageWidgetContainer->show();
        m_findText->clear();
        m_findText->setFocus();
    });

    connect(hideButton, &QToolButton::clicked, this, [=]{
        findPageWidgetContainer->hide();
        m_webEngineView->findText(QString()); // this clears up the selected text
    });

    connect(m_findText, &QLineEdit::returnPressed, this, &DocumentationPanelWidget::searchForward);
    connect(m_findText, &QLineEdit::textEdited, this, &DocumentationPanelWidget::searchForward); // for highlighting found string in real time
    connect(next, &QToolButton::clicked, this, &DocumentationPanelWidget::searchForward);
    connect(previous, &QToolButton::clicked, this, &DocumentationPanelWidget::searchBackward);
    connect(m_matchCase, &QAbstractButton::toggled, this, &DocumentationPanelWidget::searchForward);
    connect(m_matchCase, &QAbstractButton::toggled, this, [=]{
        m_webEngineView->findText(QString());
        searchForward();
    });

    // for webenginebrowser for downloading of images or html pages
    connect(m_webEngineView->page()->profile(), &QWebEngineProfile::downloadRequested,
            this, &DocumentationPanelWidget::downloadResource);
}

DocumentationPanelWidget::~DocumentationPanelWidget()
{
    delete m_indexWidget;
    delete m_contentWidget;
    delete m_engine;
    delete m_webEngineView;
    delete m_stackedWidget;
    delete m_search;
    delete m_findText;
    delete m_matchCase;
    delete m_documentationSelector;
}

/*!
 * called when we switch between the different worksheets with different backends and the panel
 * needs to be updated or when the documentation settings are changed for the current backend.
 */
void DocumentationPanelWidget::updateBackend(const QString& backend)
{
    qDebug()<<"update backend " << backend;

    m_initializing = true;

    // show all available documentation files for the new backend
    const int prevIndex = m_documentationSelector->currentIndex();
    m_documentationSelector->clear();
    const auto& group = KSharedConfig::openConfig(QStringLiteral("cantorrc"))->group(backend.toLower());
    m_docNames = group.readEntry(QLatin1String("Names"), QStringList());
    m_docPaths = group.readEntry(QLatin1String("Paths"), QStringList());
    // qDebug()<<"doc names " << m_docNames;
    // qDebug()<<"doc paths " << m_docPaths;
    const auto& iconNames = group.readEntry(QLatin1String("Icons"), QStringList());
    for (int i = 0; i < m_docNames.size(); ++i) {
        const QString& name = m_docNames.at(i);
        QString iconName;
        if (i < iconNames.size())
            iconName = iconNames.at(i);

        m_documentationSelector->addItem(QIcon::fromTheme(iconName), name);
    }

    m_initializing = false;

    bool changed = false;
    if(m_backend == backend)
    {
        // backend didn't change, select the same index in the combobox that was previously used,
        // and trigger the update of the shown documentation if the name of the documentation file has changed.
        if (prevIndex >= 0 && prevIndex < m_documentationSelector->count())
        {
            if (m_currentQchFileName != m_docPaths.at(prevIndex))
                changed = true;
        }
        else
        {
            if (!m_docNames.isEmpty())
            {
                m_documentationSelector->setCurrentIndex(0);
                changed = true;
            }
        }
    }
    else
    {
        // backend was changed, select the first available documentation which will trigger the re-initialization of QHelpEngine
        m_backend = backend;
        if (!m_docNames.isEmpty())
        {
            m_documentationSelector->setCurrentIndex(0);
            changed = true;
        }
    }

    if (!m_docNames.isEmpty())
    {
        m_webEngineView->show();
        m_toolBarContainer->show();
        if (changed)
            updateDocumentation();
    }
    else
    {
        m_toolBarContainer->hide();
        m_stackedWidget->setCurrentIndex(1); //show the placeholder with "Download Documentation" button
    }

}

/*!
 * called if another documentation file was selected in the ComboBox for all available documentations
 * for the current backend. This slot triggers the re-initialization of QHelpEngine with the proper
 * documentation file and also updates the content of the widgets showing the documentation.
 */
void DocumentationPanelWidget::updateDocumentation()
{
    if (m_initializing)
        return;

    qDebug()<<"updateDocumentation";
    //remove the currently shown content widget, will be replaced with the new one after
    //the help engine was initialized with the new documentation file
    if(m_contentWidget)
    {
        m_stackedWidget->removeWidget(m_contentWidget);
        m_search->clear();
    }

    //unregister the previous help engine qch files
    if(!m_engine && !m_currentQchFileName.isEmpty())
    {
        const QString& fileNamespace = QHelpEngineCore::namespaceName(m_currentQchFileName);
        if(m_engine->registeredDocumentations().contains(fileNamespace))
            m_engine->unregisterDocumentation(m_currentQchFileName);
    }

    if (m_docNames.isEmpty())
    {
        m_contentWidget = nullptr;
        m_indexWidget = nullptr;
        return;
    }

    //initialize the Qt Help engine and provide the proper help collection file for the current backend
    //and for the currently selected documentation for this backend
    int index = m_documentationSelector->currentIndex();
    if (index < m_docPaths.size())
        m_currentQchFileName = m_docPaths.at(index);

    QString qhcFileName = m_currentQchFileName;
    qhcFileName.replace(QLatin1String("qch"), QLatin1String("qhc"));

    delete m_engine;

    m_engine = new QHelpEngine(qhcFileName, this);
    if(!m_engine->setupData())
         qWarning() << "Couldn't setup QtHelp Engine: " << m_engine->error();

    // if(m_backend != QLatin1String("octave"))
    //   m_engine->setProperty("_q_readonly", QVariant::fromValue<bool>(true));

    //index widget
    m_indexWidget = m_engine->indexWidget();
    connect(m_indexWidget, &QHelpIndexWidget::documentActivated, this, [=](const QHelpLink& document, const QString&) {
        showUrl(document.url);
    });

    //content widget
    m_contentWidget = m_engine->contentWidget();
    m_stackedWidget->addWidget(m_contentWidget);
    connect(m_contentWidget, &QHelpContentWidget::linkActivated, this, &DocumentationPanelWidget::showUrl);

    //search widget
    auto* completer = new QCompleter(m_indexWidget->model(), m_search);
    m_search->setCompleter(completer);
    completer->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    connect(completer, QOverload<const QModelIndex&>::of(&QCompleter::activated), this, &DocumentationPanelWidget::returnPressed);

    // handle the URL scheme handler
    //m_webEngineView->page()->profile()->removeUrlScheme("qthelp");
    m_webEngineView->page()->profile()->removeAllUrlSchemeHandlers(); // remove previously installed scheme handler and then install new one
    m_webEngineView->page()->profile()->installUrlSchemeHandler("qthelp", new QtHelpSchemeHandler(m_engine));

    // register the compressed help file (qch)
    const QString& nameSpace = QHelpEngineCore::namespaceName(m_currentQchFileName);
    if(!m_engine->registeredDocumentations().contains(nameSpace))
    {
        if(m_engine->registerDocumentation(m_currentQchFileName))
            qDebug()<<"The documentation file " << m_currentQchFileName << " successfully registered.";
        else
            qWarning() << m_engine->error();
    }

    m_stackedWidget->setCurrentIndex(2); // show the content widget initially
}

void DocumentationPanelWidget::showUrl(const QUrl& url)
{
    m_webEngineView->load(url);
    m_stackedWidget->setCurrentIndex(0); //show the web engine view
}

QUrl DocumentationPanelWidget::url() const
{
    return m_webEngineView->url();
}

void DocumentationPanelWidget::returnPressed()
{
    const QString& input = m_search->text();

    if (input.isEmpty())
        return;

    contextSensitiveHelp(input);
}

void DocumentationPanelWidget::contextSensitiveHelp(const QString& keyword)
{
    qDebug() << "requested the documentation for the keyword " << keyword;

    //make sure first we show the web view in the stack widget
    m_stackedWidget->setCurrentIndex(0);

    if (!m_indexWidget)
        return;

    m_indexWidget->filterIndices(keyword); // filter exactly, no wildcards
    m_indexWidget->activateCurrentItem(); // this internally emitts the QHelpIndexWidget::linkActivated signal

    // called in order to refresh and restore the index widget
    // otherwise filterIndices() filters the indices list, and then the index widget only contains the matched keywords
    m_indexWidget->filterIndices(QString());
}

void DocumentationPanelWidget::searchForward()
{
    m_matchCase->isChecked() ? m_webEngineView->findText(m_findText->text(), QWebEnginePage::FindCaseSensitively) :
                               m_webEngineView->findText(m_findText->text());
}

void DocumentationPanelWidget::searchBackward()
{
    m_matchCase->isChecked() ? m_webEngineView->findText(m_findText->text(), QWebEnginePage::FindCaseSensitively | QWebEnginePage::FindBackward) :
                               m_webEngineView->findText(m_findText->text(), QWebEnginePage::FindBackward);
}

void DocumentationPanelWidget::downloadResource(QWebEngineDownloadRequest* resource)
{
    disconnect(m_webEngineView->page()->profile(), &QWebEngineProfile::downloadRequested, this, &DocumentationPanelWidget::downloadResource);
    resource->accept();

    KMessageBox::information(this, i18n("The file has been downloaded successfully at Downloads."), i18n("Download Successful"));
}

void QtHelpSchemeHandler::requestStarted(QWebEngineUrlRequestJob* job)
{
    const auto url = job->requestUrl();
    if (url.scheme() != QLatin1String("qthelp"))
        return;

    auto* data = new QByteArray(m_HelpEngine->fileData(url));
    const QString path = url.path().toLower();

    if (path.endsWith(QLatin1String("/"))) {
        *data = QByteArrayLiteral("<html><body></body></html>");
        auto* buffer = new QBuffer(data);
        job->reply("text/html", buffer);
        return;
    }

    // Inject unified CSS into HTML files
    if (path.endsWith(QLatin1String(".html")) || path.endsWith(QLatin1String(".htm"))) {
        injectStylesheet(*data);
        auto* buffer = new QBuffer(data);
        job->reply("text/html", buffer);
        return;
    }

    // Determine MIME type for non-HTML resources
    QByteArray mimeType = "application/octet-stream";
    if (path.endsWith(QLatin1String(".css")))
        mimeType = "text/css";
    else if (path.endsWith(QLatin1String(".js")))
        mimeType = "application/javascript";
    else if (path.endsWith(QLatin1String(".png")))
        mimeType = "image/png";
    else if (path.endsWith(QLatin1String(".gif")))
        mimeType = "image/gif";
    else if (path.endsWith(QLatin1String(".jpg")) || path.endsWith(QLatin1String(".jpeg")))
        mimeType = "image/jpeg";
    else if (path.endsWith(QLatin1String(".svg")))
        mimeType = "image/svg+xml";

    auto* buffer = new QBuffer(data);
    job->reply(mimeType, buffer);
}

/*!
* Injects a unified CSS stylesheet into the provided HTML content to ensure consistent styling across all documentation pages.
*/
void QtHelpSchemeHandler::injectStylesheet(QByteArray& html) const
{
    // Unified CSS for consistent styling across all documentation,
    // injected just before </head> to override backend-specific styles.
    // We don't touch colors since it collides with syntax highlighting in code blocks,
    // which is backend-specific and hard to unify.
    QString applicationFont = QApplication::font().family();
    applicationFont.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    applicationFont.replace(QLatin1Char('"'), QLatin1String("\\\""));

    const QString cantorStyle = QStringLiteral(
        "<style id=\"cantor-unified-style\">\n"
        "body {\n"
        "    font-family: \"%1\", sans-serif;\n"
        "    line-height: 1.35;\n"
        "    margin: 1em;\n"
        "    padding: 0;\n"
        "}\n"
        "p { margin: 0.5em 0; }\n"
        "ul, ol { margin: 0.5em 0; padding-left: 1.5em; }\n"
        "li { margin: 0.15em 0; }\n"
        "a { text-decoration: none; }\n"
        "a:hover { text-decoration: underline; }\n"
        "pre, code {\n"
        "    font-family: monospace;\n"
        "    border-radius: 3px;\n"
        "}\n"
        "pre {\n"
        "    padding: 1em;\n"
        "    overflow-x: auto;\n"
        "    border: 1px solid;\n"
        "}\n"
        "code { padding: 0.2em 0.4em; }\n"
        "h1, h2, h3, h4 { margin: 1em 0 0.35em; }\n"
        "h1 { border-bottom: 2px solid; padding-bottom: 0.3em; }\n"
        "table { border-collapse: collapse; margin: 1em 0; }\n"
        "th, td { border: 1px solid; padding: 0.5em; text-align: left; }\n"
        "blockquote {\n"
        "    border-left: 4px solid;\n"
        "    margin: 1em 0;\n"
        "    padding-left: 1em;\n"
        "}\n"
        "img { max-width: 100%; height: auto; }\n"
        "</style>\n"
    ).arg(applicationFont);
    const QByteArray cantorStyleBytes = cantorStyle.toUtf8();

    // Find </head> and inject before it
    int headEnd = html.indexOf("</head>");
    if (headEnd == -1)
        headEnd = html.indexOf("</HEAD>");

    if (headEnd != -1) {
        html.insert(headEnd, cantorStyleBytes);
        return;
    }

    // No </head> tag - inject after <body> opening tag
    int bodyStart = html.indexOf("<body");
    if (bodyStart == -1)
        bodyStart = html.indexOf("<BODY");

    if (bodyStart != -1) {
        int bodyTagEnd = html.indexOf('>', bodyStart);
        if (bodyTagEnd != -1) {
            html.insert(bodyTagEnd + 1, cantorStyleBytes);
            return;
        }
    }

    // prepend to content
    html.prepend(cantorStyleBytes);
}

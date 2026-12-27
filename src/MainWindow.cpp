/*
 *  MainWindow.cpp
 *  RunParticles
 *
 *  Created by Doug Letterman on 2/23/13.
 *  Copyright 2013 Doug Letterman. All rights reserved.
 *
 */

#include "MainWindow.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QEvent>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QPair>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QStandardPaths>
#include <QTimer>
#include <QUndoStack>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>

#include "AboutDialog.h"
#include "AddLayersCommand.h"
#include "EditLayerCommand.h"
#include "ExportImageDialog.h"
#include "GLUtil.h"
#include "GLWidget.h"
#include "LayerListWidget.h"
#include "MapFileIO.h"
#include "OsmLayer.h"
#include "OsmTileSource.h"
#include "PlaybackWidget.h"
#include "PreferencesDialog.h"
#include "RemoveLayersCommand.h"
#include "Settings.h"
#include "Singleton.h"
#include "TrackFileReader.h"
#include "TrackLayer.h"

static void arrangeWindowsNonOverlapping(QWidget *glWidget,
                                         QWidget *layerList,
                                         QWidget *playback)
{
    QScreen *screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;

    QRect avail = screen->availableGeometry();
    const int margin = 14;
    const int hGap = 14;
    const int titlePad = 34; // room for macOS window title bar
    const int vGap = titlePad + 14;

    int leftW = qBound(240, avail.width() / 5, 320);
    int leftX = avail.left() + margin;
    int topY = avail.top() + margin + titlePad;
    int fullH = qMax(200, avail.height() - 2 * margin - titlePad);

    int rightX = leftX + leftW + hGap;
    int rightW = qMax(320, avail.right() - margin - rightX + 1);

    int playH = qMax(playback->minimumSizeHint().height(),
                     qBound(110, playback->sizeHint().height(), 170));
    int playY = avail.bottom() - margin - playH + 1;
    int mapH = qMax(220, playY - vGap - topY);

    layerList->setGeometry(leftX, topY, leftW, fullH);
    glWidget->setGeometry(rightX, topY, rightW, mapH);
    playback->setGeometry(rightX, playY, rightW, playH);
}

static void setupMarkersMenu(QMenuBar *menuBar, GLWidget *glWidget, QObject *parent)
{
    QMenu *markerMenu = menuBar->addMenu("Markers");
    QActionGroup *typeGroup = new QActionGroup(parent);
    typeGroup->setExclusive(true);

    GLUtil::MarkerType currentType = GLUtil::markerType();
    float currentScale = GLUtil::markerSizeScale();

    struct MarkerItem { GLUtil::MarkerType type; const char *label; };
    const MarkerItem items[] = {
        { GLUtil::MarkerType::ClassicDot,    "Classic Dot (With Rim)" },
        { GLUtil::MarkerType::GlowSpark,     "Soft Glowing Spark" },
        { GLUtil::MarkerType::Diamond,       "Diamond" },
        { GLUtil::MarkerType::UnionFlowBike, "Union Flow Dutch Bike (Cobalt Blue)" },
        { GLUtil::MarkerType::Walker,        "Walker" },
        { GLUtil::MarkerType::None,          "None (Trails Only)" }
    };
    for (const auto &item : items) {
        QAction *act = new QAction(item.label, parent);
        act->setCheckable(true);
        act->setData(int(item.type));
        if (currentType == item.type)
            act->setChecked(true);
        typeGroup->addAction(act);
        markerMenu->addAction(act);
    }
    QObject::connect(typeGroup, &QActionGroup::triggered, parent, [glWidget](QAction *act) {
        if (!act)
            return;
        GLUtil::MarkerType t = static_cast<GLUtil::MarkerType>(act->data().toInt());
        QSettings().setValue("markers/type", int(t));
        GLUtil::setMarkerSettings(t, GLUtil::markerSizeScale());
        glWidget->update();
    });

    markerMenu->addSeparator();
    QMenu *sizeMenu = markerMenu->addMenu("Marker Size");
    QActionGroup *sizeGroup = new QActionGroup(parent);
    sizeGroup->setExclusive(true);

    struct SizeItem { float scale; const char *label; };
    const SizeItem sizes[] = {
        { 0.7f, "Small (0.7x)" },
        { 1.0f, "Normal (1.0x)" },
        { 1.5f, "Medium-Large (1.5x)" },
        { 2.2f, "Large (2.2x)" },
        { 3.0f, "Extra Large (3.0x)" }
    };
    int closestIdx = 1;
    float bestDiff = 100.0f;
    for (int i = 0; i < 5; ++i) {
        float diff = qAbs(sizes[i].scale - currentScale);
        if (diff < bestDiff) {
            bestDiff = diff;
            closestIdx = i;
        }
    }
    for (int i = 0; i < 5; ++i) {
        QAction *act = new QAction(sizes[i].label, parent);
        act->setCheckable(true);
        act->setData(sizes[i].scale);
        if (i == closestIdx)
            act->setChecked(true);
        sizeGroup->addAction(act);
        sizeMenu->addAction(act);
    }
    QObject::connect(sizeGroup, &QActionGroup::triggered, parent, [glWidget](QAction *act) {
        if (!act)
            return;
        float s = act->data().toFloat();
        QSettings().setValue("markers/sizeScale", s);
        GLUtil::setMarkerSettings(GLUtil::markerType(), s);
        glWidget->update();
    });
}

class FinishedBadgeFilter : public QObject
{
public:
    FinishedBadgeFilter(QWidget *host, QLabel *badge)
        : QObject(host), _host(host), _badge(badge) {}

    void reposition()
    {
        if (_host && _badge)
            _badge->move(_host->width() - _badge->width() - 10, 10);
    }

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override
    {
        if (obj == _host && (ev->type() == QEvent::Resize || ev->type() == QEvent::Show))
            reposition();
        return false;
    }

private:
    QWidget *_host;
    QLabel *_badge;
};

class BottomRightBadgeFilter : public QObject
{
public:
    BottomRightBadgeFilter(QWidget *host, QWidget *overlay)
        : QObject(host), _host(host), _overlay(overlay) {}

    void reposition()
    {
        if (_host && _overlay) {
            _overlay->adjustSize();
            _overlay->move(std::max(0, _host->width() - _overlay->width() - 14),
                           std::max(0, _host->height() - _overlay->height() - 12));
        }
    }

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override
    {
        if (obj == _host && (ev->type() == QEvent::Resize || ev->type() == QEvent::Show))
            reposition();
        return false;
    }

private:
    QWidget *_host;
    QWidget *_overlay;
};

class InMapLegendWidget : public QFrame
{
public:
    explicit InMapLegendWidget(QWidget *parent)
        : QFrame(parent),
          _corner(1),
          _useCustomPos(false),
          _relX(0.02),
          _relY(0.02),
          _dragging(false)
    {
        setObjectName("inMapLegend");
        setFrameShape(QFrame::StyledPanel);
        setCursor(Qt::OpenHandCursor);

        _layout = new QVBoxLayout(this);
        _layout->setContentsMargins(10, 8, 10, 8);
        _layout->setSpacing(4);

        QSettings qs;
        _corner = qs.value("legend/corner", 1).toInt();
        _useCustomPos = qs.value("legend/useCustomPos", false).toBool();
        _relX = qs.value("legend/relX", 0.02).toDouble();
        _relY = qs.value("legend/relY", 0.02).toDouble();

        if (parent)
            parent->installEventFilter(this);
    }

    void setCorner(int corner)
    {
        _corner = corner;
        _useCustomPos = false;
        QSettings qs;
        qs.setValue("legend/corner", _corner);
        qs.setValue("legend/useCustomPos", false);
        reposition();
    }

    void setContent(const QString &title,
                    const QString &subtitle,
                    const QList<QPair<QColor, QString>> &items,
                    bool lightTheme)
    {
        while (QLayoutItem *it = _layout->takeAt(0)) {
            if (QWidget *w = it->widget())
                w->deleteLater();
            delete it;
        }

        QString bg = lightTheme ? "rgba(255, 255, 255, 215)" : "rgba(18, 22, 30, 205)";
        QString fg = lightTheme ? "#111827" : "#F3F4F6";
        QString subFg = lightTheme ? "#4B5563" : "#D1D5DB";
        QString border = lightTheme ? "rgba(15, 23, 42, 70)" : "rgba(255, 255, 255, 65)";

        setStyleSheet(QString(
            "QFrame#inMapLegend { background-color: %1; border: 1px solid %2; border-radius: 7px; }"
            "QFrame#inMapLegend QLabel { color: %3; background: transparent; border: none; }")
            .arg(bg, border, fg));

        QLabel *titleLbl = new QLabel(title, this);
        titleLbl->setStyleSheet(QString("font-weight: bold; font-size: 12px; color: %1;").arg(fg));
        _layout->addWidget(titleLbl);

        if (!subtitle.isEmpty()) {
            QLabel *subLbl = new QLabel(subtitle, this);
            subLbl->setStyleSheet(QString("font-size: 10px; color: %1;").arg(subFg));
            _layout->addWidget(subLbl);
        }

        for (const auto &entry : items) {
            QWidget *row = new QWidget(this);
            QHBoxLayout *hl = new QHBoxLayout(row);
            hl->setContentsMargins(0, 0, 0, 0);
            hl->setSpacing(6);
            if (entry.first.isValid()) {
                QLabel *box = new QLabel(row);
                QPixmap pm(12, 12);
                pm.fill(entry.first);
                box->setPixmap(pm);
                box->setFixedSize(13, 13);
                box->setStyleSheet("border: 1px solid #94A3B8;");
                hl->addWidget(box);
            }
            QLabel *lbl = new QLabel(entry.second, row);
            lbl->setStyleSheet(QString("font-size: 11px; color: %1;").arg(fg));
            hl->addWidget(lbl);
            _layout->addWidget(row);
        }

        adjustSize();
        reposition();
    }

    void reposition()
    {
        QWidget *p = parentWidget();
        if (!p)
            return;
        const int margin = 12;
        const int maxX = std::max(0, p->width() - width());
        const int maxY = std::max(0, p->height() - height());

        if (_useCustomPos) {
            int nx = std::clamp(int(std::round(_relX * maxX)), 0, maxX);
            int ny = std::clamp(int(std::round(_relY * maxY)), 0, maxY);
            move(nx, ny);
            return;
        }

        int x = margin;
        int y = margin;
        switch (_corner) {
        case 0: x = margin; y = margin; break; // Top-Left
        case 1: x = std::max(margin, p->width() - width() - margin); y = margin; break; // Top-Right
        case 2: x = margin; y = std::max(margin, p->height() - height() - margin); break; // Bottom-Left
        case 3: default:
            x = std::max(margin, p->width() - width() - margin);
            y = std::max(margin, p->height() - height() - margin);
            break; // Bottom-Right
        }
        // Keep clear of the 10x10 finished badge in Top-Right corner
        if (_corner == 1)
            y = std::max(y, 26);
        move(std::clamp(x, 0, maxX), std::clamp(y, 0, maxY));
    }

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override
    {
        if (obj == parentWidget() && (ev->type() == QEvent::Resize || ev->type() == QEvent::Show))
            reposition();
        return false;
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            _dragging = true;
            _dragOffset = event->globalPosition().toPoint() - frameGeometry().topLeft();
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        QFrame::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (_dragging) {
            if (QWidget *p = parentWidget()) {
                QPoint pTopLeft = p->mapToGlobal(QPoint(0, 0));
                QPoint target = event->globalPosition().toPoint() - _dragOffset - pTopLeft;
                int maxX = std::max(0, p->width() - width());
                int maxY = std::max(0, p->height() - height());
                move(std::clamp(target.x(), 0, maxX), std::clamp(target.y(), 0, maxY));
            }
            event->accept();
            return;
        }
        QFrame::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (_dragging && event->button() == Qt::LeftButton) {
            _dragging = false;
            setCursor(Qt::OpenHandCursor);
            if (QWidget *p = parentWidget()) {
                int maxX = std::max(1, p->width() - width());
                int maxY = std::max(1, p->height() - height());
                _useCustomPos = true;
                _relX = std::clamp(double(x()) / double(maxX), 0.0, 1.0);
                _relY = std::clamp(double(y()) / double(maxY), 0.0, 1.0);
                QSettings qs;
                qs.setValue("legend/useCustomPos", true);
                qs.setValue("legend/relX", _relX);
                qs.setValue("legend/relY", _relY);
            }
            event->accept();
            return;
        }
        QFrame::mouseReleaseEvent(event);
    }

private:
    QVBoxLayout *_layout;
    int _corner;
    bool _useCustomPos;
    double _relX;
    double _relY;
    bool _dragging;
    QPoint _dragOffset;
};

MainWindow::MainWindow(QWidget * parent,
                       Qt::WindowFlags flags) :
    QMainWindow::QMainWindow(parent, flags),
    _fileIO(new MapFileIO(this)),
    _menuBar(new QMenuBar(0)),
    _glWidget(new GLWidget()),
    _playbackWidget(new PlaybackWidget()),
    _layerListWidget(new LayerListWidget()),
    _centreOnTorontoAction(nullptr),
    _basemapInvertAction(nullptr),
    _setCustomTileUrlAction(nullptr),
    _setTileApiKeyAction(nullptr),
    _deterministicColoursAction(nullptr),
    _reshuffleColoursAction(nullptr),
    _setSpeedRangeAction(nullptr),
    _setSlopeRangeAction(nullptr),
    _showLegendAction(nullptr),
    _gapFilterAction(nullptr),
    _breakSegmentAction(nullptr),
    _setGapThresholdAction(nullptr),
    _basemapProviderGroup(nullptr),
    _basemapBrightnessGroup(nullptr),
    _colourModeGroup(nullptr),
    _colourThemeGroup(nullptr),
    _scaleModeGroup(nullptr),
    _rampStyleGroup(nullptr),
    _trackFileReader(new TrackFileReader(this)),
    _numPendingLayers(0),
    _aboutDialog(new AboutDialog(this)),
    _settings(new Settings(this)),
    _resetShortcut(nullptr),
    _speedDownShortcut(nullptr),
    _speedUpShortcut(nullptr),
    _speedPlusShortcut(nullptr),
    _undoStack(new QUndoStack(this)),
    _deferredUpdateTimer(new QTimer(this)),
    _recolourTimer(new QTimer(this)),
    _colourConfig(TrackColourConfig::load()),
    _legendDialog(nullptr),
    _legendLayout(nullptr)
{
    _networkAccessManager = Singleton<QNetworkAccessManager>::Instance();
    _networkAccessManager->setParent(this);
    _diskCache = new QNetworkDiskCache(this);
    QString cacheDir = getNetworkCacheDir();
    _diskCache->setCacheDirectory(cacheDir);
    _networkAccessManager->setCache(_diskCache);

    _preferencesDialog = new PreferencesDialog(_settings, this);

    /* export images dialog */
    _exportImageDialog = new ExportImageDialog(_glWidget, _playbackWidget, this);

    /* The trackFileReader reads tracks in the background */
    connect(_trackFileReader, &TrackFileReader::signalReady,
            this, &MainWindow::slotTrackFileLoaded);
    connect(_trackFileReader, &TrackFileReader::signalError,
            this, &MainWindow::slotTrackFileLoadError);
    connect(_trackFileReader, &TrackFileReader::signalUpdate,
            _playbackWidget, &PlaybackWidget::updateStatus);
    connect(_trackFileReader, &TrackFileReader::signalUpdate,
            _glWidget, QOverload<>::of(&GLWidget::update));
    connect(_trackFileReader, &TrackFileReader::signalDone,
            _playbackWidget, &PlaybackWidget::hideProgress);

    QWidget *myCentralWidget = new QWidget();
    setCentralWidget(myCentralWidget);

    /* file menu */
    QMenu *_fileMenu = _menuBar->addMenu("File");
    _newMapAction = new QAction("&New Map", this);
    _addLayerAction = new QAction("&Add Track Files...", this);
    _openMapFileAction = new QAction("&Open Map...", this);
    _saveAsMapFileAction = new QAction("Save Map As...", this);
    _saveMapFileAction = new QAction("&Save Map", this);
    _fileMenu->addAction(_newMapAction);
    _fileMenu->addSeparator();
    _fileMenu->addAction(_addLayerAction);
    _recentLayersMenu = new QMenu("Add recent track file");
    _clearRecentLayersMenuAction = new QAction("Clear menu", this);
    connect(_clearRecentLayersMenuAction, &QAction::triggered,
            _recentLayersMenu, &QMenu::clear);
    _fileMenu->addMenu(_recentLayersMenu);
    connect(_recentLayersMenu, &QMenu::triggered,
            this, &MainWindow::slotAddRecentLayer);
    _fileMenu->addSeparator();
    _fileMenu->addAction(_openMapFileAction);
    _recentMapsMenu = new QMenu("Open recent map");
    _clearRecentMapsMenuAction = new QAction("Clear menu", this);
    connect(_clearRecentMapsMenuAction, &QAction::triggered,
             _recentMapsMenu, &QMenu::clear);
    _fileMenu->addMenu(_recentMapsMenu);
    connect(_recentMapsMenu, &QMenu::triggered,
            this, &MainWindow::slotOpenRecentMapFile);
    _fileMenu->addSeparator();
    _fileMenu->addAction(_saveMapFileAction);
    _fileMenu->addAction(_saveAsMapFileAction);
    _showExportImagesDialogAction = new QAction("Export images...", this);
    _fileMenu->addAction(_showExportImagesDialogAction);
    connect(_newMapAction, SIGNAL(triggered(bool)),
            this, SLOT(slotNewMap()));
    connect(_openMapFileAction, SIGNAL(triggered(bool)),
            this, SLOT(slotOpenMapFile()));
    connect(_saveMapFileAction, SIGNAL(triggered(bool)),
            this, SLOT(slotSaveMapFile()));
    connect(_saveAsMapFileAction, SIGNAL(triggered(bool)),
            this, SLOT(slotSaveMapFileAs()));
    connect(_addLayerAction, SIGNAL(triggered(bool)),
            this, SLOT(slotAddLayers()));
    connect(_showExportImagesDialogAction, SIGNAL(triggered(bool)),
            _exportImageDialog, SLOT(show()));

    /* On MacOS this will be changed to "Quit" */
    _quitAction = new QAction("Exit", this);
    _fileMenu->addAction(_quitAction);
    connect(_quitAction, &QAction::triggered, this, &MainWindow::close);

    /* Edit menu */
    QMenu *editMenu = _menuBar->addMenu("Edit");
    _undoAction = new QAction("Undo", this);
    _undoAction->setShortcuts(QKeySequence::Undo);
    _undoAction->setEnabled(false);
    _redoAction = new QAction("Redo", this);
    _redoAction->setShortcuts(QKeySequence::Redo);
    _redoAction->setEnabled(false);
    editMenu->addAction(_undoAction);
    editMenu->addAction(_redoAction);
    connect(_undoAction, &QAction::triggered, _undoStack, &QUndoStack::undo);
    connect(_redoAction, &QAction::triggered, _undoStack, &QUndoStack::redo);
    connect(_undoStack, &QUndoStack::canRedoChanged,
            _redoAction, &QAction::setEnabled);
    connect(_undoStack, &QUndoStack::canUndoChanged,
            _undoAction, &QAction::setEnabled);

    /* View menu */
    QMenu *_viewMenu = _menuBar->addMenu("View");
    _frameSelectedLayersAction = new QAction("Frame selected layers", this);
    _lockViewToLayerAction = new QAction("Lock view to selected layer", this);
    _setStartingViewAreaAction = new QAction("Set starting view area", this);
    _centreOnTorontoAction = new QAction("Centre on Toronto", this);
    _viewMenu->addAction(_frameSelectedLayersAction);
    _viewMenu->addAction(_lockViewToLayerAction);
    _viewMenu->addSeparator();
    _viewMenu->addAction(_setStartingViewAreaAction);
    _viewMenu->addAction(_centreOnTorontoAction);
    _viewMenu->addSeparator();

    QLabel *finishedBadge = new QLabel(_glWidget);
    finishedBadge->setObjectName("allTracksFinishedBadge");
    finishedBadge->setFixedSize(10, 10);
    finishedBadge->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    finishedBadge->setStyleSheet(
        "background-color: rgba(140, 150, 165, 90);"
        "border: 1px solid rgba(180, 190, 205, 160);"
        "border-radius: 5px;");
    bool showDone = QSettings().value("view/showFinishedIndicator", true).toBool();
    finishedBadge->setProperty("enabledByUser", showDone);
    finishedBadge->hide();
    FinishedBadgeFilter *badgeFilter = new FinishedBadgeFilter(_glWidget, finishedBadge);
    _glWidget->installEventFilter(badgeFilter);
    badgeFilter->reposition();

    QLabel *speedIndicator = new QLabel(_glWidget);
    speedIndicator->setObjectName("hotkeySpeedIndicator");
    speedIndicator->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    speedIndicator->setAlignment(Qt::AlignRight | Qt::AlignBottom);
    QGraphicsDropShadowEffect *speedShadow = new QGraphicsDropShadowEffect(speedIndicator);
    speedShadow->setBlurRadius(6.0);
    speedShadow->setOffset(0.0, 1.0);
    speedIndicator->setGraphicsEffect(speedShadow);
    speedIndicator->hide();
    BottomRightBadgeFilter *speedFilter = new BottomRightBadgeFilter(_glWidget, speedIndicator);
    _glWidget->installEventFilter(speedFilter);

    QTimer *speedHideTimer = new QTimer(this);
    speedHideTimer->setObjectName("hotkeySpeedHideTimer");
    speedHideTimer->setSingleShot(true);
    connect(speedHideTimer, &QTimer::timeout, speedIndicator, &QLabel::hide);

    InMapLegendWidget *inMapLegend = new InMapLegendWidget(_glWidget);
    if (!QSettings().value("legend/showInMap", false).toBool())
        inMapLegend->hide();

    QAction *showDoneAct = new QAction("Show Finished Indicator", this);
    showDoneAct->setCheckable(true);
    showDoneAct->setChecked(showDone);
    connect(showDoneAct, &QAction::toggled, this, [this](bool enabled) {
        QSettings().setValue("view/showFinishedIndicator", enabled);
        if (QLabel *b = _glWidget->findChild<QLabel*>("allTracksFinishedBadge")) {
            b->setProperty("enabledByUser", enabled);
            if (!enabled)
                b->hide();
        }
    });
    _viewMenu->addAction(showDoneAct);

    connect(_lockViewToLayerAction, &QAction::triggered,
            this, &MainWindow::slotLockViewToSelectedLayer);
    connect(_frameSelectedLayersAction, &QAction::triggered,
            this, &MainWindow::slotFrameSelectedLayers);
    connect(_setStartingViewAreaAction, &QAction::triggered,
            this, &MainWindow::slotSetStartingViewArea);
    connect(_centreOnTorontoAction, &QAction::triggered,
            this, &MainWindow::slotCentreOnToronto);

    /* Basemap, Track Colouring, and Markers menus */
    _setupBasemapMenu();
    _setupTrackColouringMenu();
    setupMarkersMenu(_menuBar, _glWidget, this);

    /* Window menu */
    QMenu *_windowMenu = _menuBar->addMenu("Window");
    _playCtrlWindowAction = new QAction("Playback controls", this);
    _layerListWindowAction = new QAction("Layer list", this);
    _mapWindowAction = new QAction("Map", this);
    _windowMenu->addAction(_playCtrlWindowAction);
    _windowMenu->addAction(_layerListWindowAction);
    _windowMenu->addAction(_mapWindowAction);
    connect(_playCtrlWindowAction, SIGNAL(triggered()),
            SLOT(slotShowPlaybackWidget()));
    connect(_layerListWindowAction, SIGNAL(triggered()),
            SLOT(slotShowLayerListWidget()));
    connect(_mapWindowAction, SIGNAL(triggered()), SLOT(slotShowMapWindow()));
    _windowMenu->addSeparator();
    QAction *arrangeWindowsAction = new QAction("Arrange Windows (Non-Overlapping)", this);
    connect(arrangeWindowsAction, &QAction::triggered, this, [this]() {
        _layerListWidget->show();
        _playbackWidget->show();
        _glWidget->show();
        arrangeWindowsNonOverlapping(_glWidget, _layerListWidget, _playbackWidget);
    });
    _windowMenu->addAction(arrangeWindowsAction);

    /* Playback controls */
    _forwardAction = new QAction("Play", this);
    _backAction = new QAction("Reverse", this);
    _rewindAction = new QAction("Rewind", this);
    _pauseAction = new QAction("Pause", this);

    connect(_playbackWidget, SIGNAL(signalForward()),
            _forwardAction, SLOT(trigger()));
    connect(_playbackWidget, SIGNAL(signalBack()),
            _backAction, SLOT(trigger()));
    connect(_playbackWidget, SIGNAL(signalPause()),
            _pauseAction, SLOT(trigger()));
    connect(_playbackWidget, SIGNAL(signalRewind()),
            _rewindAction, SLOT(trigger()));
    connect(_playbackWidget, SIGNAL(signalPlaybackRateChanged(double)),
            this, SLOT(slotPlaybackRateChanged(double)));

    connect(_forwardAction, SIGNAL(triggered()),
            _glWidget, SLOT(slotPlay()));
    connect(_backAction, SIGNAL(triggered()),
            _glWidget, SLOT(slotReverse()));
    connect(_pauseAction, SIGNAL(triggered()),
            _glWidget, SLOT(slotPause()));
    connect(_rewindAction, SIGNAL(triggered()),
            _glWidget, SLOT(slotRewind()));

    connect(_playbackWidget, SIGNAL(signalTimeSliderChanged(int)),
            SLOT(onTimeSliderDrag(int)));

    connect(_glWidget, SIGNAL(signalTimeChanged(double)),
            this, SLOT(slotTimeChanged(double)));
    connect(_glWidget->getMap(), SIGNAL(signalLayerAdded(LayerId)),
            this, SLOT(slotLayerAdded(LayerId)));
    connect(_glWidget, SIGNAL(signalLayersSelected(QList<LayerId>)),
            _layerListWidget, SLOT(slotSetSelectedLayers(QList<LayerId>)));

    QTimer *viewportRecolourTimer = new QTimer(this);
    viewportRecolourTimer->setSingleShot(true);
    connect(viewportRecolourTimer, &QTimer::timeout,
            this, &MainWindow::slotReapplyTrackColouring);
    connect(_glWidget, &GLWidget::signalViewChanged,
            this, [this, viewportRecolourTimer]() {
        if (_colourConfig.scaleMode == MetricScaleMode::ViewportPercentiles &&
            (_colourConfig.mode == TrackColourMode::BySpeed ||
             _colourConfig.mode == TrackColourMode::BySlope ||
             _colourConfig.mode == TrackColourMode::ByElevation))
        {
            viewportRecolourTimer->start(180);
        }
    });

    /* About menu */
    _showAboutDialogAction = new QAction("About RunParticlesPlus", this);
    _showAboutDialogAction->setMenuRole(QAction::AboutRole);
    connect(_showAboutDialogAction, &QAction::triggered,
            this, &MainWindow::slotShowAboutDialog);
    QMenu *aboutMenu = _menuBar->addMenu("About...");
    aboutMenu->addAction(_showAboutDialogAction);

    /* Preferences menu item */
    _showPreferencesDialogAction = new QAction("Preferences...", this);
    _showPreferencesDialogAction->setMenuRole(QAction::PreferencesRole);
    connect(_showPreferencesDialogAction, &QAction::triggered,
            this, &MainWindow::slotShowPreferencesDialog);
    QMenu *prefsMenu = _menuBar->addMenu("Preferences...");
    prefsMenu->addAction(_showPreferencesDialogAction);

    _setupShortcuts();

    connect(_layerListWidget, &LayerListWidget::signalFrameLayers,
            this, &MainWindow::slotFrameLayers);
    connect(_layerListWidget,
            &LayerListWidget::signalLayerSelectionChanged,
            this, &MainWindow::slotLayerSelectionChanged);
    connect(_layerListWidget,
            SIGNAL(signalLayerVisibilityChanged(LayerId, bool)),
            this, SLOT(slotLayerVisibilityChanged(LayerId, bool)));
    connect(_layerListWidget,
            SIGNAL(signalLockViewToLayer(LayerId)),
            _glWidget, SLOT(slotLockViewToLayer(LayerId)));
    connect(_layerListWidget, &LayerListWidget::signalRemoveLayersSelected,
            this, &MainWindow::slotRemoveLayers);
    connect(_layerListWidget, &LayerListWidget::signalLayerNameChanged,
            this, &MainWindow::slotUserChangedLayerName);
    connect(_layerListWidget, &LayerListWidget::signalLayerSportChanged,
            this, &MainWindow::slotUserChangedLayerSport);

    connect(qApp, &QCoreApplication::aboutToQuit,
            this, &MainWindow::slotAboutToQuit);

    _deferredUpdateTimer->setSingleShot(true);
    connect(_deferredUpdateTimer, &QTimer::timeout,
            this, &MainWindow::slotUpdate);

    _recolourTimer->setSingleShot(true);
    connect(_recolourTimer, &QTimer::timeout,
            this, &MainWindow::slotReapplyTrackColouring);

    slotTimeChanged(0);
    restoreSettings();
    _layerListWidget->show();
    _playbackWidget->show();
    _glWidget->show();
    QTimer::singleShot(0, this, [this]() {
        QRect fMap = _glWidget->frameGeometry();
        QRect fLayers = _layerListWidget->frameGeometry();
        QRect fPlay = _playbackWidget->frameGeometry();
        bool overlap = fMap.intersects(fLayers) ||
                       fMap.intersects(fPlay) ||
                       fLayers.intersects(fPlay);
        bool firstLayout = !QSettings().value("window/nonOverlapV1", false).toBool();
        if (overlap || firstLayout) {
            arrangeWindowsNonOverlapping(_glWidget, _layerListWidget, _playbackWidget);
            QSettings().setValue("window/nonOverlapV1", true);
        }
        QTimer::singleShot(50, this, [this]() {
            _glWidget->frameLonLatBox(_settings->getStartingViewArea());
        });
    });

    _loadBaseMap();
    _updateLegendDialog();
}

MainWindow::~MainWindow()
{
    // empty
}

void
MainWindow::_setupBasemapMenu()
{
    QMenu *basemapMenu = _menuBar->addMenu("Basemap");
    _basemapProviderGroup = new QActionGroup(this);
    _basemapProviderGroup->setExclusive(true);

    QSettings qs;
    QString currentProviderId = qs.value("tiles/providerId", "osm_dark").toString();

    struct NoMapOpt { const char *id; const char *label; };
    const NoMapOpt noMapOpts[] = {
        { "none_black", "No Basemap (Black Background)" },
        { "none_white", "No Basemap (White Background)" }
    };
    for (const auto &opt : noMapOpts) {
        QAction *act = new QAction(opt.label, this);
        act->setCheckable(true);
        act->setData(QString(opt.id));
        if (currentProviderId == opt.id)
            act->setChecked(true);
        _basemapProviderGroup->addAction(act);
        basemapMenu->addAction(act);
    }
    basemapMenu->addSeparator();

    for (const TileProvider &p : OsmTileSource::builtInProviders()) {
        QAction *act = new QAction(p.name, this);
        act->setCheckable(true);
        act->setData(p.id);
        if (p.id == currentProviderId)
            act->setChecked(true);
        _basemapProviderGroup->addAction(act);
        basemapMenu->addAction(act);
    }
    connect(_basemapProviderGroup, &QActionGroup::triggered,
            this, &MainWindow::slotBasemapProviderSelected);

    basemapMenu->addSeparator();

    TileProvider activeProvider = OsmTileSource::providerById(currentProviderId);
    int overrideMode = qs.value("tiles/colorModeOverride", -1).toInt();
    bool isInverted = (overrideMode == 0) ||
                      (overrideMode == -1 && activeProvider.defaultColorMode == 0);

    _basemapInvertAction = new QAction("Invert Map Colours (Dark Mode)", this);
    _basemapInvertAction->setCheckable(true);
    _basemapInvertAction->setChecked(isInverted);
    connect(_basemapInvertAction, &QAction::toggled,
            this, &MainWindow::slotBasemapInvertToggled);
    basemapMenu->addAction(_basemapInvertAction);

    QMenu *brightnessMenu = basemapMenu->addMenu("Map Brightness");
    _basemapBrightnessGroup = new QActionGroup(this);
    _basemapBrightnessGroup->setExclusive(true);
    float savedBrightness = qs.value("tiles/brightness", 1.0f).toFloat();
    const int percents[] = { 100, 85, 70, 55, 40, 25 };
    int closestIdx = 0;
    float bestDiff = 10.0f;
    for (int i = 0; i < 6; ++i) {
        float diff = qAbs((percents[i] / 100.0f) - savedBrightness);
        if (diff < bestDiff) {
            bestDiff = diff;
            closestIdx = i;
        }
    }
    for (int i = 0; i < 6; ++i) {
        QAction *bAct = new QAction(QString("%1%").arg(percents[i]), this);
        bAct->setCheckable(true);
        bAct->setData(percents[i] / 100.0f);
        if (i == closestIdx)
            bAct->setChecked(true);
        _basemapBrightnessGroup->addAction(bAct);
        brightnessMenu->addAction(bAct);
    }
    connect(_basemapBrightnessGroup, &QActionGroup::triggered,
            this, &MainWindow::slotBasemapBrightnessSelected);

    basemapMenu->addSeparator();

    _setCustomTileUrlAction = new QAction("Customise XYZ URL...", this);
    connect(_setCustomTileUrlAction, &QAction::triggered,
            this, &MainWindow::slotSetCustomTileUrl);
    basemapMenu->addAction(_setCustomTileUrlAction);

    _setTileApiKeyAction = new QAction("Set Tile API Key (CARTO / Google)...", this);
    connect(_setTileApiKeyAction, &QAction::triggered,
            this, &MainWindow::slotSetTileApiKey);
    basemapMenu->addAction(_setTileApiKeyAction);
}

void
MainWindow::_setupTrackColouringMenu()
{
    QMenu *colourMenu = _menuBar->addMenu("Colouring");

    _colourModeGroup = new QActionGroup(this);
    _colourModeGroup->setExclusive(true);

    struct ModeItem { TrackColourMode mode; const char *label; };
    const ModeItem modeItems[] = {
        { TrackColourMode::ByActivityType,    "By Activity Type (Original)" },
        { TrackColourMode::OneColourPerTrack, "One Colour per Track (Automatic)" },
        { TrackColourMode::BySpeed,           "By Speed (km/h)" },
        { TrackColourMode::BySlope,           "By Slope / Grade (%)" },
        { TrackColourMode::ByElevation,       "By Elevation (m)" }
    };
    for (const auto &item : modeItems) {
        QAction *act = new QAction(item.label, this);
        act->setCheckable(true);
        act->setData(int(item.mode));
        if (_colourConfig.mode == item.mode)
            act->setChecked(true);
        _colourModeGroup->addAction(act);
        colourMenu->addAction(act);
    }
    connect(_colourModeGroup, &QActionGroup::triggered,
            this, &MainWindow::slotColourModeSelected);

    colourMenu->addSeparator();

    QMenu *themeMenu = colourMenu->addMenu("Automatic Colour Palette");
    _colourThemeGroup = new QActionGroup(this);
    _colourThemeGroup->setExclusive(true);

    struct ThemeItem { TrackColourTheme theme; const char *label; };
    const ThemeItem themeItems[] = {
        { TrackColourTheme::Distinct,    "Most Visually Distinct (Golden-Angle)" },
        { TrackColourTheme::RandomRGB,   "All RGB Colours Randomly" },
        { TrackColourTheme::Pastels,     "Pastels" },
        { TrackColourTheme::Neon,        "Neon / Vivid" },
        { TrackColourTheme::WarmSunset,  "Warm Sunset" },
        { TrackColourTheme::CoolOcean,   "Cool Ocean" },
        { TrackColourTheme::EarthForest, "Earth & Forest" }
    };
    for (const auto &item : themeItems) {
        QAction *act = new QAction(item.label, this);
        act->setCheckable(true);
        act->setData(int(item.theme));
        if (_colourConfig.theme == item.theme)
            act->setChecked(true);
        _colourThemeGroup->addAction(act);
        themeMenu->addAction(act);
    }
    connect(_colourThemeGroup, &QActionGroup::triggered,
            this, &MainWindow::slotColourThemeSelected);

    themeMenu->addSeparator();
    _deterministicColoursAction = new QAction("Consistent Colour per Track Name", this);
    _deterministicColoursAction->setCheckable(true);
    _deterministicColoursAction->setChecked(_colourConfig.deterministicByName);
    connect(_deterministicColoursAction, &QAction::toggled,
            this, &MainWindow::slotDeterministicColoursToggled);
    themeMenu->addAction(_deterministicColoursAction);

    _reshuffleColoursAction = new QAction("Reshuffle Automatic Colours", this);
    connect(_reshuffleColoursAction, &QAction::triggered,
            this, &MainWindow::slotReshuffleColours);
    colourMenu->addAction(_reshuffleColoursAction);

    colourMenu->addSeparator();

    QMenu *scaleMenu = colourMenu->addMenu("Speed, Slope & Elevation Scaling");
    _scaleModeGroup = new QActionGroup(this);
    _scaleModeGroup->setExclusive(true);

    QAction *pctAct = new QAction("Whole Dataset Percentiles (P10–P90)", this);
    pctAct->setCheckable(true);
    pctAct->setData(int(MetricScaleMode::CollectionPercentiles));
    pctAct->setChecked(_colourConfig.scaleMode == MetricScaleMode::CollectionPercentiles);
    _scaleModeGroup->addAction(pctAct);
    scaleMenu->addAction(pctAct);

    QAction *vpPctAct = new QAction("Current View Area Percentiles (Dynamic Zoom)", this);
    vpPctAct->setCheckable(true);
    vpPctAct->setData(int(MetricScaleMode::ViewportPercentiles));
    vpPctAct->setChecked(_colourConfig.scaleMode == MetricScaleMode::ViewportPercentiles);
    _scaleModeGroup->addAction(vpPctAct);
    scaleMenu->addAction(vpPctAct);

    QAction *absAct = new QAction("Absolute Range (Manual Min / Max)", this);
    absAct->setCheckable(true);
    absAct->setData(int(MetricScaleMode::AbsoluteRange));
    absAct->setChecked(_colourConfig.scaleMode == MetricScaleMode::AbsoluteRange);
    _scaleModeGroup->addAction(absAct);
    scaleMenu->addAction(absAct);

    connect(_scaleModeGroup, &QActionGroup::triggered,
            this, &MainWindow::slotScaleModeSelected);

    scaleMenu->addSeparator();
    _rampStyleGroup = new QActionGroup(this);
    _rampStyleGroup->setExclusive(true);

    QAction *bandAct = new QAction("6-Band Legend Colours (Discrete)", this);
    bandAct->setCheckable(true);
    bandAct->setData(int(RampStyle::DiscreteBands));
    bandAct->setChecked(_colourConfig.rampStyle == RampStyle::DiscreteBands);
    _rampStyleGroup->addAction(bandAct);
    scaleMenu->addAction(bandAct);

    QAction *smoothAct = new QAction("Smooth Colour Gradient", this);
    smoothAct->setCheckable(true);
    smoothAct->setData(int(RampStyle::SmoothGradient));
    smoothAct->setChecked(_colourConfig.rampStyle == RampStyle::SmoothGradient);
    _rampStyleGroup->addAction(smoothAct);
    scaleMenu->addAction(smoothAct);

    connect(_rampStyleGroup, &QActionGroup::triggered,
            this, &MainWindow::slotRampStyleSelected);

    scaleMenu->addSeparator();
    QActionGroup *rampThemeGroup = new QActionGroup(this);
    rampThemeGroup->setExclusive(true);

    QAction *classicRampAct = new QAction("Classic Rainbow (Indigo-Green-Red)", this);
    classicRampAct->setCheckable(true);
    classicRampAct->setData(int(MetricRampTheme::ClassicRainbow));
    classicRampAct->setChecked(_colourConfig.rampTheme == MetricRampTheme::ClassicRainbow);
    rampThemeGroup->addAction(classicRampAct);
    scaleMenu->addAction(classicRampAct);

    QAction *rocketPopAct = new QAction("Rocket Pop Mode (Blue-White-Red)", this);
    rocketPopAct->setCheckable(true);
    rocketPopAct->setData(int(MetricRampTheme::RocketPop));
    rocketPopAct->setChecked(_colourConfig.rampTheme == MetricRampTheme::RocketPop);
    rampThemeGroup->addAction(rocketPopAct);
    scaleMenu->addAction(rocketPopAct);

    connect(rampThemeGroup, &QActionGroup::triggered, this, [this](QAction *act) {
        if (!act)
            return;
        _colourConfig.rampTheme = static_cast<MetricRampTheme>(act->data().toInt());
        _colourConfig.save();
        slotReapplyTrackColouring();
    });

    scaleMenu->addSeparator();
    _setSpeedRangeAction = new QAction("Set Absolute Speed Range (km/h)...", this);
    connect(_setSpeedRangeAction, &QAction::triggered,
            this, &MainWindow::slotSetAbsoluteSpeedRange);
    scaleMenu->addAction(_setSpeedRangeAction);

    _setSlopeRangeAction = new QAction("Set Absolute Slope Range (%)...", this);
    connect(_setSlopeRangeAction, &QAction::triggered,
            this, &MainWindow::slotSetAbsoluteSlopeRange);
    scaleMenu->addAction(_setSlopeRangeAction);

    QAction *setEleRangeAct = new QAction("Set Absolute Elevation Range (m)...", this);
    connect(setEleRangeAct, &QAction::triggered, this, [this]() {
        bool ok1 = false;
        double minEle = QInputDialog::getDouble(
            this, "Absolute Elevation Minimum",
            "Minimum elevation (m):", _colourConfig.minEleMeters, -500.0, 9000.0, 1, &ok1);
        if (!ok1)
            return;
        bool ok2 = false;
        double maxEle = QInputDialog::getDouble(
            this, "Absolute Elevation Maximum",
            "Maximum elevation (m):", std::max(minEle + 1.0, _colourConfig.maxEleMeters),
            minEle + 0.5, 9000.0, 1, &ok2);
        if (!ok2)
            return;

        _colourConfig.minEleMeters = minEle;
        _colourConfig.maxEleMeters = maxEle;
        _colourConfig.scaleMode = MetricScaleMode::AbsoluteRange;
        _colourConfig.mode = TrackColourMode::ByElevation;
        _colourConfig.save();

        for (QAction *a : _scaleModeGroup->actions()) {
            if (a->data().toInt() == int(MetricScaleMode::AbsoluteRange))
                a->setChecked(true);
        }
        for (QAction *a : _colourModeGroup->actions()) {
            if (a->data().toInt() == int(TrackColourMode::ByElevation))
                a->setChecked(true);
        }
        slotReapplyTrackColouring();
    });
    scaleMenu->addAction(setEleRangeAct);

    _showLegendAction = new QAction("Show / Copy Speed, Slope & Elevation Legend...", this);
    connect(_showLegendAction, &QAction::triggered,
            this, &MainWindow::slotShowLegendDialog);
    colourMenu->addAction(_showLegendAction);

    QMenu *inMapMenu = colourMenu->addMenu("In-Map Legend Overlay");
    bool showInMap = QSettings().value("legend/showInMap", false).toBool();
    QAction *showInMapAct = new QAction("Show Legend Inside Map Window", this);
    showInMapAct->setCheckable(true);
    showInMapAct->setChecked(showInMap);
    connect(showInMapAct, &QAction::toggled, this, [this](bool enabled) {
        QSettings().setValue("legend/showInMap", enabled);
        _updateLegendDialog();
    });
    inMapMenu->addAction(showInMapAct);
    inMapMenu->addSeparator();

    QActionGroup *cornerGroup = new QActionGroup(this);
    cornerGroup->setExclusive(true);
    int curCorner = QSettings().value("legend/corner", 1).toInt();
    bool useCustomPos = QSettings().value("legend/useCustomPos", false).toBool();
    const char *cornerLabels[4] = {
        "Position: Top-Left",
        "Position: Top-Right",
        "Position: Bottom-Left",
        "Position: Bottom-Right"
    };
    for (int c = 0; c < 4; ++c) {
        QAction *cAct = new QAction(cornerLabels[c], this);
        cAct->setCheckable(true);
        cAct->setData(c);
        if (!useCustomPos && curCorner == c)
            cAct->setChecked(true);
        cornerGroup->addAction(cAct);
        inMapMenu->addAction(cAct);
    }
    connect(cornerGroup, &QActionGroup::triggered, this, [this, showInMapAct](QAction *act) {
        if (!act)
            return;
        int corner = act->data().toInt();
        QSettings().setValue("legend/showInMap", true);
        showInMapAct->setChecked(true);
        if (auto *w = dynamic_cast<InMapLegendWidget*>(
                _glWidget->findChild<QFrame*>("inMapLegend")))
        {
            w->setCorner(corner);
        }
        _updateLegendDialog();
    });
    inMapMenu->addSeparator();
    QAction *dragHintAct = new QAction("Tip: Drag legend on map for custom placement", this);
    dragHintAct->setEnabled(false);
    inMapMenu->addAction(dragHintAct);

    colourMenu->addSeparator();

    _gapFilterAction = new QAction("Filter GPS Straight-Line Gaps", this);
    _gapFilterAction->setCheckable(true);
    _gapFilterAction->setChecked(_colourConfig.gapFilterEnabled);
    connect(_gapFilterAction, &QAction::toggled,
            this, &MainWindow::slotGapFilterToggled);
    colourMenu->addAction(_gapFilterAction);

    _breakSegmentAction = new QAction("Break on GPX Track Segments (<trkseg>)", this);
    _breakSegmentAction->setCheckable(true);
    _breakSegmentAction->setChecked(_colourConfig.breakOnTrackSegment);
    connect(_breakSegmentAction, &QAction::toggled,
            this, &MainWindow::slotBreakOnTrackSegmentToggled);
    colourMenu->addAction(_breakSegmentAction);

    QAction *hideDotsAct = new QAction("Hide Dots During GPS Gaps", this);
    hideDotsAct->setCheckable(true);
    hideDotsAct->setChecked(_colourConfig.hideParticlesInGaps);
    connect(hideDotsAct, &QAction::toggled, this, [this](bool enabled) {
        _colourConfig.hideParticlesInGaps = enabled;
        _colourConfig.save();
        slotReapplyTrackColouring();
    });
    colourMenu->addAction(hideDotsAct);

    _setGapThresholdAction = new QAction(
        QString("Set Gap Filter Threshold (%1 m)...").arg(int(_colourConfig.gapThresholdMeters)),
        this);
    connect(_setGapThresholdAction, &QAction::triggered,
            this, &MainWindow::slotSetGapThreshold);
    colourMenu->addAction(_setGapThresholdAction);
}

void
MainWindow::_applyBasemapSettings(bool ensureVisible)
{
    QSettings qs;
    QString providerId = qs.value("tiles/providerId", "osm_dark").toString();
    QString customUrl = qs.value("tiles/customUrl", "").toString();
    QString apiKey = qs.value("tiles/apiKey", "").toString();
    int overrideMode = qs.value("tiles/colorModeOverride", -1).toInt();
    float brightness = qs.value("tiles/brightness", 1.0f).toFloat();

    bool noBasemap = (providerId == "none_black" || providerId == "none_white");
    bool whiteBg = (providerId == "none_white");

    for (const LayerPtr &layer : _glWidget->getMap()->getLayers()) {
        auto osm = std::dynamic_pointer_cast<OsmLayer>(layer);
        if (osm) {
            if (noBasemap) {
                osm->setVisible(false);
            } else {
                osm->setProvider(providerId, customUrl, apiKey);
                osm->setColorModeOverride(overrideMode);
                osm->setBrightness(brightness);
                if (ensureVisible)
                    osm->setVisible(true);
            }
            _layerListWidget->updateLayer(osm.get());
        } else if (auto trk = std::dynamic_pointer_cast<TrackLayer>(layer)) {
            trk->setWhiteBackground(whiteBg);
        }
    }
    _updateLegendDialog();
    _glWidget->update();
}

void
MainWindow::slotBasemapProviderSelected(QAction *action)
{
    if (!action)
        return;
    QString providerId = action->data().toString();

    if (providerId != "none_black" && providerId != "none_white") {
        TileProvider provider = OsmTileSource::providerById(providerId);

        if (providerId == "custom") {
            QSettings qs;
            if (qs.value("tiles/customUrl", "").toString().trimmed().isEmpty()) {
                slotSetCustomTileUrl();
            }
        } else if (provider.requiresApiKey) {
            QSettings qs;
            if (qs.value("tiles/apiKey", "").toString().trimmed().isEmpty()) {
                slotSetTileApiKey();
            }
        }

        if (_basemapInvertAction) {
            _basemapInvertAction->blockSignals(true);
            _basemapInvertAction->setChecked(provider.defaultColorMode == 0);
            _basemapInvertAction->blockSignals(false);
        }
    }

    QSettings qs;
    qs.setValue("tiles/providerId", providerId);
    qs.setValue("tiles/colorModeOverride", -1);

    _applyBasemapSettings(true);
}

void
MainWindow::slotBasemapInvertToggled(bool inverted)
{
    QSettings qs;
    qs.setValue("tiles/colorModeOverride", inverted ? 0 : 1);
    _applyBasemapSettings(false);
}

void
MainWindow::slotBasemapBrightnessSelected(QAction *action)
{
    if (!action)
        return;
    float brightness = action->data().toFloat();
    QSettings qs;
    qs.setValue("tiles/brightness", brightness);
    _applyBasemapSettings(false);
}

void
MainWindow::slotSetCustomTileUrl()
{
    QSettings qs;
    QString current = qs.value(
        "tiles/customUrl",
        "https://tile.openstreetmap.org/{z}/{x}/{y}.png").toString();
    bool ok = false;
    QString url = QInputDialog::getText(
        this,
        "Customise XYZ Tile URL",
        "Enter an XYZ tile URL template using {z}, {x}, {y} (and optional {s} or {apiKey}):",
        QLineEdit::Normal,
        current,
        &ok);
    if (!ok)
        return;
    qs.setValue("tiles/customUrl", url.trimmed());
    qs.setValue("tiles/providerId", "custom");

    if (_basemapProviderGroup) {
        for (QAction *a : _basemapProviderGroup->actions()) {
            if (a->data().toString() == "custom")
                a->setChecked(true);
        }
    }
    _applyBasemapSettings(true);
}

void
MainWindow::slotSetTileApiKey()
{
    QSettings qs;
    QString current = qs.value("tiles/apiKey", "").toString();
    bool ok = false;
    QString key = QInputDialog::getText(
        this,
        "Set Tile API Key",
        "Enter your API key (used by CARTO Dark Matter or Google Official Map Tiles API):",
        QLineEdit::Normal,
        current,
        &ok);
    if (!ok)
        return;
    qs.setValue("tiles/apiKey", key.trimmed());
    _applyBasemapSettings(false);
}

void
MainWindow::slotColourModeSelected(QAction *action)
{
    if (!action)
        return;
    _colourConfig.mode = static_cast<TrackColourMode>(action->data().toInt());
    _colourConfig.save();
    slotReapplyTrackColouring();
}

void
MainWindow::slotColourThemeSelected(QAction *action)
{
    if (!action)
        return;
    _colourConfig.theme = static_cast<TrackColourTheme>(action->data().toInt());
    _colourConfig.mode = TrackColourMode::OneColourPerTrack;
    _colourConfig.save();

    if (_colourModeGroup) {
        for (QAction *a : _colourModeGroup->actions()) {
            if (a->data().toInt() == int(TrackColourMode::OneColourPerTrack))
                a->setChecked(true);
        }
    }
    slotReapplyTrackColouring();
}

void
MainWindow::slotDeterministicColoursToggled(bool deterministic)
{
    _colourConfig.deterministicByName = deterministic;
    _colourConfig.save();
    slotReapplyTrackColouring();
}

void
MainWindow::slotReshuffleColours()
{
    ++_colourConfig.randomSeed;
    _colourConfig.mode = TrackColourMode::OneColourPerTrack;
    _colourConfig.save();

    if (_colourModeGroup) {
        for (QAction *a : _colourModeGroup->actions()) {
            if (a->data().toInt() == int(TrackColourMode::OneColourPerTrack))
                a->setChecked(true);
        }
    }
    slotReapplyTrackColouring();
}

void
MainWindow::slotScaleModeSelected(QAction *action)
{
    if (!action)
        return;
    _colourConfig.scaleMode = static_cast<MetricScaleMode>(action->data().toInt());
    _colourConfig.save();
    slotReapplyTrackColouring();
}

void
MainWindow::slotRampStyleSelected(QAction *action)
{
    if (!action)
        return;
    _colourConfig.rampStyle = static_cast<RampStyle>(action->data().toInt());
    _colourConfig.save();
    slotReapplyTrackColouring();
}

void
MainWindow::slotSetAbsoluteSpeedRange()
{
    bool ok1 = false;
    double minSpd = QInputDialog::getDouble(
        this, "Absolute Speed Minimum",
        "Minimum speed (km/h):", _colourConfig.minSpeedKmh, 0.0, 200.0, 1, &ok1);
    if (!ok1)
        return;
    bool ok2 = false;
    double maxSpd = QInputDialog::getDouble(
        this, "Absolute Speed Maximum",
        "Maximum speed (km/h):", std::max(minSpd + 1.0, _colourConfig.maxSpeedKmh),
        minSpd + 0.5, 300.0, 1, &ok2);
    if (!ok2)
        return;

    _colourConfig.minSpeedKmh = minSpd;
    _colourConfig.maxSpeedKmh = maxSpd;
    _colourConfig.scaleMode = MetricScaleMode::AbsoluteRange;
    _colourConfig.mode = TrackColourMode::BySpeed;
    _colourConfig.save();

    for (QAction *a : _scaleModeGroup->actions()) {
        if (a->data().toInt() == int(MetricScaleMode::AbsoluteRange))
            a->setChecked(true);
    }
    for (QAction *a : _colourModeGroup->actions()) {
        if (a->data().toInt() == int(TrackColourMode::BySpeed))
            a->setChecked(true);
    }
    slotReapplyTrackColouring();
}

void
MainWindow::slotSetAbsoluteSlopeRange()
{
    bool ok1 = false;
    double minSlp = QInputDialog::getDouble(
        this, "Absolute Slope Minimum",
        "Minimum slope / downhill grade (%):", _colourConfig.minSlopePct, -40.0, 40.0, 1, &ok1);
    if (!ok1)
        return;
    bool ok2 = false;
    double maxSlp = QInputDialog::getDouble(
        this, "Absolute Slope Maximum",
        "Maximum slope / uphill grade (%):", std::max(minSlp + 1.0, _colourConfig.maxSlopePct),
        minSlp + 0.5, 40.0, 1, &ok2);
    if (!ok2)
        return;

    _colourConfig.minSlopePct = minSlp;
    _colourConfig.maxSlopePct = maxSlp;
    _colourConfig.scaleMode = MetricScaleMode::AbsoluteRange;
    _colourConfig.mode = TrackColourMode::BySlope;
    _colourConfig.save();

    for (QAction *a : _scaleModeGroup->actions()) {
        if (a->data().toInt() == int(MetricScaleMode::AbsoluteRange))
            a->setChecked(true);
    }
    for (QAction *a : _colourModeGroup->actions()) {
        if (a->data().toInt() == int(TrackColourMode::BySlope))
            a->setChecked(true);
    }
    slotReapplyTrackColouring();
}

void
MainWindow::slotGapFilterToggled(bool enabled)
{
    _colourConfig.gapFilterEnabled = enabled;
    _colourConfig.save();
    slotReapplyTrackColouring();
}

void
MainWindow::slotBreakOnTrackSegmentToggled(bool enabled)
{
    _colourConfig.breakOnTrackSegment = enabled;
    _colourConfig.save();
    slotReapplyTrackColouring();
}

void
MainWindow::slotSetGapThreshold()
{
    bool ok = false;
    double metres = QInputDialog::getDouble(
        this,
        "GPS Gap Filter Threshold",
        "Suppress straight lines across GPS coordinate gaps larger than (metres):",
        _colourConfig.gapThresholdMeters, 5.0, 10000.0, 0, &ok);
    if (!ok)
        return;
    _colourConfig.gapThresholdMeters = metres;
    _colourConfig.gapFilterEnabled = true;
    _colourConfig.save();

    if (_gapFilterAction)
        _gapFilterAction->setChecked(true);
    if (_setGapThresholdAction)
        _setGapThresholdAction->setText(
            QString("Set Gap Filter Threshold (%1 m)...").arg(int(metres)));
    slotReapplyTrackColouring();
}

void
MainWindow::_scheduleRecolour()
{
    _recolourTimer->start(100);
}

void
MainWindow::slotReapplyTrackColouring()
{
    QList<TrackLayerPtr> trackLayers;
    for (const LayerPtr &layer : _glWidget->getMap()->getLayers()) {
        TrackLayerPtr trk = std::dynamic_pointer_cast<TrackLayer>(layer);
        if (trk)
            trackLayers.append(trk);
    }

    MetricPercentiles emptyPct;
    for (const TrackLayerPtr &trk : trackLayers) {
        trk->applyColourConfig(_colourConfig, emptyPct);
    }

    MetricPercentiles pct;
    bool bySpeed = (_colourConfig.mode == TrackColourMode::BySpeed);
    bool bySlope = (_colourConfig.mode == TrackColourMode::BySlope);
    bool byEle   = (_colourConfig.mode == TrackColourMode::ByElevation);
    bool isViewPct = (_colourConfig.scaleMode == MetricScaleMode::ViewportPercentiles);
    bool isCollPct = (_colourConfig.scaleMode == MetricScaleMode::CollectionPercentiles);

    if ((bySpeed || bySlope || byEle) && (isCollPct || isViewPct))
    {
        LonLatBox viewArea = _glWidget->getViewArea();
        double west = viewArea.upperLeft.x;
        double north = viewArea.upperLeft.y;
        double east = viewArea.lowerRight.x;
        double south = viewArea.lowerRight.y;

        QVector<double> samples;
        for (const TrackLayerPtr &trk : trackLayers) {
            if (!trk->visible())
                continue;
            if (isViewPct && viewArea.valid()) {
                const BoundingBox &tb = trk->lonLatBounds();
                if (tb.valid() &&
                    (tb.lowerRight.x < west || tb.upperLeft.x > east ||
                     tb.upperLeft.y < south || tb.lowerRight.y > north))
                {
                    continue;
                }
            }

            const Track *rawTrack = trk->getTrack();
            const RawTrackMetrics &m = trk->rawMetrics();
            const int n = m.relTime.size();
            if (isViewPct && viewArea.valid() && (!rawTrack || rawTrack->points.size() != n))
                continue;

            for (int i = 0; i < n; ++i) {
                if (m.isGap[i])
                    continue;
                if (isViewPct && viewArea.valid()) {
                    const LonLat &ll = rawTrack->points[i].pos;
                    if (ll.x < west || ll.x > east || ll.y < south || ll.y > north)
                        continue;
                }
                if (bySpeed && m.hasSpeed[i])
                    samples.append(double(m.speedKmh[i]));
                else if (bySlope && m.hasSlope[i])
                    samples.append(double(m.slopePct[i]));
                else if (byEle && m.hasEle[i])
                    samples.append(double(m.eleMeters[i]));
            }
        }
        pct = TrackColourEngine::computePercentiles(samples);
    }
    _lastPercentiles = pct;

    TrackStyleRules rules = _settings->getTrackStyleRules();
    for (int i = 0; i < trackLayers.size(); ++i) {
        const TrackLayerPtr &trk = trackLayers[i];
        if (_colourConfig.mode == TrackColourMode::ByActivityType) {
            TrackStyleRule rule = rules.getStyleForTrackType(trk->sport());
            trk->setTrackColor(ColorA(rule.color.redF(),
                                      rule.color.greenF(),
                                      rule.color.blueF(), 1.0f));
            trk->setTrackWidth(rule.width);
        } else if (_colourConfig.mode == TrackColourMode::OneColourPerTrack) {
            QString key = trk->sourceFilePath().isEmpty()
                ? trk->name()
                : (trk->sourceFilePath() + "::" + trk->name());
            QColor c = TrackColourEngine::generateTrackColour(size_t(i), key, _colourConfig);
            trk->setTrackColor(ColorA(c.redF(), c.greenF(), c.blueF(), 1.0f));
        } else {
            QColor c = TrackColourEngine::activeMetricPalette(_colourConfig)[2];
            trk->setTrackColor(ColorA(c.redF(), c.greenF(), c.blueF(), 1.0f));
        }
        trk->applyColourConfig(_colourConfig, pct);
        _layerListWidget->updateLayer(trk.get());
    }

    _updateLegendDialog();
    _glWidget->update();
}

void
MainWindow::slotShowLegendDialog()
{
    if (!_legendDialog) {
        _legendDialog = new QDialog(this);
        _legendDialog->setWindowTitle("Colour Legend");
        _legendDialog->setMinimumWidth(360);
        _legendLayout = new QVBoxLayout(_legendDialog);
        _legendLayout->setContentsMargins(16, 16, 16, 16);
        _legendLayout->setSpacing(8);
    }
    _updateLegendDialog();
    _legendDialog->show();
    _legendDialog->raise();
}

void
MainWindow::_updateLegendDialog()
{
    QString title;
    QString subtitle;
    QList<QPair<QColor, QString>> items;
    QStringList plainLines;

    bool bySpeed = (_colourConfig.mode == TrackColourMode::BySpeed);
    bool bySlope = (_colourConfig.mode == TrackColourMode::BySlope);
    bool byEle   = (_colourConfig.mode == TrackColourMode::ByElevation);

    if (!bySpeed && !bySlope && !byEle) {
        if (_colourConfig.mode == TrackColourMode::ByActivityType) {
            title = "Track Colouring: By Activity Type";
        } else {
            const char *themeName = "Most Visually Distinct";
            switch (_colourConfig.theme) {
            case TrackColourTheme::RandomRGB:   themeName = "All RGB Colours Randomly"; break;
            case TrackColourTheme::Pastels:     themeName = "Pastels"; break;
            case TrackColourTheme::Neon:        themeName = "Neon / Vivid"; break;
            case TrackColourTheme::WarmSunset:  themeName = "Warm Sunset"; break;
            case TrackColourTheme::CoolOcean:   themeName = "Cool Ocean"; break;
            case TrackColourTheme::EarthForest: themeName = "Earth & Forest"; break;
            case TrackColourTheme::Distinct:    themeName = "Most Visually Distinct"; break;
            }
            title = QString("One Colour per Track (%1)").arg(themeName);
        }
        subtitle = "Switch Colouring mode to By Speed, By Slope, or By Elevation to inspect bands.";
        plainLines << title;
    } else {
        QString unit = bySpeed ? "km/h" : (bySlope ? "%" : "m");
        title = bySpeed ? "Speed Legend"
              : (bySlope ? "Slope / Grade Legend" : "Elevation Legend");
        bool isRocketPop = (_colourConfig.rampTheme == MetricRampTheme::RocketPop);
        if (isRocketPop)
            title += " (Rocket Pop)";
        plainLines << title;

        const QVector<QColor> &bands = TrackColourEngine::activeMetricPalette(_colourConfig);
        const QStringList bandNames = isRocketPop
            ? QStringList{"Deep Blue", "Blue", "Ice Blue-White", "Ice Red-White", "Red", "Deep Red"}
            : QStringList{"Indigo", "Blue", "Green", "Yellow", "Orange", "Red"};
        const QStringList bandEmoji = isRocketPop
            ? QStringList{"🟦", "🟦", "⬜", "⬜", "🟥", "🟥"}
            : QStringList{"🟪", "🟦", "🟩", "🟨", "🟧", "🟥"};

        bool isViewPct = (_colourConfig.scaleMode == MetricScaleMode::ViewportPercentiles);
        bool isCollPct = (_colourConfig.scaleMode == MetricScaleMode::CollectionPercentiles);

        if (isCollPct || isViewPct) {
            QString scopePrefix = isViewPct ? "Current view area percentiles"
                                            : "Whole dataset percentiles";
            if (_lastPercentiles.sampleCount == 0) {
                subtitle = isViewPct
                    ? QString("%1 (no GPS samples in current view)").arg(scopePrefix)
                    : QString("%1 (load track files to compute)").arg(scopePrefix);
                plainLines << QString("(%1)").arg(subtitle);
            } else {
                subtitle = QString("%1 (%2 GPS samples)")
                               .arg(scopePrefix)
                               .arg(_lastPercentiles.sampleCount);
                plainLines << QString("(%1)").arg(subtitle);

                const auto fmt = [&](double v) { return QString::number(v, 'f', 1); };
                if (_colourConfig.rampStyle == RampStyle::SmoothGradient && isRocketPop) {
                    QString note = QString("Smooth gradient: Blue (%1 %4) → White (%2 %4) → Red (%3 %4)")
                                       .arg(fmt(_lastPercentiles.p10), fmt(_lastPercentiles.p50),
                                            fmt(_lastPercentiles.p90), unit);
                    items.append(qMakePair(QColor(), note));
                    plainLines << note;
                }
                const QStringList rows = {
                    QString("Under P10 (under %1 %2)").arg(fmt(_lastPercentiles.p10), unit),
                    QString("P10–P25 (%1–%2 %3)").arg(fmt(_lastPercentiles.p10), fmt(_lastPercentiles.p25), unit),
                    QString("P25–P50 (%1–%2 %3)").arg(fmt(_lastPercentiles.p25), fmt(_lastPercentiles.p50), unit),
                    QString("P50–P75 (%1–%2 %3)").arg(fmt(_lastPercentiles.p50), fmt(_lastPercentiles.p75), unit),
                    QString("P75–P90 (%1–%2 %3)").arg(fmt(_lastPercentiles.p75), fmt(_lastPercentiles.p90), unit),
                    QString("Over P90 (over %1 %2)").arg(fmt(_lastPercentiles.p90), unit)
                };
                for (int i = 0; i < 6; ++i) {
                    items.append(qMakePair(bands[i], rows[i]));
                    plainLines << QString("%1 %2: %3").arg(bandEmoji[i], bandNames[i], rows[i]);
                }
            }
        } else {
            double lo = bySpeed ? _colourConfig.minSpeedKmh
                                : (bySlope ? _colourConfig.minSlopePct : _colourConfig.minEleMeters);
            double hi = bySpeed ? _colourConfig.maxSpeedKmh
                                : (bySlope ? _colourConfig.maxSlopePct : _colourConfig.maxEleMeters);
            subtitle = QString("Absolute range: %1 to %2 %3")
                           .arg(lo, 0, 'f', 1)
                           .arg(hi, 0, 'f', 1)
                           .arg(unit);
            plainLines << QString("(%1)").arg(subtitle);
            double step = (hi - lo) / bands.size();
            for (int i = 0; i < bands.size(); ++i) {
                double a = lo + i * step;
                double b = lo + (i + 1) * step;
                QString r = QString("%1 – %2 %3")
                                .arg(a, 0, 'f', 1)
                                .arg(b, 0, 'f', 1)
                                .arg(unit);
                items.append(qMakePair(bands[i], r));
                plainLines << QString("%1 %2: %3").arg(bandEmoji[i], bandNames[i], r);
            }
        }
        items.append(qMakePair(TrackColourEngine::unknownDataColour(), QString("Unknown / No data")));
        plainLines << "⬜ Slate Grey: Unknown / No data";
    }

    // Update optional In-Map Legend overlay
    if (auto *inMap = dynamic_cast<InMapLegendWidget*>(
            _glWidget->findChild<QFrame*>("inMapLegend")))
    {
        bool showInMap = QSettings().value("legend/showInMap", false).toBool();
        if (showInMap) {
            QString provId = QSettings().value("tiles/providerId", "osm_dark").toString();
            bool lightTheme = (provId == "none_white" || provId == "osm_colour" || provId == "opentopomap");
            inMap->setContent(title, subtitle, items, lightTheme);
            inMap->show();
            inMap->raise();
        } else {
            inMap->hide();
        }
    }

    // Update Legend Dialog if created
    if (!_legendDialog || !_legendLayout)
        return;

    while (QLayoutItem *item = _legendLayout->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }

    auto addDialogRow = [this](const QColor &swatch, const QString &text, bool bold = false) {
        QWidget *row = new QWidget(_legendDialog);
        QHBoxLayout *hl = new QHBoxLayout(row);
        hl->setContentsMargins(0, 0, 0, 0);
        hl->setSpacing(10);
        if (swatch.isValid()) {
            QLabel *box = new QLabel(row);
            QPixmap pm(16, 16);
            pm.fill(swatch);
            box->setPixmap(pm);
            box->setFixedSize(18, 18);
            box->setStyleSheet("border: 1px solid #94A3B8;");
            hl->addWidget(box);
        }
        QLabel *lbl = new QLabel(text, row);
        lbl->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
        if (bold)
            lbl->setStyleSheet("font-weight: bold; font-size: 14px;");
        hl->addWidget(lbl, 1);
        _legendLayout->addWidget(row);
    };

    addDialogRow(QColor(), title, true);
    if (!subtitle.isEmpty())
        addDialogRow(QColor(), subtitle);
    for (const auto &entry : items)
        addDialogRow(entry.first, entry.second);

    QPlainTextEdit *copyBox = new QPlainTextEdit(plainLines.join("\n"), _legendDialog);
    copyBox->setReadOnly(true);
    copyBox->setMaximumHeight(135);
    _legendLayout->addWidget(copyBox);

    QPushButton *copyBtn = new QPushButton("Copy Legend Text", _legendDialog);
    connect(copyBtn, &QPushButton::clicked, this, [copyBox, copyBtn]() {
        if (QClipboard *cb = QGuiApplication::clipboard()) {
            cb->setText(copyBox->toPlainText());
        }
        copyBtn->setText("Copied!");
        QTimer::singleShot(1500, copyBtn, [copyBtn]() {
            copyBtn->setText("Copy Legend Text");
        });
    });
    _legendLayout->addWidget(copyBtn);
}

void
MainWindow::_showHotkeySpeedIndicator(const QString &speedText)
{
    QLabel *lbl = _glWidget->findChild<QLabel*>("hotkeySpeedIndicator");
    if (!lbl || speedText.isEmpty())
        return;

    QSettings qs;
    QString provId = qs.value("tiles/providerId", "osm_dark").toString();
    int overrideMode = qs.value("tiles/colorModeOverride", -1).toInt();
    float brightness = qs.value("tiles/brightness", 1.0f).toFloat();

    bool lightBg = false;
    if (provId == "none_white") {
        lightBg = true;
    } else if (provId == "none_black") {
        lightBg = false;
    } else {
        TileProvider prov = OsmTileSource::providerById(provId);
        int colorMode = (overrideMode == 0 || overrideMode == 1)
                            ? overrideMode
                            : prov.defaultColorMode;
        bool isAerialOrDark = (provId == "google_aerial" ||
                               provId == "google_aerial_labels" ||
                               provId == "google_official" ||
                               provId == "esri_imagery" ||
                               provId == "carto_dark");
        lightBg = (!isAerialOrDark && colorMode == 1 && brightness >= 0.5f);
    }

    QString textColour = lightBg ? "#111827" : "#F8FAFC";
    QColor shadowColour = lightBg ? QColor(255, 255, 255, 220) : QColor(0, 0, 0, 220);

    if (auto *fx = qobject_cast<QGraphicsDropShadowEffect*>(lbl->graphicsEffect())) {
        fx->setColor(shadowColour);
    }
    lbl->setStyleSheet(QString(
        "QLabel#hotkeySpeedIndicator {"
        "  color: %1;"
        "  background: transparent;"
        "  border: none;"
        "  font-size: 16px;"
        "  font-weight: 600;"
        "}").arg(textColour));
    lbl->setText(QString("Speed: %1").arg(speedText));
    lbl->adjustSize();
    lbl->move(std::max(0, _glWidget->width() - lbl->width() - 14),
              std::max(0, _glWidget->height() - lbl->height() - 12));
    lbl->show();
    lbl->raise();

    if (QTimer *t = findChild<QTimer*>("hotkeySpeedHideTimer")) {
        t->start(3000);
    }
}

void
MainWindow::slotCentreOnToronto()
{
    _glWidget->frameLonLatBox(LonLatBox(-79.465, 43.712, -79.325, 43.628));
}

void
MainWindow::_setupShortcuts()
{
    _playPauseShortcut = new QShortcut(QKeySequence(Qt::Key_Space),
                                       _playbackWidget);
    _playPauseShortcut->setContext(Qt::ApplicationShortcut);
    connect(_playPauseShortcut, SIGNAL(activated()),
            _glWidget, SLOT(slotTogglePlayPause()));

    _playShortcut = new QShortcut(QKeySequence(Qt::Key_L), _playbackWidget);
    _playShortcut->setContext(Qt::ApplicationShortcut);
    connect(_playShortcut, SIGNAL(activated()),
            _glWidget, SLOT(slotPlay()));

    _playReverseShortcut = new QShortcut(QKeySequence(Qt::Key_J),
                                         _playbackWidget);
    _playReverseShortcut->setContext(Qt::ApplicationShortcut);
    connect(_playReverseShortcut, SIGNAL(activated()),
            _glWidget, SLOT(slotReverse()));

    _pauseShortcut = new QShortcut(QKeySequence(Qt::Key_K),
                                   _playbackWidget);
    _pauseShortcut->setContext(Qt::ApplicationShortcut);
    connect(_pauseShortcut, SIGNAL(activated()),
            _glWidget, SLOT(slotPause()));

    _resetShortcut = new QShortcut(QKeySequence(Qt::Key_R), _playbackWidget);
    _resetShortcut->setContext(Qt::ApplicationShortcut);
    connect(_resetShortcut, &QShortcut::activated, this, [this]() {
        _glWidget->slotPause();
        _glWidget->slotRewind();
    });

    _speedDownShortcut = new QShortcut(QKeySequence(Qt::Key_Minus), _playbackWidget);
    _speedDownShortcut->setContext(Qt::ApplicationShortcut);
    connect(_speedDownShortcut, &QShortcut::activated, this, [this]() {
        QString speedText = _playbackWidget->stepPlaybackRate(-1);
        _showHotkeySpeedIndicator(speedText);
    });

    _speedUpShortcut = new QShortcut(QKeySequence(Qt::Key_Equal), _playbackWidget);
    _speedUpShortcut->setContext(Qt::ApplicationShortcut);
    connect(_speedUpShortcut, &QShortcut::activated, this, [this]() {
        QString speedText = _playbackWidget->stepPlaybackRate(1);
        _showHotkeySpeedIndicator(speedText);
    });

    _speedPlusShortcut = new QShortcut(QKeySequence(Qt::Key_Plus), _playbackWidget);
    _speedPlusShortcut->setContext(Qt::ApplicationShortcut);
    connect(_speedPlusShortcut, &QShortcut::activated, this, [this]() {
        QString speedText = _playbackWidget->stepPlaybackRate(1);
        _showHotkeySpeedIndicator(speedText);
    });

    _addLayerShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_A),
                                      _playbackWidget);
    _addLayerShortcut->setContext(Qt::ApplicationShortcut);
    connect(_addLayerShortcut, SIGNAL(activated()),
            _addLayerAction, SLOT(trigger()));

    _saveMapShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_S),
                                     _playbackWidget);
    _saveMapShortcut->setContext(Qt::ApplicationShortcut);
    connect(_saveMapShortcut, SIGNAL(activated()),
            _saveMapFileAction, SLOT(trigger()));

    _openMapShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_O),
                                     _playbackWidget);
    _openMapShortcut->setContext(Qt::ApplicationShortcut);
    connect(_openMapShortcut, SIGNAL(activated()),
            _openMapFileAction, SLOT(trigger()));

    _newMapShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_N),
                                    _playbackWidget);
    _newMapShortcut->setContext(Qt::ApplicationShortcut);
    connect(_newMapShortcut, SIGNAL(activated()),
            _newMapAction, SLOT(trigger()));
}

LoadTrackLayerRequestPtr
MainWindow::loadTrackFile(const QString &trackFilePath)
{
    LoadTrackLayerRequestPtr myReq = std::make_shared<LoadTrackLayerRequest>();
    myReq->loadRequest = _trackFileReader->readDeferred(trackFilePath);
    _pendingTrackLoadRequests[myReq->loadRequest] = myReq;
    return myReq;
}

bool
MainWindow::loadMapFile(const QString &path)
{
    _fileIO->setFilename(path);
    QList<Track*> tracks;
    _fileIO->loadMapFile(tracks);
    if (!tracks.empty()) {
        addLayersFromTracks(_fileIO->getFilename(), tracks);
    } else if (_fileIO->isLegacyMapFile()) {
        QString trackFile;
        foreach(trackFile, _fileIO->getTrackFiles()) {
            loadTrackFile(trackFile);
        }
    }
    LonLatBox mapViewArea = _fileIO->getViewArea();
    if (mapViewArea.valid()) {
        _glWidget->frameLonLatBox(mapViewArea);
    }
    _scheduleRecolour();
    return true;
}

QList<LayerPtr>
MainWindow::addLayersFromTracks(const QString &path, QList<Track*> &tracks)
{
    _trackFiles.append(path);
    Track *thisTrack;
    QList<Layer*> trackLayers;
    TrackStyleRules rules = _settings->getTrackStyleRules();
    foreach(thisTrack, tracks) {
        TrackLayer *thisLayer = new TrackLayer(thisTrack);
        applyTrackStyleRule(rules, thisLayer);
        if (!_lastLayerPathAdded.isEmpty() &&
            thisLayer->sourceFilePath() == _lastLayerPathAdded)
            _numPendingLayers++;
        trackLayers.append(thisLayer);
    }
    QList<LayerPtr> added = _glWidget->getMap()->addLayers(trackLayers);
    _scheduleRecolour();
    return added;
}

bool
MainWindow::addLayer(LayerPtr layer)
{
    bool result = _glWidget->getMap()->addLayer(layer);
    deferredUpdate();
    return result;
}

LayerPtr
MainWindow::getLayerPtr(LayerId layerId)
{
    return _glWidget->getMap()->getLayerPtr(layerId);
}

LayerPtrList
MainWindow::getLayers() const
{
    return _glWidget->getMap()->getLayers();
}

void
MainWindow::removeLayers(const QList<LayerId> &layerIds)
{
    _glWidget->getMap()->removeLayers(layerIds);
    _layerListWidget->removeLayers(layerIds);
    _scheduleRecolour();
    deferredUpdate();
}

void
MainWindow::clearMap()
{
    _fileIO->clear();
    _glWidget->getMap()->clearLayers();
    _layerListWidget->clear();
    _layerListWidget->setWindowTitle("Layers");
    _loadBaseMap();
    _playbackWidget->setTimeSliderMaximum(1800);
    _glWidget->update();
    _undoStack->clear();
    _updateLegendDialog();
}

void
MainWindow::setLayerName(LayerId layerId, const QString &name)
{
    LayerPtr layer = getLayerPtr(layerId);
    if (!layer)
        return;
    auto trackLayer = std::dynamic_pointer_cast<TrackLayer>(layer);
    if (trackLayer) {
        trackLayer->setName(name);
    }
    _layerListWidget->updateLayer(layer.get());
}

void
MainWindow::setLayerSport(LayerId layerId, const QString &sport)
{
    LayerPtr layer = getLayerPtr(layerId);
    if (!layer)
        return;
    auto trackLayer = std::dynamic_pointer_cast<TrackLayer>(layer);
    if (trackLayer) {
        trackLayer->setSport(sport);
    }
    _layerListWidget->updateLayer(layer.get());
}

bool
MainWindow::saveMapFile(const QString &path)
{
    _fileIO->setFilename(path);
    _fileIO->setViewArea(_glWidget->getViewArea());
    return _fileIO->exportMap(_glWidget->getMap()->getLayers());
}

bool
MainWindow::confirmAbandonMap()
{
    if (!_undoStack->isClean()) {
        QMessageBox::StandardButton res = QMessageBox::question(this,
            "Save changes to map?",
            "Map has unsaved changes, save it or discard?",
            QMessageBox::Save | QMessageBox::Cancel | QMessageBox::Discard,
            QMessageBox::Save);
        if (res == QMessageBox::Cancel)
            return false;
        else if (res == QMessageBox::Save)
            return slotSaveMapFile();
    }
    return true;
}

QString
MainWindow::getNetworkCacheDir() const
{
    QString cacheLoc = QStandardPaths::writableLocation
                                                (QStandardPaths::CacheLocation);
    if (cacheLoc.isEmpty()) {
        cacheLoc = QDir::homePath()+"/."+QCoreApplication::applicationName();
    }
    return cacheLoc;
}

void
MainWindow::saveSettings()
{
    _settings->saveWidgetState(_glWidget);
    _settings->saveWidgetState(_playbackWidget);
    _settings->saveWidgetState(_layerListWidget);
    QAction *recentAction;
    QList<QString> recents;
    foreach(recentAction, _recentLayersMenu->actions()) {
        recents.append(recentAction->data().toString());
    }
    _settings->setRecentLayerFiles(recents);
    recents.clear();
    foreach(recentAction, _recentMapsMenu->actions()) {
        recents.append(recentAction->data().toString());
    }
    _settings->setRecentMapFiles(recents);
}

void
MainWindow::restoreSettings()
{
    _settings->restoreWidgetState(_glWidget);
    _settings->restoreWidgetState(_playbackWidget);
    _settings->restoreWidgetState(_layerListWidget);
    const QStringList mapPaths = _settings->getRecentMapFiles();
    for (auto i = mapPaths.rbegin(); i != mapPaths.rend(); i++) {
        _addPathToRecentMenu(_recentMapsMenu, *i);
    }
    const QStringList layerPaths = _settings->getRecentLayerFiles();
    for (auto i = layerPaths.rbegin(); i != layerPaths.rend(); i++) {
        _addPathToRecentMenu(_recentLayersMenu, *i);
    }
}

void
MainWindow::applyTrackStyleRule(const TrackStyleRules &rules, TrackLayer *layer)
{
    TrackStyleRule rule = rules.getStyleForTrackType(layer->sport());
    layer->setTrackColor(ColorA(rule.color.redF(),
                                rule.color.greenF(),
                                rule.color.blueF(), 1.0f));
    layer->setTrackWidth(rule.width);
}

void
MainWindow::applyTrackStyleRules(const TrackStyleRules &rules)
{
    LayerPtr layer;
    foreach(layer, _glWidget->getMap()->getLayers()) {
        TrackLayerPtr trk = std::dynamic_pointer_cast<TrackLayer>(layer);
        if (trk)
            applyTrackStyleRule(rules, trk.get());
    }
    slotReapplyTrackColouring();
}

void
MainWindow::deferredUpdate()
{
    _deferredUpdateTimer->start(100);
}

bool
MainWindow::slotSaveMapFile()
{
    if (_fileIO->getFilename().isEmpty())
        return slotSaveMapFileAs();
    return saveMapFile(_fileIO->getFilename());
}

bool
MainWindow::slotSaveMapFileAs()
{
    QString saveFileName = QFileDialog::getSaveFileName(this);
    if (saveFileName.isEmpty())
        return false;
    return saveMapFile(saveFileName);
}

bool
MainWindow::slotOpenMapFile()
{
    if (!confirmAbandonMap())
        return false;
    QString path = QFileDialog::getOpenFileName(this, "Select map file");
    qApp->processEvents(QEventLoop::ExcludeUserInputEvents);
    return slotOpenMapFile(path);
}

bool
MainWindow::slotOpenMapFile(const QString &path)
{
    if (path.isEmpty())
        return false;
    clearMap();
    _addPathToRecentMenu(_recentMapsMenu, path);
    return loadMapFile(path);
}

void
MainWindow::slotNewMap()
{
    if (!confirmAbandonMap())
        return;
    clearMap();
}

void
MainWindow::closeEvent(QCloseEvent *event)
{
    if (!confirmAbandonMap()) {
        event->ignore();
    } else {
        event->accept();
        QApplication::quit();
    }
}

void
MainWindow::_loadBaseMap()
{
    QSettings qs;
    QString providerId = qs.value("tiles/providerId", "osm_dark").toString();
    bool noBasemap = (providerId == "none_black" || providerId == "none_white");

    OsmLayer *layer = new OsmLayer();
    layer->setVisible(noBasemap ? false : _settings->getShowOpenStreetMap());
    _glWidget->getMap()->addLayer(layer);
}

void
MainWindow::_addPathToRecentMenu(QMenu *theMenu, const QString &path)
{
    if (path.isEmpty())
        return;
    QFileInfo thisFile(path);
    QList<QAction*> recents = theMenu->actions();
    QAction *action;
    QAction *last = NULL;
    foreach(action, recents) {
        if (action->data().toString() == path) {
            return;
        } else if (action->isSeparator()) {
            break;
        } else {
            last = action;
        }
    }

    if (last && recents.length() > _numRecentFiles+2) {
        theMenu->removeAction(last);
    }

    QAction *thisAction = new QAction(thisFile.fileName(), this);
    thisAction->setData(QVariant(path));
    if (recents.empty()) {
        theMenu->addAction(thisAction);
        theMenu->addSeparator();
        if (theMenu == _recentMapsMenu)
            theMenu->addAction(_clearRecentMapsMenuAction);
        else if (theMenu == _recentLayersMenu)
            theMenu->addAction(_clearRecentLayersMenuAction);
    } else {
        theMenu->insertAction(recents.first(), thisAction);
    }
}

void
MainWindow::slotAddLayers()
{
    QStringList paths = QFileDialog::getOpenFileNames(this,
                                        "Select track files (.gpx, .tcx, .fit)",
                                        QString(),
                                        "Tracklogs (*.gpx *.tcx *.fit)");
    if (!paths.isEmpty()) {
        QString path;
        slotAddLayers(paths);
        foreach(path, paths) {
            _addPathToRecentMenu(_recentLayersMenu, path);
        }
    }
}

void
MainWindow::slotAddLayers(const QStringList &paths)
{
    QUndoCommand *cmd = new AddLayersCommand(this, paths);
    _undoStack->push(cmd);
    if (!paths.empty())
        _lastLayerPathAdded = paths.last();
}

void
MainWindow::slotRemoveLayers(const QList<LayerId> &layerIds)
{
    LayerId theId;
    foreach(theId, layerIds) {
        LayerPtr theLayer = getLayerPtr(theId);
        if (!theLayer) {
            return;
        } else if (!std::dynamic_pointer_cast<TrackLayer>(theLayer)) {
            QString msg = QString("Cannot remove layer '%1' because it "
                                  "is not a track layer").arg(theLayer->name());
            QMessageBox::warning(this, "Cannot remove layer", msg);
            return;
        }
    }
    QUndoCommand *cmd = new RemoveLayerCommand(this, layerIds);
    _undoStack->push(cmd);
}

void
MainWindow::slotPlaybackRateChanged(double newRate)
{
    _glWidget->setPlaybackRate(newRate);
}

void
MainWindow::slotTimeChanged(double mapSeconds)
{
    _playbackWidget->setTime(mapSeconds);
    if (QLabel *badge = _glWidget->findChild<QLabel*>("allTracksFinishedBadge")) {
        bool enabled = badge->property("enabledByUser").toBool();
        int dur = _glWidget->getMap()->getDuration();
        bool done = enabled && (dur > 0) && (mapSeconds >= double(dur) - 0.5);
        if (done) {
            if (!badge->isVisible()) {
                badge->show();
                badge->raise();
            }
        } else if (badge->isVisible()) {
            badge->hide();
        }
    }
}

void
MainWindow::onTimeSliderDrag(int seconds)
{
    _glWidget->setMapSeconds((double)seconds);
}

void
MainWindow::slotLayerAdded(LayerId layerId)
{
    int dur = _glWidget->getMap()->getDuration();
    if (dur > 0)
        _playbackWidget->setTimeSliderMaximum(dur);
    Layer *layer = _glWidget->getMap()->getLayer(layerId);
    if (layer) {
        _layerListWidget->addLayer(layer);

        if (!_lastLayerPathAdded.isEmpty() &&
            layer->sourceFilePath() == _lastLayerPathAdded)
            _layersToFrame.append(layer->id());
    }

    if (_settings->getFrameLastAddedLayer() &&
        !_layersToFrame.empty() && _layersToFrame.length() == _numPendingLayers)
    {
        slotFrameLayers(_layersToFrame);
        _layerListWidget->slotSetSelectedLayers(_layersToFrame);
        _lastLayerPathAdded.clear();
        _layersToFrame.clear();
        _numPendingLayers = 0;
    }
    int layerCount = _glWidget->getMap()->getLayerCount();
    const char* es = (layerCount == 1) ? "" : "s";
    QString layerCountStr = QString("%1 Layer%2").arg(layerCount).arg(es);
    _layerListWidget->setWindowTitle(layerCountStr);
    if (_glWidget->getMap()->ready()) {
        _scheduleRecolour();
        deferredUpdate();
    }
}

void
MainWindow::slotFrameLayers(const QList<LayerId> layerIds)
{
    _glWidget->slotFrameLayers(layerIds);
}

void
MainWindow::slotLayerSelectionChanged(const QList<unsigned int> layerIds)
{
    _glWidget->slotSelectLayers(layerIds);
}

void
MainWindow::slotLayerVisibilityChanged(LayerId layerId, bool visible)
{
    Layer *layer = _glWidget->getMap()->getLayer(layerId);
    if (layer)
        layer->setVisible(visible);
    TrackLayer::bumpBatchRevision();
    _glWidget->update();
}

void
MainWindow::slotUserChangedLayerName(LayerId layerId, const QString &newName)
{
    EditLayerCommand *cmd = new EditLayerCommand(this, layerId, EditTypeName,
                                                 newName);
    _undoStack->push(cmd);
}

void
MainWindow::slotUserChangedLayerSport(LayerId layerId, const QString &newSport)
{
    EditLayerCommand *cmd = new EditLayerCommand(this, layerId, EditTypeSport,
                                                 newSport);
    _undoStack->push(cmd);
}

void
MainWindow::slotShowAboutDialog()
{
    _aboutDialog->show();
}

void
MainWindow::slotShowPreferencesDialog()
{
    _preferencesDialog->loadSettings();
    if (_preferencesDialog->exec() == QDialog::Accepted) {
        _preferencesDialog->saveSettings();
        TrackStyleRules rules = _preferencesDialog->getTrackStyleRules();
        _settings->setTrackStyleRules(rules);
        applyTrackStyleRules(rules);
    }
}

void
MainWindow::slotShowPlaybackWidget()
{
    _showWidget(_playbackWidget);
}

void
MainWindow::slotShowLayerListWidget()
{
    _showWidget(_layerListWidget);
}

void
MainWindow::slotShowMapWindow()
{
    _showWidget(_glWidget);
}

void
MainWindow::slotTrackFileLoaded(DeferredLoadRequest *request)
{
    QList<LayerPtr> layers = addLayersFromTracks(request->path, request->tracks);
    if (_pendingTrackLoadRequests.contains(request)) {
        _pendingTrackLoadRequests[request]->layers = layers;
        _pendingTrackLoadRequests[request]->status.storeRelaxed(request->status.load());
    }
    _scheduleRecolour();
}

void
MainWindow::slotTrackFileLoadError(DeferredLoadRequest *request)
{
    QString err = QString("Error loading file '%0': %1").arg(request->path)
                  .arg(request->error);
    QMessageBox::critical(_glWidget, "Could not load file", err);
}

void
MainWindow::slotLockViewToSelectedLayer()
{
    QList<LayerId> layers = _layerListWidget->selectedLayerIds();
    if (layers.empty())
        QMessageBox::critical(_glWidget, "No layers selected",
                              "No layers selected to follow");
    else
        _glWidget->slotLockViewToLayer(layers.last());
}

void
MainWindow::slotFrameSelectedLayers()
{
    QList<LayerId> layers = _layerListWidget->selectedLayerIds();
    if (layers.empty())
        QMessageBox::critical(_glWidget, "No layers selected",
                              "No layers selected to frame");
    else
        slotFrameLayers(layers);
}

void
MainWindow::slotOpenRecentMapFile(QAction *mapAction)
{
    QString path = mapAction->data().toString();
    if (path.isEmpty() || !confirmAbandonMap())
        return;
    slotOpenMapFile(path);
}

void
MainWindow::slotAddRecentLayer(QAction *layerAction)
{
    QStringList paths;
    paths << layerAction->data().toString();
    slotAddLayers(paths);
}

void
MainWindow::slotSetStartingViewArea()
{
    LonLatBox area = _glWidget->getViewArea();
    _settings->setStartingViewArea(area);
}

void
MainWindow::slotAboutToQuit()
{
    saveSettings();
}

void
MainWindow::slotUpdate()
{
    _glWidget->update();
}

void
MainWindow::_showWidget(QWidget *widget)
{
    widget->show();
    widget->raise();
    widget->setWindowState(Qt::WindowActive);
}

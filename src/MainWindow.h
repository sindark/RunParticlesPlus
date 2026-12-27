/*
 *  MainWindow.h
 *  RunParticles
 *
 *  Created by Doug Letterman on 2/23/13.
 *  Copyright 2013 Doug Letterman. All rights reserved.
 *
 */

#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QMap>
#include <QSharedPointer>

#include "Layer.h"
#include "Map.h"
#include "TrackColourEngine.h"

class AboutDialog;
class DeferredLoadRequest;
class ExportImageDialog;
class GLWidget;
class LayerListWidget;
class MapFileIO;
class PlaybackWidget;
class PreferencesDialog;
class QAction;
class QActionGroup;
class QDialog;
class QNetworkAccessManager;
class QNetworkDiskCache;
class QShortcut;
class QVBoxLayout;
class Settings;
class TrackFileReader;
class TrackLayer;
class TrackStyleRules;
class QUndoStack;

typedef QSharedPointer<QAction> QActionPtr;

struct LoadTrackLayerRequest
{
    DeferredLoadRequest *loadRequest;
    QList<LayerPtr> layers;
    QAtomicInt status;
};

typedef std::shared_ptr<LoadTrackLayerRequest> LoadTrackLayerRequestPtr;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget * parent = 0, Qt::WindowFlags flags = Qt::WindowFlags());
    ~MainWindow();

    LoadTrackLayerRequestPtr loadTrackFile(const QString &trackFilePath);
    bool loadMapFile(const QString &path);
    QList<LayerPtr> addLayersFromTracks(const QString &path, QList<Track*> &tracks);
    bool addLayer(LayerPtr layer);
    LayerPtr getLayerPtr(LayerId layerId);
    LayerPtrList getLayers() const;
    void removeLayers(const QList<LayerId> &layerIds);
    void clearMap();
    void setLayerName(LayerId layerId, const QString &name);
    void setLayerSport(LayerId layerId, const QString &sport);
    bool saveMapFile(const QString &path);
    bool confirmAbandonMap();
    QString getNetworkCacheDir() const;
    void saveSettings();
    void restoreSettings();
    void applyTrackStyleRule(const TrackStyleRules &rules, TrackLayer *layer);
    void applyTrackStyleRules(const TrackStyleRules &rules);
    void deferredUpdate();

public slots:
    bool slotSaveMapFile();
    bool slotSaveMapFileAs();
    bool slotOpenMapFile();
    bool slotOpenMapFile(const QString &path);
    void slotNewMap();
    void slotAddLayers();
    void slotAddLayers(const QStringList &paths);
    void slotRemoveLayers(const QList<LayerId> &layerIds);
    void slotPlaybackRateChanged(double newRate);
    void slotTimeChanged(double mapSeconds);
    void onTimeSliderDrag(int seconds);
    void slotLayerAdded(LayerId layerId);
    void slotFrameLayers(const QList<LayerId> layerIds);
    void slotLayerSelectionChanged(const QList<unsigned int> layerIds);
    void slotLayerVisibilityChanged(LayerId layerId, bool visible);
    void slotUserChangedLayerName(LayerId layerId, const QString &newName);
    void slotUserChangedLayerSport(LayerId layerId, const QString &newSport);
    void slotShowAboutDialog();
    void slotShowPreferencesDialog();
    void slotShowPlaybackWidget();
    void slotShowLayerListWidget();
    void slotShowMapWindow();
    void slotTrackFileLoaded(DeferredLoadRequest *request);
    void slotTrackFileLoadError(DeferredLoadRequest *request);
    void slotLockViewToSelectedLayer();
    void slotFrameSelectedLayers();
    void slotOpenRecentMapFile(QAction *mapAction);
    void slotAddRecentLayer(QAction *layerAction);
    void slotSetStartingViewArea();
    void slotCentreOnToronto();
    void slotAboutToQuit();
    void slotUpdate();

    // Basemap & Track Colouring slots
    void slotBasemapProviderSelected(QAction *action);
    void slotBasemapInvertToggled(bool inverted);
    void slotBasemapBrightnessSelected(QAction *action);
    void slotSetCustomTileUrl();
    void slotSetTileApiKey();

    void slotColourModeSelected(QAction *action);
    void slotColourThemeSelected(QAction *action);
    void slotDeterministicColoursToggled(bool deterministic);
    void slotReshuffleColours();
    void slotScaleModeSelected(QAction *action);
    void slotRampStyleSelected(QAction *action);
    void slotSetAbsoluteSpeedRange();
    void slotSetAbsoluteSlopeRange();
    void slotGapFilterToggled(bool enabled);
    void slotBreakOnTrackSegmentToggled(bool enabled);
    void slotSetGapThreshold();
    void slotShowLegendDialog();
    void slotReapplyTrackColouring();

protected:
    void closeEvent(QCloseEvent *event);
    void _loadBaseMap();
    void _addPathToRecentMenu(QMenu *theMenu, const QString &path);
    void _setupShortcuts();
    void _setupBasemapMenu();
    void _setupTrackColouringMenu();
    void _applyBasemapSettings(bool ensureVisible);
    void _updateLegendDialog();
    void _scheduleRecolour();
    void _showWidget(QWidget *widget);
    void _showHotkeySpeedIndicator(const QString &speedText);

    MapFileIO *_fileIO;
    QMenuBar *_menuBar;
    GLWidget *_glWidget;
    PlaybackWidget *_playbackWidget;
    LayerListWidget *_layerListWidget;

    QAction *_newMapAction;
    QAction *_addLayerAction;
    QAction *_openMapFileAction;
    QAction *_saveAsMapFileAction;
    QAction *_saveMapFileAction;
    QAction *_showExportImagesDialogAction;
    QAction *_quitAction;
    QAction *_undoAction;
    QAction *_redoAction;
    QAction *_frameSelectedLayersAction;
    QAction *_lockViewToLayerAction;
    QAction *_setStartingViewAreaAction;
    QAction *_centreOnTorontoAction;
    QAction *_forwardAction;
    QAction *_backAction;
    QAction *_rewindAction;
    QAction *_pauseAction;
    QAction *_playCtrlWindowAction;
    QAction *_layerListWindowAction;
    QAction *_mapWindowAction;
    QAction *_showAboutDialogAction;
    QAction *_showPreferencesDialogAction;
    QAction *_clearRecentMapsMenuAction;
    QAction *_clearRecentLayersMenuAction;

    // Basemap & Track Colouring menu actions
    QAction *_basemapInvertAction;
    QAction *_setCustomTileUrlAction;
    QAction *_setTileApiKeyAction;
    QAction *_deterministicColoursAction;
    QAction *_reshuffleColoursAction;
    QAction *_setSpeedRangeAction;
    QAction *_setSlopeRangeAction;
    QAction *_showLegendAction;
    QAction *_gapFilterAction;
    QAction *_breakSegmentAction;
    QAction *_setGapThresholdAction;

    QActionGroup *_basemapProviderGroup;
    QActionGroup *_basemapBrightnessGroup;
    QActionGroup *_colourModeGroup;
    QActionGroup *_colourThemeGroup;
    QActionGroup *_scaleModeGroup;
    QActionGroup *_rampStyleGroup;

    QMenu *_recentLayersMenu;
    QMenu *_recentMapsMenu;
    TrackFileReader *_trackFileReader;
    QStringList _trackFiles;
    QString _lastLayerPathAdded;
    QList<LayerId> _layersToFrame;
    int _numPendingLayers;
    AboutDialog *_aboutDialog;
    PreferencesDialog *_preferencesDialog;
    ExportImageDialog *_exportImageDialog;
    Settings *_settings;
    QShortcut *_playPauseShortcut;
    QShortcut *_playShortcut;
    QShortcut *_playReverseShortcut;
    QShortcut *_pauseShortcut;
    QShortcut *_resetShortcut;
    QShortcut *_speedDownShortcut;
    QShortcut *_speedUpShortcut;
    QShortcut *_speedPlusShortcut;
    QShortcut *_addLayerShortcut;
    QShortcut *_saveMapShortcut;
    QShortcut *_openMapShortcut;
    QShortcut *_newMapShortcut;
    QNetworkAccessManager *_networkAccessManager;
    QNetworkDiskCache *_diskCache;
    QUndoStack *_undoStack;
    QMap<DeferredLoadRequest*, LoadTrackLayerRequestPtr> _pendingTrackLoadRequests;
    QTimer *_deferredUpdateTimer;
    QTimer *_recolourTimer;

    TrackColourConfig _colourConfig;
    MetricPercentiles _lastPercentiles;
    QDialog *_legendDialog;
    QVBoxLayout *_legendLayout;

    static const int _numRecentFiles = 10;
};

#endif // MAINWINDOW_H

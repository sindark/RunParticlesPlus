#ifndef RUNPARTICLES_MAINWINDOW_H
#define RUNPARTICLES_MAINWINDOW_H

#include <QMainWindow>
#include <QAction>
#include <QActionGroup>
#include <QDialog>
#include <QLineEdit>
#include <QMenuBar>
#include <QProgressDialog>
#include <QShortcut>
#include <QSlider>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QUndoStack>
#include <QTimer>
#include <QVBoxLayout>

#include "AboutDialog.h"
#include "ExportImageDialog.h"
#include "GLWidget.h"
#include "LayerListWidget.h"
#include "MapFileIO.h"
#include "PlaybackWidget.h"
#include "PreferencesDialog.h"
#include "Settings.h"
#include "TrackColourEngine.h"
#include "TrackFileReader.h"
#include "TrackLayer.h"

struct LoadTrackLayerRequest : DeferredRequest
{
    QString trackLayerPath;
    QList<LayerPtr> layers;
    DeferredLoadRequest *loadRequest;
};

typedef std::shared_ptr<LoadTrackLayerRequest> LoadTrackLayerRequestPtr;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:

    MainWindow(QWidget * parent = 0, Qt::WindowFlags flags = Qt::WindowFlags());

    virtual ~MainWindow();

    LoadTrackLayerRequestPtr loadTrackFile(const QString &trackFilePath);

    bool loadMapFile(const QString &path);

    QList<LayerPtr> addLayersFromTracks(const QString &path, QList<Track*> &tracks);

    bool addLayer(LayerPtr);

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

    void slotLayerAdded(LayerId);

    void slotFrameLayers(const QList<LayerId> layerIds);

    void slotLayerSelectionChanged(const QList<LayerId> layerIds);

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

    void slotShowLegendDialog();

    void slotGapFilterToggled(bool enabled);

    void slotBreakOnTrackSegmentToggled(bool enabled);

    void slotSetGapThreshold();

    void slotReapplyTrackColouring();

protected:

    enum {
        _numRecentFiles = 5
    };

    void closeEvent(QCloseEvent * event);

    void _setupShortcuts();

    void _setupBasemapMenu();

    void _setupTrackColouringMenu();

    void _applyBasemapSettings(bool ensureVisible = true);

    void _scheduleRecolour();

    void _updateLegendDialog();

    void _loadBaseMap();

    void _addPathToRecentMenu(QMenu *theMenu, const QString &path);

    void _showWidget(QWidget *widget);

    MapFileIO *_fileIO;

    QMenuBar *_menuBar;
    GLWidget *_glWidget;
    PlaybackWidget *_playbackWidget;
    LayerListWidget *_layerListWidget;
    QAction *_newMapAction, *_openMapFileAction, *_saveMapFileAction,
            *_saveAsMapFileAction, *_addLayerAction, *_forwardAction,
            *_backAction, *_rewindAction, *_pauseAction,
            *_playCtrlWindowAction, *_layerListWindowAction, *_mapWindowAction,
            *_showAboutDialogAction, *_frameSelectedLayersAction,
            *_lockViewToLayerAction, *_showPreferencesDialogAction,
            *_clearRecentLayersMenuAction, *_clearRecentMapsMenuAction,
            *_setStartingViewAreaAction, *_centreOnTorontoAction,
            *_showExportImagesDialogAction,
            *_undoAction, *_redoAction, *_quitAction,
            *_basemapInvertAction, *_setCustomTileUrlAction,
            *_setTileApiKeyAction,
            *_deterministicColoursAction, *_reshuffleColoursAction,
            *_setSpeedRangeAction, *_setSlopeRangeAction, *_showLegendAction,
            *_gapFilterAction, *_breakSegmentAction, *_setGapThresholdAction;
    QActionGroup *_basemapProviderGroup, *_basemapBrightnessGroup,
                 *_colourModeGroup, *_colourThemeGroup,
                 *_scaleModeGroup, *_rampStyleGroup;
    QShortcut *_playPauseShortcut, *_addLayerShortcut, *_saveMapShortcut,
              *_openMapShortcut, *_newMapShortcut, *_playShortcut,
              *_playReverseShortcut, *_pauseShortcut;
    QMenu *_recentMapsMenu, *_recentLayersMenu;
    QNetworkAccessManager *_networkAccessManager;
    QNetworkDiskCache *_diskCache;
    QStringList _trackFiles;
    TrackFileReader *_trackFileReader;
    QString _lastLayerPathAdded;
    QList<LayerId> _layersToFrame;
    int _numPendingLayers;
    AboutDialog *_aboutDialog;
    Settings *_settings;
    PreferencesDialog *_preferencesDialog;
    ExportImageDialog *_exportImageDialog;
    QUndoStack *_undoStack;
    QTimer *_deferredUpdateTimer;
    QTimer *_recolourTimer;
    TrackColourConfig _colourConfig;
    MetricPercentiles _lastPercentiles;
    QDialog *_legendDialog;
    QVBoxLayout *_legendLayout;
    QMap<DeferredLoadRequest*, LoadTrackLayerRequestPtr> _pendingTrackLoadRequests;
};

#endif

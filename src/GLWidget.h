#ifndef GLWIDGET_H
#define GLWIDGET_H

#include <QOpenGLWidget>
#include <QOpenGLFunctions_4_1_Core>
#include <QTimer>
#include <QElapsedTimer>

#include "Map.h"
#include "TimeCtx.h"
#include "ViewCtx.h"

class GLWidget : public QOpenGLWidget
{
    Q_OBJECT

public:
    GLWidget(QWidget *parent = 0);
    ~GLWidget();

    Map* getMap() { return _map; }

    LonLatBox getViewArea() const;

    void frameLonLatBox(const LonLatBox &box);

    void setPlaybackRate(double rate);

    void setMapSeconds(double seconds);

signals:
    void signalTimeChanged(double mapSeconds);
    void signalLayersSelected(QList<LayerId> layerIds);
    void signalViewChanged();

public slots:
    void slotPlay();
    void slotReverse();
    void slotPause();
    void slotRewind();
    void slotTogglePlayPause();
    void slotFrameLayers(const QList<LayerId> &layerIds);
    void slotSelectLayers(const QList<LayerId> &layerIds);
    void slotLockViewToLayer(LayerId layerId);

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

    MapPoint screenPointToMapPoint(const QPoint &screenPt) const;

protected slots:
    void _onPlaybackTimer();

private:
    enum PlayState {
        PLAY_PAUSED = 0,
        PLAY_FORWARD,
        PLAY_REVERSE
    };

    Map *_map;
    ViewCtx _viewCtx;
    TimeCtx _timeCtx;
    QTimer *_playbackTimer;
    QElapsedTimer _frameTimer;
    PlayState _playState;
    double _playbackRate;
    bool _isPanning;
    QPoint _lastMousePos;
    LayerId _lockedLayerId;
    bool _hasPendingFrameBox;
    LonLatBox _pendingFrameBox;
    BoundingBox _lastEmittedViewBounds;
};

#endif

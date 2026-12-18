/*
 *  GLWidget.h
 *  RunParticles
 *
 *  Created by Doug Letterman on 2/23/13.
 *  Copyright 2013 Doug Letterman. All rights reserved.
 *
 */

#ifndef GLWIDGET_H
#define GLWIDGET_H

#include <QElapsedTimer>
#include <QOpenGLWidget>
#include <QPoint>
#include <QTimer>

#include "Map.h"
#include "TimeCtx.h"
#include "Types.h"
#include "ViewCtx.h"

class GLWidget : public QOpenGLWidget
{
    Q_OBJECT

public:
    GLWidget(QWidget *parent = 0);

    ~GLWidget();

    QSize minimumSizeHint() const;

    QSize sizeHint() const;

    Map* getMap() { return _map; }

    double getMapSeconds() const;

    void setMapSeconds(double mapSeconds);

    void setPlaybackRate(double newRate);

    LonLatBox getViewArea() const;

    void frameLonLatBox(const LonLatBox &box);

    MapPoint screenPointToMapPoint(const QPoint &pt) const;

public slots:
    void slotPlay();

    void slotReverse();

    void slotPause();

    void slotRewind();

    void slotTogglePlayPause();

    void slotSelectLayers(const QList<LayerId> &layerIds);

    void slotFrameLayers(const QList<LayerId> &layerIds);

    void slotLockViewToLayer(LayerId layerId);

    void slotLayerClicked(LayerId layerId);

signals:
    void signalTimeChanged(double mapSeconds);

    void signalLayersSelected(QList<LayerId> layerIds);

    void signalViewChanged();

protected:
    void initializeGL();

    void paintGL();

    void resizeGL(int width, int height);

    void mousePressEvent(QMouseEvent *event);

    void mouseMoveEvent(QMouseEvent *event);

    void mouseReleaseEvent(QMouseEvent *event);

    void wheelEvent(QWheelEvent *event);

    void _updateViewCtx();

protected slots:
    void _onTimeout();

protected:
    Map *_map;

    ViewCtx _viewCtx;

    TimeCtx _timeCtx;

    QTimer *_timer;

    QElapsedTimer _frameElapsed;

    QElapsedTimer _bgCheckTimer;

    MapPoint _center;

    double _resolution;

    double _playbackSpeed;

    bool _playing;

    bool _reverse;

    bool _whiteBg;

    QPoint _lastPos;

    QPoint _mouseDownPos;

    bool _dragging;

    LayerId _lockedLayerId;

    BoundingBox _lastEmittedViewBounds;
};

#endif

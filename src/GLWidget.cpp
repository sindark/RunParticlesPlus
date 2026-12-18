/*
 *  GLWidget.cpp
 *  RunParticles
 *
 *  Created by Doug Letterman on 2/23/13.
 *  Copyright 2013 Doug Letterman. All rights reserved.
 *
 */

#include "GLWidget.h"

#include <QMatrix4x4>
#include <QMouseEvent>
#include <QSettings>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include "GLUtil.h"

static const int FRAME_INTERVAL_MS = 16;

GLWidget::GLWidget(QWidget *parent)
    : QOpenGLWidget(parent),
      _map(new Map(this)),
      _timer(new QTimer(this)),
      _center(0.0, 0.0),
      _resolution(20.0),
      _playbackSpeed(1.0),
      _playing(false),
      _reverse(false),
      _whiteBg(false),
      _dragging(false),
      _lockedLayerId(0)
{
    setWindowTitle("Map");
    setFocusPolicy(Qt::StrongFocus);

    // Default initial camera centred on Toronto until settings/framing runs
    _center = _map->getProjection().toProjection(LonLat(-79.395, 43.670));
    _timeCtx.setPlaybackRate(_playbackSpeed);
    _timeCtx.setMapSeconds(0.0);
    _updateViewCtx();

    QSettings tileQs;
    _whiteBg = (tileQs.value("tiles/providerId", "osm_dark").toString() == "none_white");
    _bgCheckTimer.start();

    _timer->setInterval(FRAME_INTERVAL_MS);
    connect(_timer, &QTimer::timeout, this, &GLWidget::_onTimeout);
    connect(_map, &Map::layerUpdated, this, QOverload<>::of(&GLWidget::update));
    connect(_map, &Map::signalLayerClicked, this, &GLWidget::slotLayerClicked);
}

GLWidget::~GLWidget()
{
}

QSize
GLWidget::minimumSizeHint() const
{
    return QSize(320, 240);
}

QSize
GLWidget::sizeHint() const
{
    return QSize(800, 600);
}

double
GLWidget::getMapSeconds() const
{
    return _timeCtx.getMapSeconds();
}

void
GLWidget::setMapSeconds(double mapSeconds)
{
    _timeCtx.setMapSeconds(mapSeconds);
    emit signalTimeChanged(_timeCtx.getMapSeconds());
    update();
}

void
GLWidget::setPlaybackRate(double newRate)
{
    if (newRate < 0.0) {
        _reverse = true;
        _playbackSpeed = -newRate;
    } else if (newRate > 0.0) {
        _playbackSpeed = newRate;
    } else {
        slotPause();
        return;
    }
    _timeCtx.setPlaybackRate(_reverse ? -_playbackSpeed : _playbackSpeed);
}

LonLatBox
GLWidget::getViewArea() const
{
    BoundingBox mapBox = _viewCtx.getBoundingBox();
    const Projection &proj = _map->getProjection();
    LonLat ul = proj.fromProjection(mapBox.upperLeft);
    LonLat lr = proj.fromProjection(mapBox.lowerRight);
    return LonLatBox(ul, lr);
}

void
GLWidget::frameLonLatBox(const LonLatBox &box)
{
    if (!box.valid())
        return;

    _lockedLayerId = 0;
    const Projection &proj = _map->getProjection();
    MapPoint ul = proj.toProjection(box.upperLeft);
    MapPoint lr = proj.toProjection(box.lowerRight);

    double spanX = std::abs(lr.x - ul.x);
    double spanY = std::abs(ul.y - lr.y);
    _center = MapPoint((ul.x + lr.x) * 0.5, (ul.y + lr.y) * 0.5);

    double resX = spanX / double(std::max(1, width()));
    double resY = spanY / double(std::max(1, height()));
    double res = std::max(resX, resY);
    if (res > 0.0) {
        _resolution = res;
    }
    _updateViewCtx();
    update();
}

MapPoint
GLWidget::screenPointToMapPoint(const QPoint &pt) const
{
    double dx = (double(pt.x()) - double(width()) * 0.5) * _resolution;
    double dy = (double(height()) * 0.5 - double(pt.y())) * _resolution;
    return MapPoint(_center.x + dx, _center.y + dy);
}

void
GLWidget::slotPlay()
{
    _reverse = false;
    _timeCtx.setPlaybackRate(_playbackSpeed);
    _playing = true;
    _frameElapsed.restart();
    if (!_timer->isActive())
        _timer->start();
}

void
GLWidget::slotReverse()
{
    _reverse = true;
    _timeCtx.setPlaybackRate(-_playbackSpeed);
    _playing = true;
    _frameElapsed.restart();
    if (!_timer->isActive())
        _timer->start();
}

void
GLWidget::slotPause()
{
    _playing = false;
    _timer->stop();
}

void
GLWidget::slotRewind()
{
    _timeCtx.setMapSeconds(0.0);
    emit signalTimeChanged(_timeCtx.getMapSeconds());
    update();
}

void
GLWidget::slotTogglePlayPause()
{
    if (_playing)
        slotPause();
    else
        slotPlay();
}

void
GLWidget::slotSelectLayers(const QList<LayerId> &layerIds)
{
    _viewCtx.selectedLayers.clear();
    for (LayerId id : layerIds) {
        _viewCtx.selectedLayers.insert(id);
    }
    update();
}

void
GLWidget::slotFrameLayers(const QList<LayerId> &layerIds)
{
    if (layerIds.isEmpty())
        return;

    BoundingBox combined;
    bool hasAny = false;
    for (LayerId id : layerIds) {
        Layer *l = _map->getLayer(id);
        if (!l)
            continue;
        BoundingBox b = l->getBoundingBox();
        if (!b.valid())
            continue;
        if (!hasAny) {
            combined = b;
            hasAny = true;
        } else {
            combined.upperLeft.x = std::min(combined.upperLeft.x, b.upperLeft.x);
            combined.upperLeft.y = std::max(combined.upperLeft.y, b.upperLeft.y);
            combined.lowerRight.x = std::max(combined.lowerRight.x, b.lowerRight.x);
            combined.lowerRight.y = std::min(combined.lowerRight.y, b.lowerRight.y);
        }
    }
    if (!hasAny)
        return;

    _lockedLayerId = 0;
    double spanX = std::abs(combined.lowerRight.x - combined.upperLeft.x) * 1.1;
    double spanY = std::abs(combined.upperLeft.y - combined.lowerRight.y) * 1.1;
    _center = MapPoint((combined.upperLeft.x + combined.lowerRight.x) * 0.5,
                       (combined.upperLeft.y + combined.lowerRight.y) * 0.5);

    double resX = spanX / double(std::max(1, width()));
    double resY = spanY / double(std::max(1, height()));
    double res = std::max(resX, resY);
    if (res > 0.0) {
        _resolution = res;
    }
    _updateViewCtx();
    update();
}

void
GLWidget::slotLockViewToLayer(LayerId layerId)
{
    _lockedLayerId = layerId;
    update();
}

void
GLWidget::slotLayerClicked(LayerId layerId)
{
    QList<LayerId> ids;
    ids << layerId;
    slotSelectLayers(ids);
    emit signalLayersSelected(ids);
}

void
GLWidget::_updateViewCtx()
{
    int w = std::max(1, width());
    int h = std::max(1, height());
    double res = std::max(0.05, _resolution);
    double halfW = 0.5 * double(w) * res;
    double halfH = 0.5 * double(h) * res;

    MapPoint ul(_center.x - halfW, _center.y + halfH);
    MapPoint lr(_center.x + halfW, _center.y - halfH);

    _viewCtx.setDevicePixelRatio(devicePixelRatioF());
    _viewCtx.setCameraToWorld(_center);
    _viewCtx.setViewport(ul, lr, w, h);

    QMatrix4x4 proj;
    proj.ortho(float(-halfW), float(halfW),
               float(-halfH), float(halfH),
               -1.0f, 1.0f);
    _viewCtx.setProjection(proj);
}

void
GLWidget::initializeGL()
{
    QOpenGLFunctions_4_1_Core *f = GLUtil::gl();
    f->glDisable(GL_DEPTH_TEST);
    f->glEnable(GL_BLEND);
    f->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void
GLWidget::resizeGL(int width, int height)
{
    Q_UNUSED(width);
    Q_UNUSED(height);
    _updateViewCtx();
}

void
GLWidget::paintGL()
{
    if (_lockedLayerId != 0) {
        Layer *locked = _map->getLayer(_lockedLayerId);
        if (locked) {
            _center = locked->position();
        } else {
            _lockedLayerId = 0;
        }
    }
    _updateViewCtx();

    if (!_playing || !_bgCheckTimer.isValid() || _bgCheckTimer.elapsed() > 500) {
        QSettings tileQs;
        _whiteBg = (tileQs.value("tiles/providerId", "osm_dark").toString() == "none_white");
        _bgCheckTimer.restart();
    }

    QOpenGLFunctions_4_1_Core *f = GLUtil::gl();
    if (_whiteBg) {
        f->glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    } else {
        f->glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    }
    f->glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    _map->draw(_viewCtx, _timeCtx);

    const BoundingBox curBounds = _viewCtx.getBoundingBox();
    if (curBounds.valid() &&
        (!_lastEmittedViewBounds.valid() ||
         curBounds.upperLeft.x != _lastEmittedViewBounds.upperLeft.x ||
         curBounds.upperLeft.y != _lastEmittedViewBounds.upperLeft.y ||
         curBounds.lowerRight.x != _lastEmittedViewBounds.lowerRight.x ||
         curBounds.lowerRight.y != _lastEmittedViewBounds.lowerRight.y))
    {
        _lastEmittedViewBounds = curBounds;
        emit signalViewChanged();
    }
}

void
GLWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        _lastPos = event->pos();
        _mouseDownPos = event->pos();
        _dragging = true;
    }
}

void
GLWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (_dragging) {
        QPoint delta = event->pos() - _lastPos;
        _lastPos = event->pos();
        if (!delta.isNull()) {
            _lockedLayerId = 0;
            _center.x -= double(delta.x()) * _resolution;
            _center.y += double(delta.y()) * _resolution;
            _updateViewCtx();
            update();
        }
    }
}

void
GLWidget::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        _dragging = false;
        QPoint moveDelta = event->pos() - _mouseDownPos;
        if (moveDelta.manhattanLength() < 4) {
            MapPoint mapPoint = screenPointToMapPoint(event->position().toPoint());
            _map->onMapClicked(mapPoint, _viewCtx);
        }
    }
}

void
GLWidget::wheelEvent(QWheelEvent *event)
{
    double numDegrees = double(event->angleDelta().y()) / 8.0;
    double factor = std::pow(0.99, numDegrees);
    double oldRes = _resolution;
    double newRes = std::clamp(oldRes * factor, 0.1, 100000.0);
    if (newRes != oldRes) {
        QPoint cursorPt = event->position().toPoint();
        MapPoint before = screenPointToMapPoint(cursorPt);
        _resolution = newRes;
        MapPoint after = screenPointToMapPoint(cursorPt);
        _center.x += (before.x - after.x);
        _center.y += (before.y - after.y);
        _updateViewCtx();
        update();
    }
}

void
GLWidget::_onTimeout()
{
    if (!_playing)
        return;

    qint64 elapsedMs = _frameElapsed.restart();
    if (elapsedMs < 0 || elapsedMs > 250)
        elapsedMs = FRAME_INTERVAL_MS;

    double cur = _timeCtx.update(double(elapsedMs));
    double maxDur = double(_map->getDuration());
    if (!_reverse && maxDur > 0.0 && cur >= maxDur) {
        cur = maxDur;
        _timeCtx.setMapSeconds(cur);
        slotPause();
    } else if (_reverse && cur <= 0.0) {
        cur = 0.0;
        _timeCtx.setMapSeconds(cur);
        slotPause();
    }
    emit signalTimeChanged(cur);
    update();
}

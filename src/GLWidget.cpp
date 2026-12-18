/*
 *  GLWidget.cpp
 *  RunParticles
 *
 *  Created by Doug Letterman on 2/23/13.
 *  Copyright 2013 Doug Letterman. All rights reserved.
 *
 */

#include "GLWidget.h"

#include <QMouseEvent>
#include <QSettings>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include "GLUtil.h"
#include "Settings.h"

static const int FRAME_INTERVAL_MS = 16;

GLWidget::GLWidget(QWidget *parent)
    : QOpenGLWidget(parent),
      _map(new Map(this)),
      _timer(new QTimer(this)),
      _dragging(false),
      _lockedLayerId(0)
{
    setWindowTitle("Map");
    setFocusPolicy(Qt::StrongFocus);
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
    _timeCtx.setPlaybackRate(newRate);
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
    MapPoint center((ul.x + lr.x) * 0.5, (ul.y + lr.y) * 0.5);

    double resX = spanX / std::max(1, width());
    double resY = spanY / std::max(1, height());
    double res = std::max(resX, resY);
    if (res > 0.0) {
        _viewCtx.setCenter(center);
        _viewCtx.setResolution(res);
    }
    update();
}

MapPoint
GLWidget::screenPointToMapPoint(const QPoint &pt) const
{
    double res = _viewCtx.getResolution();
    MapPoint center = _viewCtx.getCenter();
    double dx = (double(pt.x()) - double(width()) * 0.5) * res;
    double dy = (double(pt.y()) - double(height()) * 0.5) * res;
    return MapPoint(center.x + dx, center.y + dy);
}

void
GLWidget::slotPlay()
{
    _timeCtx.play();
    if (!_timer->isActive())
        _timer->start();
}

void
GLWidget::slotReverse()
{
    _timeCtx.reverse();
    if (!_timer->isActive())
        _timer->start();
}

void
GLWidget::slotPause()
{
    _timeCtx.pause();
    _timer->stop();
}

void
GLWidget::slotRewind()
{
    _timeCtx.rewind();
    emit signalTimeChanged(_timeCtx.getMapSeconds());
    update();
}

void
GLWidget::slotTogglePlayPause()
{
    if (_timeCtx.isPlaying())
        slotPause();
    else
        slotPlay();
}

void
GLWidget::slotSelectLayers(const QList<LayerId> &layerIds)
{
    _viewCtx.setSelectedLayers(layerIds);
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
    MapPoint center((combined.upperLeft.x + combined.lowerRight.x) * 0.5,
                    (combined.upperLeft.y + combined.lowerRight.y) * 0.5);

    double resX = spanX / std::max(1, width());
    double resY = spanY / std::max(1, height());
    double res = std::max(resX, resY);
    if (res > 0.0) {
        _viewCtx.setCenter(center);
        _viewCtx.setResolution(res);
    }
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
    _viewCtx.setViewportSize(width, height, devicePixelRatioF());
}

void
GLWidget::paintGL()
{
    if (_lockedLayerId != 0) {
        Layer *locked = _map->getLayer(_lockedLayerId);
        if (locked) {
            _viewCtx.setCenter(locked->position());
        }
    }

    QOpenGLFunctions_4_1_Core *f = GLUtil::gl();
    Settings settings;
    Vec4f bg = settings.getBackgroundColor();
    f->glClearColor(bg.x, bg.y, bg.z, 1.0f);

    QSettings tileQs;
    QString tileProv = tileQs.value("tiles/providerId", "osm_dark").toString();
    if (tileProv == "none_white") {
        f->glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    } else if (tileProv == "none_black") {
        f->glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    }
    f->glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    _map->draw(_viewCtx, _timeCtx);

    const BoundingBox &curBounds = _viewCtx.getBoundingBox();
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
            double res = _viewCtx.getResolution();
            MapPoint c = _viewCtx.getCenter();
            c.x -= double(delta.x()) * res;
            c.y += double(delta.y()) * res;
            _viewCtx.setCenter(c);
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
            MapPoint mapPoint = screenPointToMapPoint(
                QPoint(int(event->position().x()),
                       height() - int(event->position().y())));
            _map->onMapClicked(mapPoint, _viewCtx);
        }
    }
}

void
GLWidget::wheelEvent(QWheelEvent *event)
{
    double numDegrees = double(event->angleDelta().y()) / 8.0;
    double factor = std::pow(0.99, numDegrees);
    double oldRes = _viewCtx.getResolution();
    double newRes = std::clamp(oldRes * factor, 0.25, 50000.0);
    if (newRes != oldRes) {
        QPoint cursorPt(int(event->position().x()),
                        height() - int(event->position().y()));
        MapPoint before = screenPointToMapPoint(cursorPt);
        _viewCtx.setResolution(newRes);
        MapPoint after = screenPointToMapPoint(cursorPt);
        MapPoint c = _viewCtx.getCenter();
        c.x += (before.x - after.x);
        c.y += (before.y - after.y);
        _viewCtx.setCenter(c);
        update();
    }
}

void
GLWidget::_onTimeout()
{
    _timeCtx.update();
    double cur = _timeCtx.getMapSeconds();
    double maxDur = double(_map->getDuration());
    if (_timeCtx.isPlaying() && maxDur > 0.0 && cur >= maxDur) {
        cur = maxDur;
        _timeCtx.setMapSeconds(cur);
        slotPause();
    } else if (!_timeCtx.isPlaying() && cur <= 0.0) {
        cur = 0.0;
        _timeCtx.setMapSeconds(cur);
        slotPause();
    }
    emit signalTimeChanged(cur);
    update();
}

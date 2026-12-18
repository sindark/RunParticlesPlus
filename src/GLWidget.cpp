#include "GLWidget.h"

#include <QMouseEvent>
#include <QSettings>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

#include "GLUtil.h"
#include "Settings.h"

GLWidget::GLWidget(QWidget *parent)
    : QOpenGLWidget(parent),
      _map(new Map(this)),
      _playbackTimer(new QTimer(this)),
      _playState(PLAY_PAUSED),
      _playbackRate(60.0),
      _isPanning(false),
      _lockedLayerId(0),
      _hasPendingFrameBox(false)
{
    setWindowTitle("Map");
    setMinimumSize(320, 240);
    resize(800, 600);

    _playbackTimer->setInterval(16);
    connect(_playbackTimer, &QTimer::timeout, this, &GLWidget::_onPlaybackTimer);
    connect(_map, &Map::layerUpdated, this, QOverload<>::of(&GLWidget::update));
}

GLWidget::~GLWidget()
{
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
GLWidget::resizeGL(int w, int h)
{
    _viewCtx.setViewportSize(w, h, devicePixelRatioF());
    if (_hasPendingFrameBox) {
        _hasPendingFrameBox = false;
        frameLonLatBox(_pendingFrameBox);
    }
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
    ColorA bg = settings.getBackgroundColor();
    f->glClearColor(bg.r, bg.g, bg.b, 1.0f);

    QSettings tileQs;
    QString tileProv = tileQs.value("tiles/providerId", "osm_dark").toString();
    if (tileProv == "none_white") {
        GLUtil::gl()->glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
    } else if (tileProv == "none_black") {
        GLUtil::gl()->glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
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

    if (width() <= 0 || height() <= 0) {
        _pendingFrameBox = box;
        _hasPendingFrameBox = true;
        return;
    }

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

void
GLWidget::setPlaybackRate(double rate)
{
    _playbackRate = rate;
}

void
GLWidget::setMapSeconds(double seconds)
{
    _timeCtx.setMapSeconds(seconds);
    emit signalTimeChanged(_timeCtx.getMapSeconds());
    update();
}

void
GLWidget::slotPlay()
{
    _playState = PLAY_FORWARD;
    _frameTimer.restart();
    if (!_playbackTimer->isActive())
        _playbackTimer->start();
}

void
GLWidget::slotReverse()
{
    _playState = PLAY_REVERSE;
    _frameTimer.restart();
    if (!_playbackTimer->isActive())
        _playbackTimer->start();
}

void
GLWidget::slotPause()
{
    _playState = PLAY_PAUSED;
    _playbackTimer->stop();
}

void
GLWidget::slotRewind()
{
    _timeCtx.setMapSeconds(0.0);
    emit signalTimeChanged(0.0);
    update();
}

void
GLWidget::slotTogglePlayPause()
{
    if (_playState == PLAY_PAUSED)
        slotPlay();
    else
        slotPause();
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
GLWidget::slotSelectLayers(const QList<LayerId> &layerIds)
{
    _viewCtx.setSelectedLayers(layerIds);
    update();
}

void
GLWidget::slotLockViewToLayer(LayerId layerId)
{
    _lockedLayerId = layerId;
    update();
}

void
GLWidget::_onPlaybackTimer()
{
    if (_playState == PLAY_PAUSED)
        return;

    double dt = double(_frameTimer.restart()) / 1000.0;
    double cur = _timeCtx.getMapSeconds();
    double maxDur = double(_map->getDuration());

    if (_playState == PLAY_FORWARD) {
        cur += dt * _playbackRate;
        if (maxDur > 0.0 && cur >= maxDur) {
            cur = maxDur;
            slotPause();
        }
    } else if (_playState == PLAY_REVERSE) {
        cur -= dt * _playbackRate;
        if (cur <= 0.0) {
            cur = 0.0;
            slotPause();
        }
    }

    _timeCtx.setMapSeconds(cur);
    emit signalTimeChanged(cur);
    update();
}

MapPoint
GLWidget::screenPointToMapPoint(const QPoint &screenPt) const
{
    double res = _viewCtx.getResolution();
    MapPoint center = _viewCtx.getCenter();
    double dx = (double(screenPt.x()) - double(width()) * 0.5) * res;
    double dy = (double(screenPt.y()) - double(height()) * 0.5) * res;
    return MapPoint(center.x + dx, center.y + dy);
}

void
GLWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        _isPanning = true;
        _lastMousePos = event->pos();
    }
}

void
GLWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (_isPanning) {
        QPoint delta = event->pos() - _lastMousePos;
        _lastMousePos = event->pos();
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
        _isPanning = false;
        MapPoint mapPoint = screenPointToMapPoint(QPoint(event->position().x(),
                                                         height() - event->position().y()));
        Q_UNUSED(mapPoint);
    }
}

void
GLWidget::wheelEvent(QWheelEvent *event)
{
    double numDegrees = double(event->angleDelta().y()) / 8.0;
    double factor = std::pow(0.99, numDegrees);
    double newRes = std::clamp(_viewCtx.getResolution() * factor, 0.25, 50000.0);
    _viewCtx.setResolution(newRes);
    update();
}

#include "TrackLayer.h"

#include <QColor>
#include <QDebug>
#include <QMatrix4x4>
#include <QVector2D>
#include <QVector4D>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "GLUtil.h"
#include "Util.h"

const ColorA SelectedColor = ColorA(1., 1., 1., 1.);

TrackLayer::TrackLayer(Track *track) : Layer(),
    _track(track),
    _isSetup(false),
    _projected(false),
    _shader(new QOpenGLShaderProgram),
    _particleShader(new QOpenGLShaderProgram),
    _trackColor(1., 1., 1., 1.),
    _trackWidth(3.0),
    _colourConfig(TrackColourConfig::load()),
    _rawMetricsComputed(false),
    _pointDataDirty(false)
{
    if (_track && !_track->points.isEmpty()) {
        _startTime = QDateTime::fromSecsSinceEpoch(_track->points.first().time);
        _endTime = QDateTime::fromSecsSinceEpoch(_track->points.last().time);
    }
    _color = QColor::fromRgbF(_trackColor.r, _trackColor.g,
                              _trackColor.b, _trackColor.a);
}

TrackLayer::~TrackLayer()
{
    delete _shader;
    delete _particleShader;
    delete _track;
}

QString
TrackLayer::name() const
{
    if (_track)
        return _track->name;
    return QString();
}

void
TrackLayer::setName(const QString &name)
{
    if (_track) {
        _track->name = name;
        emit layerUpdated();
    }
}

QString
TrackLayer::sport() const
{
    if (_track)
        return _track->sport;
    return QString();
}

void
TrackLayer::setSport(const QString &sport)
{
    if (_track) {
        _track->sport = sport;
        emit layerUpdated();
    }
}

QString
TrackLayer::sourceFilePath() const
{
    if (_track)
        return _track->filePath;
    return QString();
}

QDateTime
TrackLayer::startTime() const
{
    return _startTime;
}

QDateTime
TrackLayer::endTime() const
{
    return _endTime;
}

PassMap
TrackLayer::passes() const
{
    PassMap passes;
    passes.insert(Pass_Track);
    passes.insert(Pass_Particles);
    return passes;
}

bool
TrackLayer::isProjected() const
{
    return _projected;
}

const RawTrackMetrics&
TrackLayer::rawMetrics()
{
    if (!_rawMetricsComputed) {
        _rawMetrics = TrackColourEngine::computeRawMetrics(_track, _colourConfig);
        _rawMetricsComputed = true;
    }
    return _rawMetrics;
}

void
TrackLayer::applyColourConfig(const TrackColourConfig &cfg,
                              const MetricPercentiles &pct)
{
    bool recomputeRaw =
        !_rawMetricsComputed ||
        (cfg.gapFilterEnabled != _colourConfig.gapFilterEnabled) ||
        (std::abs(cfg.gapThresholdMeters - _colourConfig.gapThresholdMeters) > 1e-4) ||
        (cfg.breakOnTrackSegment != _colourConfig.breakOnTrackSegment);

    _colourConfig = cfg;
    _percentiles = pct;
    if (recomputeRaw)
        _rawMetricsComputed = false;
    _pointDataDirty = true;
}

void
TrackLayer::project(const Projection &projection)
{
    if (!_track || _track->points.isEmpty()) {
        _projected = true;
        return;
    }

    _bbox = BoundingBox();
    _path_hi.clear();
    _path_md.clear();
    _path_lo.clear();
    _path_xlo.clear();

    time_t startTime = _track->points.first().time;
    MapPoint lastPt(std::numeric_limits<double>::infinity(),
                    std::numeric_limits<double>::infinity());

    for (const TrackPoint &pt : _track->points) {
        PathPoint newPt;
        newPt.pos = projection.toProjection(pt.pos);
        newPt.time = float(pt.time - startTime);
        _bbox.expandToInclude(newPt.pos);
        if (glm::length(newPt.pos - lastPt) < 4.)
            continue;
        lastPt = newPt.pos;
        _path_hi.push_back(newPt);
    }

_path_md = PathUtil::DouglasPeucker(_path_hi, 10.);
    _path_lo = PathUtil::DouglasPeucker(_path_md, 50.);
    _path_xlo = PathUtil::DouglasPeucker(_path_lo, 200.);
    _pointDataDirty = true;
    _projected = true;
}

void
TrackLayer::draw(uint pass, const ViewCtx &viewCtx, const TimeCtx &timeCtx)
{
    if (!_projected || !_visible || _path_hi.size() < 2)
        return;

    if (!_isSetup)
        _setup();

    if (_pointDataDirty) {
        _refreshPointDataBuffers();
        _pointDataDirty = false;
    }

    if (pass == Pass_Track) {
        QOpenGLFunctions_4_1_Core *f = GLUtil::gl();
        f->glEnable(GL_BLEND);
        f->glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        _shader->bind();
        bool selected = viewCtx.isSelected(id());
        ColorA col = selected ? SelectedColor : _trackColor;
        float thickness = selected ? _trackWidth * 2.0f : _trackWidth;
        bool usePointColor = !selected &&
            (_colourConfig.mode == TrackColourMode::BySpeed ||
             _colourConfig.mode == TrackColourMode::BySlope);

        QMatrix4x4 mvp = viewCtx.getProjection();
        MapPoint w2c = viewCtx.getWorldToCamera();
        mvp.translate(float(w2c.x), float(w2c.y), 0.f);

        _shader->setUniformValue("mvp", mvp);
        _shader->setUniformValue("uColor",
                                 QVector4D(col.r, col.g, col.b, col.a));
        _shader->setUniformValue("uUsePointColor", usePointColor ? 1 : 0);
        _shader->setUniformValue("THICKNESS", thickness);
        _shader->setUniformValue("MITER_LIMIT", 0.5f);
        _shader->setUniformValue("WIN_SCALE",
                                 QVector2D(viewCtx.getWindowWidth(),
                                           viewCtx.getWindowHeight()));
        _shader->setUniformValue("TIME_SECONDS", float(timeCtx.getTime()));
        _shader->setUniformValue("uGapFilterEnabled",
                                 _colourConfig.gapFilterEnabled ? 1 : 0);
        _shader->setUniformValue("uGapThresholdMeters",
                                 float(_colourConfig.gapThresholdMeters));

        PathMesh *mesh = &_vboHi;
        double res = viewCtx.getResolution();
        if (res > 200.)
            mesh = &_vboXLo;
        else if (res > 40.)
            mesh = &_vboLo;
        else if (res > 8.)
            mesh = &_vboMd;

        if (mesh->numIndices > 0) {
            mesh->vao.bind();
            f->glDrawElements(GL_LINES_ADJACENCY, mesh->numIndices,
                              GL_UNSIGNED_INT, nullptr);
            mesh->vao.release();
        }
        _shader->release();
    } else if (pass == Pass_Particles) {
        _drawParticle(viewCtx, timeCtx);
    }
}

BoundingBox
TrackLayer::getBoundingBox() const
{
    return _bbox;
}

MapPoint
TrackLayer::position() const
{
    if (_path_hi.empty())
        return MapPoint(0., 0.);
    return _path_hi.front().pos;
}

QColor
TrackLayer::color() const
{
    return _color;
}

void
TrackLayer::setTrackColor(const ColorA &color)
{
    _trackColor = color;
    _color = QColor::fromRgbF(color.r, color.g, color.b, color.a);
    emit layerUpdated();
}

ColorA
TrackLayer::getTrackColor() const
{
    return _trackColor;
}

void
TrackLayer::setTrackWidth(float width)
{
    _trackWidth = width;
    emit layerUpdated();
}

float
TrackLayer::getTrackWidth() const
{
    return _trackWidth;
}

const Track*
TrackLayer::getTrack() const
{
    return _track;
}

void
TrackLayer::_setup()
{
    Util::loadGLSLShader(QOpenGLShader::Vertex, ":track1.vert", _shader);
    Util::loadGLSLShader(QOpenGLShader::Geometry, ":track1.geom", _shader);
    Util::loadGLSLShader(QOpenGLShader::Fragment, ":track1.frag", _shader);
    if (!_shader->link())
        qWarning() << "Failed to link track shader:" << _shader->log();

    Util::loadGLSLShader(QOpenGLShader::Vertex, ":flat.vert", _particleShader);
    Util::loadGLSLShader(QOpenGLShader::Fragment, ":flat.frag", _particleShader);
    if (!_particleShader->link())
        qWarning() << "Failed to link particle shader:" << _particleShader->log();

    _makeVbo(_path_hi, _vboHi);
    _makeVbo(_path_md, _vboMd);
    _makeVbo(_path_lo, _vboLo);
    _makeVbo(_path_xlo, _vboXLo);

    _pointDataDirty = false;
    _isSetup = true;
}

QVector<QVector4D>
TrackLayer::_buildPointData(const Path &path)
{
    QVector<QVector4D> out;
    if (path.empty())
        return out;

    const RawTrackMetrics &m = rawMetrics();
    const int nRaw = m.relTime.size();
    out.reserve(int(path.size()));

    bool bySpeed = (_colourConfig.mode == TrackColourMode::BySpeed);
    bool bySlope = (_colourConfig.mode == TrackColourMode::BySlope);

    int prevRawIdx = 0;
    for (size_t i = 0; i < path.size(); ++i) {
        float t = path[i].time;
        int rawIdx = 0;
        if (nRaw > 0) {
            auto it = std::lower_bound(m.relTime.constBegin(),
                                       m.relTime.constEnd(), t);
            rawIdx = int(it - m.relTime.constBegin());
            if (rawIdx >= nRaw)
                rawIdx = nRaw - 1;
        }

        float maxStepMeters = 0.0f;
        if (i > 0 && nRaw > 0) {
            int startK = std::max(1, prevRawIdx + 1);
            int endK = std::min(rawIdx, nRaw - 1);
            for (int k = startK; k <= endK; ++k) {
                if (_colourConfig.breakOnTrackSegment && _track &&
                    k < _track->points.size() && _track->points[k].segmentBreak) {
                    maxStepMeters = std::max(maxStepMeters,
                                             float(_colourConfig.gapThresholdMeters + 1000.0));
                }
                maxStepMeters = std::max(maxStepMeters, m.stepDistMeters[k]);
            }
        }
        prevRawIdx = rawIdx;

        QColor col = _color;
        if (nRaw > 0 && (bySpeed || bySlope)) {
            double val = bySpeed ? double(m.speedKmh[rawIdx])
                                 : double(m.slopePct[rawIdx]);
            bool valid = bySpeed ? m.hasSpeed[rawIdx] : m.hasSlope[rawIdx];
            col = TrackColourEngine::colourForMetricValue(
                val, valid, _colourConfig, _percentiles, bySpeed);
        }

        out.append(QVector4D(float(col.redF()),
                             float(col.greenF()),
                             float(col.blueF()),
                             maxStepMeters));
    }

    return out;
}

void
TrackLayer::_makeVbo(const Path &path, PathMesh &mesh)
{
    if (path.size() < 2) {
        mesh.numIndices = 0;
        return;
    }

    std::vector<Vec3f> verts;
    verts.reserve(path.size());
    for (const PathPoint &pt : path)
        verts.push_back(Vec3f(float(pt.pos.x), float(pt.pos.y), pt.time));

    QVector<QVector4D> ptData = _buildPointData(path);

    std::vector<GLuint> indices;
    const GLuint count = GLuint(path.size());
    indices.reserve((count - 1) * 4);
    for (GLuint i = 0; i + 1 < count; ++i) {
        GLuint i0 = (i == 0) ? 0 : (i - 1);
        GLuint i1 = i;
        GLuint i2 = i + 1;
        GLuint i3 = (i + 2 < count) ? (i + 2) : (count - 1);
        indices.push_back(i0);
        indices.push_back(i1);
        indices.push_back(i2);
        indices.push_back(i3);
    }
    mesh.numIndices = int(indices.size());

    mesh.vao.create();
    mesh.vao.bind();

    mesh.vbo.create();
    mesh.vbo.bind();
    mesh.vbo.setUsagePattern(QOpenGLBuffer::StaticDraw);
    mesh.vbo.allocate(verts.data(), int(verts.size() * sizeof(Vec3f)));
    QOpenGLFunctions_4_1_Core *f = GLUtil::gl();
    f->glEnableVertexAttribArray(0);
    f->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vec3f), nullptr);

    mesh.pointData.create();
    mesh.pointData.bind();
    mesh.pointData.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    mesh.pointData.allocate(ptData.constData(), ptData.size() * int(sizeof(QVector4D)));
    f->glEnableVertexAttribArray(1);
    f->glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(QVector4D), nullptr);

    mesh.ebo.create();
    mesh.ebo.bind();
    mesh.ebo.setUsagePattern(QOpenGLBuffer::StaticDraw);
    mesh.ebo.allocate(indices.data(), int(indices.size() * sizeof(GLuint)));

    mesh.vao.release();
}

void
TrackLayer::_refreshPointDataBuffers()
{
    auto updateMesh = [this](const Path &path, PathMesh &mesh) {
        if (path.size() < 2 || !mesh.pointData.isCreated())
            return;
        QVector<QVector4D> ptData = _buildPointData(path);
        mesh.pointData.bind();
        mesh.pointData.allocate(ptData.constData(),
                                ptData.size() * int(sizeof(QVector4D)));
        mesh.pointData.release();
    };
    updateMesh(_path_hi, _vboHi);
    updateMesh(_path_md, _vboMd);
    updateMesh(_path_lo, _vboLo);
    updateMesh(_path_xlo, _vboXLo);
}

bool
TrackLayer::_hasGapInTimeSpan(float tStart, float tEnd) const
{
    if (!_colourConfig.gapFilterEnabled && !_colourConfig.breakOnTrackSegment)
        return false;
    if (!_rawMetricsComputed)
        return false;
    const auto &rt = _rawMetrics.relTime;
    if (rt.isEmpty())
        return false;
    auto it1 = std::lower_bound(rt.constBegin(), rt.constEnd(), tStart);
    auto it2 = std::lower_bound(rt.constBegin(), rt.constEnd(), tEnd);
    int i1 = std::min(int(it1 - rt.constBegin()), int(rt.size()) - 1);
    int i2 = std::min(int(it2 - rt.constBegin()), int(rt.size()) - 1);
    for (int k = i1 + 1; k <= i2; ++k) {
        if (_rawMetrics.isGap[k])
            return true;
    }
    return false;
}

bool
TrackLayer::_findTime(const Path &path,
                      float time,
                      Path::const_iterator *it) const
{
    if (path.empty() || time < path.front().time || time > path.back().time)
        return false;
    auto found = std::lower_bound(
        path.begin(), path.end(), time,
        [](const PathPoint &pt, float t) { return pt.time < t; });
    if (found == path.end())
        return false;
    if (found != path.begin() && found->time > time)
        --found;
    *it = found;
    return true;
}

void
TrackLayer::_drawParticle(const ViewCtx &viewCtx, const TimeCtx &timeCtx)
{
    float t = float(timeCtx.getTime());
    Path::const_iterator it;
    if (!_findTime(_path_hi, t, &it))
        return;

    auto nextIt = it + 1;
    if (nextIt == _path_hi.end())
        return;

    if (_hasGapInTimeSpan(it->time, nextIt->time))
        return;

    float span = nextIt->time - it->time;
    float frac = (span > 1e-5f) ? std::clamp((t - it->time) / span, 0.0f, 1.0f) : 0.0f;
    MapPoint pos = glm::mix(it->pos, nextIt->pos, double(frac));

    MapPoint w2c = viewCtx.getWorldToCamera();
    QMatrix4x4 mvp = viewCtx.getProjection();
    mvp.translate(float(w2c.x + pos.x), float(w2c.y + pos.y), 0.f);

    QVector4D pColor(1.f, 1.f, 1.f, 1.f);
    if (_colourConfig.mode == TrackColourMode::OneColourPerTrack)
        pColor = QVector4D(_trackColor.r, _trackColor.g, _trackColor.b, 1.f);

    _particleShader->bind();
    _particleShader->setUniformValue("mvp", mvp);
    _particleShader->setUniformValue("uColor", pColor);
    GLUtil::drawSolidCircle(Vec2f(0.f, 0.f),
                            float(viewCtx.getResolution() * 4.0), 16);
    _particleShader->release();
}

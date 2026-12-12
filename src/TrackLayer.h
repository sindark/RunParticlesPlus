#ifndef TRACKLAYER_H
#define TRACKLAYER_H

#include "Layer.h"
#include "PathUtil.h"
#include "TrackColourEngine.h"
#include "Types.h"
#include "ViewCtx.h"

#include <QOpenGLBuffer>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QVector>
#include <QVector4D>

#include <memory>

class TrackLayer : public Layer
{
public:

    enum {
        Pass_Track = PassLayer_Track,
        Pass_Particles,
        Pass_Count
    } TrackLayerPasses;

    TrackLayer(Track *track);

    virtual ~TrackLayer();

    QString name() const;

    void setName(const QString &name);

    QString sport() const;

    void setSport(const QString &sport);

    QString sourceFilePath() const;

    QDateTime startTime() const;

    QDateTime endTime() const;

    PassMap passes() const;

    bool isProjected() const;

    void project(const Projection&);

    void draw(uint pass, const ViewCtx&, const TimeCtx&);

    BoundingBox getBoundingBox() const;

    MapPoint position() const;

    QColor color() const;

    void setTrackColor(const ColorA &color);

    ColorA getTrackColor() const;

    void setTrackWidth(float width);

    float getTrackWidth() const;

    const Track* getTrack() const;

    void applyColourConfig(const TrackColourConfig &cfg,
                           const MetricPercentiles &pct);

    const RawTrackMetrics& rawMetrics();

protected:

    struct PathMesh {
        QOpenGLVertexArrayObject vao;
        QOpenGLBuffer vbo;
        QOpenGLBuffer pointData;
        QOpenGLBuffer ebo;
        int numIndices;
        PathMesh() :
            vbo(QOpenGLBuffer::VertexBuffer),
            pointData(QOpenGLBuffer::VertexBuffer),
            ebo(QOpenGLBuffer::IndexBuffer),
            numIndices(0) {}
    };

    void _setup();

    void _makeVbo(const Path &path, PathMesh &mesh);

    QVector<QVector4D> _buildPointData(const Path &path);

    void _refreshPointDataBuffers();

    bool _hasGapInTimeSpan(float tStart, float tEnd) const;

    void _drawParticle(const ViewCtx&, const TimeCtx&);

    bool _findTime(const Path &path,
                   float time,
                   Path::const_iterator *it) const;

    Track *_track;

    BoundingBox _bbox;

    Path _path_hi, _path_md, _path_lo, _path_xlo;

    PathMesh _vboHi, _vboMd, _vboLo, _vboXLo;

    bool _isSetup;

    bool _projected;

    QOpenGLShaderProgram *_shader;

    QOpenGLShaderProgram *_particleShader;

    QDateTime _startTime, _endTime;

    ColorA _trackColor;

    float _trackWidth;

    TrackColourConfig _colourConfig;

    MetricPercentiles _percentiles;

    RawTrackMetrics _rawMetrics;

    bool _rawMetricsComputed;

    bool _pointDataDirty;

};

typedef std::shared_ptr<TrackLayer> TrackLayerPtr;

#endif

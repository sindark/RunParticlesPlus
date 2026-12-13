/*
 *  Map.cpp
 *  RunParticles
 *
 *  Created by Doug Letterman on 2/18/13.
 *  Copyright 2013 Doug Letterman. All rights reserved.
 *
 */

#include "Map.h"
#include "GLUtil.h"
#include "TrackLayer.h"

#include <QOpenGLBuffer>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <QSettings>
#include <QVector2D>
#include <algorithm>
#include <vector>

#include "MapProjectorWorker.h"

Map::Map(QObject *parent)
: QObject(parent),
_projection(Projection()),
_duration(0)
{
    qRegisterMetaType<LayerPtr>("LayerPtr");
    _projector = new MapProjectorWorker(&_projection, this);
    connect(_projector, &MapProjectorWorker::signalReady,
            this, &Map::_onLayerProjected);
}

Map::~Map()
{
    _projector->cancel();
}

namespace {
    struct BatchVert {
        float ax, ay;
        float bx, by;
        float endFlag, side, timeEnd;
        float r, g, b;
    };

    QOpenGLShaderProgram *s_batchShader = nullptr;
    QOpenGLVertexArrayObject *s_batchVao = nullptr;
    QOpenGLBuffer *s_batchVbo = nullptr;
    QOpenGLBuffer *s_batchEbo = nullptr;
    std::vector<float> s_segEndTimes;
    MapPoint s_batchOrigin(0., 0.);
    uint64_t s_builtRev = 0;
    int s_builtLod = -1;
    int s_builtLayerCount = -1;

    void ensureBatchShader()
    {
        if (s_batchShader)
            return;
        static const char *vertSrc =
            "#version 410 core\n"
            "layout(location = 0) in vec2 aPosA;\n"
            "layout(location = 1) in vec2 aPosB;\n"
            "layout(location = 2) in vec3 aEndSideTime;\n"
            "layout(location = 3) in vec3 aColor;\n"
            "uniform mat4 uMvp;\n"
            "uniform vec2 uWinScale;\n"
            "out vec3 vColor;\n"
            "void main() {\n"
            "    vec4 cA = uMvp * vec4(aPosA, 0.0, 1.0);\n"
            "    vec4 cB = uMvp * vec4(aPosB, 0.0, 1.0);\n"
            "    vec2 sA = (cA.xy / cA.w) * uWinScale;\n"
            "    vec2 sB = (cB.xy / cB.w) * uWinScale;\n"
            "    vec2 dir = sB - sA;\n"
            "    float len2 = dot(dir, dir);\n"
            "    if (len2 < 0.000001) {\n"
            "        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);\n"
            "        vColor = aColor;\n"
            "        return;\n"
            "    }\n"
            "    vec2 u = dir * inversesqrt(len2);\n"
            "    vec2 n = vec2(-u.y, u.x);\n"
            "    vec2 base = (aEndSideTime.x > 0.5) ? sB : sA;\n"
            "    float endSign = (aEndSideTime.x > 0.5) ? 1.0 : -1.0;\n"
            "    vec2 pos = base + n * aEndSideTime.y + u * (endSign * 0.4 * abs(aEndSideTime.y));\n"
            "    gl_Position = vec4(pos / uWinScale, 0.0, 1.0);\n"
            "    vColor = aColor;\n"
            "}\n";
        static const char *fragSrc =
            "#version 410 core\n"
            "uniform float uLineAlpha;\n"
            "in vec3 vColor;\n"
            "out vec4 fragColor;\n"
            "void main() {\n"
            "    fragColor = vec4(vColor, 1.0) * uLineAlpha;\n"
            "}\n";

        s_batchShader = new QOpenGLShaderProgram();
        s_batchShader->addShaderFromSourceCode(QOpenGLShader::Vertex, vertSrc);
        s_batchShader->addShaderFromSourceCode(QOpenGLShader::Fragment, fragSrc);
        s_batchShader->link();

        s_batchVao = new QOpenGLVertexArrayObject();
        s_batchVao->create();
        s_batchVao->bind();

        s_batchVbo = new QOpenGLBuffer(QOpenGLBuffer::VertexBuffer);
        s_batchVbo->create();
        s_batchVbo->bind();
        s_batchVbo->setUsagePattern(QOpenGLBuffer::DynamicDraw);

        QOpenGLFunctions_4_1_Core *f = GLUtil::gl();
        const GLsizei stride = GLsizei(sizeof(BatchVert));
        f->glEnableVertexAttribArray(0);
        f->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, nullptr);
        f->glEnableVertexAttribArray(1);
        f->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                                 reinterpret_cast<const void*>(2 * sizeof(float)));
        f->glEnableVertexAttribArray(2);
        f->glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride,
                                 reinterpret_cast<const void*>(4 * sizeof(float)));
        f->glEnableVertexAttribArray(3);
        f->glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride,
                                 reinterpret_cast<const void*>(7 * sizeof(float)));

        s_batchEbo = new QOpenGLBuffer(QOpenGLBuffer::IndexBuffer);
        s_batchEbo->create();
        s_batchEbo->bind();
        s_batchEbo->setUsagePattern(QOpenGLBuffer::DynamicDraw);

        s_batchVao->release();
    }

    void rebuildMergedBatch(int lod, const LayerPtrList &layers)
    {
        ensureBatchShader();
        s_segEndTimes.clear();

        std::vector<TrackBatchSegment> segs;
        bool hasOrigin = false;
        for (const LayerPtr &layer : layers) {
            auto trk = std::dynamic_pointer_cast<TrackLayer>(layer);
            if (trk && trk->isProjected() && trk->visible()) {
                if (!hasOrigin) {
                    s_batchOrigin = trk->position();
                    hasOrigin = true;
                }
                trk->appendBatchSegments(lod, s_batchOrigin, segs);
            }
        }

        std::sort(segs.begin(), segs.end(),
                  [](const TrackBatchSegment &a, const TrackBatchSegment &b) {
                      return a.timeEnd < b.timeEnd;
                  });

        std::vector<BatchVert> verts;
        std::vector<GLuint> indices;
        verts.reserve(segs.size() * 4);
        indices.reserve(segs.size() * 6);
        s_segEndTimes.reserve(segs.size());

        for (size_t i = 0; i < segs.size(); ++i) {
            const TrackBatchSegment &s = segs[i];
            s_segEndTimes.push_back(s.timeEnd);
            GLuint base = GLuint(i * 4);
            verts.push_back({ s.ax, s.ay, s.bx, s.by, 0.f,  s.width, s.timeEnd, s.rA, s.gA, s.bA });
            verts.push_back({ s.ax, s.ay, s.bx, s.by, 0.f, -s.width, s.timeEnd, s.rA, s.gA, s.bA });
            verts.push_back({ s.ax, s.ay, s.bx, s.by, 1.f,  s.width, s.timeEnd, s.rB, s.gB, s.bB });
            verts.push_back({ s.ax, s.ay, s.bx, s.by, 1.f, -s.width, s.timeEnd, s.rB, s.gB, s.bB });
            indices.push_back(base + 0);
            indices.push_back(base + 1);
            indices.push_back(base + 2);
            indices.push_back(base + 2);
            indices.push_back(base + 1);
            indices.push_back(base + 3);
        }

        s_batchVao->bind();
        s_batchVbo->bind();
        s_batchVbo->allocate(verts.empty() ? nullptr : verts.data(),
                             int(verts.size() * sizeof(BatchVert)));
        s_batchEbo->bind();
        s_batchEbo->allocate(indices.empty() ? nullptr : indices.data(),
                             int(indices.size() * sizeof(GLuint)));
        s_batchVao->release();

        s_builtRev = TrackLayer::batchRevision();
        s_builtLod = lod;
        s_builtLayerCount = int(layers.size());
    }
}

void
Map::draw(const ViewCtx &viewCtx, const TimeCtx &timeCtx)
{
    for (uint pass : _passes) {
        if (pass == TrackLayer::Pass_UnselectedPath) {
            double res = viewCtx.getResolution();
            int lod = 0;
            if (res > 120.) lod = 3;
            else if (res > 20.) lod = 2;
            else if (res > 5.) lod = 1;

            if (!s_batchShader ||
                s_builtRev != TrackLayer::batchRevision() ||
                s_builtLod != lod ||
                s_builtLayerCount != int(_layers.size()))
            {
                rebuildMergedBatch(lod, _layers);
            }

            if (!s_segEndTimes.empty()) {
                float tNow = float(timeCtx.getMapSeconds());
                auto endIt = std::upper_bound(s_segEndTimes.begin(),
                                              s_segEndTimes.end(), tNow);
                int activeSegs = int(endIt - s_segEndTimes.begin());
                if (activeSegs > 0) {
                    QOpenGLFunctions_4_1_Core *f = GLUtil::gl();
                    f->glEnable(GL_BLEND);
                    f->glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

                    bool whiteBg = (QSettings().value("tiles/providerId", "osm_dark").toString() == "none_white");

                    QMatrix4x4 mvp = viewCtx.getProjection();
                    MapPoint w2c = viewCtx.getWorldToCamera() + s_batchOrigin;
                    mvp.translate(float(w2c.x), float(w2c.y), 0.f);

                    s_batchShader->bind();
                    s_batchShader->setUniformValue("uMvp", mvp);
                    s_batchShader->setUniformValue("uWinScale",
                                                   QVector2D(viewCtx.getViewportWidth(),
                                                             viewCtx.getViewportHeight()));
                    s_batchShader->setUniformValue("uLineAlpha", whiteBg ? 0.88f : 0.50f);

                    s_batchVao->bind();
                    f->glDrawElements(GL_TRIANGLES, activeSegs * 6,
                                      GL_UNSIGNED_INT, nullptr);
                    s_batchVao->release();
                    s_batchShader->release();
                }
            }
        } else if (pass == TrackLayer::Pass_Particles) {
            GLUtil::beginCircleBatch(viewCtx);
            for (const LayerPtr &layer : _layers) {
                if (layer)
                    layer->draw(pass, viewCtx, timeCtx);
            }
            GLUtil::endCircleBatch();
        } else {
            for (const LayerPtr &layer : _layers) {
                if (layer)
                    layer->draw(pass, viewCtx, timeCtx);
            }
        }
    }
}

bool
Map::addLayer(LayerPtr layer)
{
    _projector->project(layer);
    return true;
}

bool
Map::addLayer(Layer *layer)
{
    LayerPtr layerPtr(layer);
    _projector->project(layerPtr);
    return true;
}

QList<LayerPtr>
Map::addLayers(QList<Layer*> layers)
{
    QList<LayerPtr> layerPtrs;
    Layer *layer;
    foreach(layer, layers) {
        layerPtrs.append(LayerPtr(layer));
    }
    _projector->project(layerPtrs);
    return layerPtrs;
}

void
Map::removeLayers(const QList<LayerId> &layerIds)
{
    for (auto i=_layers.begin(); i != std::end(_layers); /* !! */) {
        if (layerIds.contains((*i)->id())) {
            if (_layerMap.find((*i)->id()) != _layerMap.end())
                _layerMap.erase(_layerMap.find((*i)->id()));
            (*i)->disconnect();
            i = _layers.erase(i);
        } else {
            ++i;
        }
    }
    emit(signalLayersRemoved(layerIds));
}

int
Map::getLayerCount() const
{
    return _layers.size();
}

Layer*
Map::getLayer(const LayerId id)
{
    if (_layerMap.find(id) != _layerMap.end())
        return _layerMap[id].get();
    return NULL;
}

LayerPtr
Map::getLayerPtr(const LayerId id)
{
    if (_layerMap.find(id) != _layerMap.end())
        return _layerMap[id];
    return LayerPtr();

}

LayerPtrList
Map::getLayers() const
{
    return _layers;
}

void
Map::clearLayers()
{
    LayerPtrList::iterator it;
    for (it = _layers.begin(); it != _layers.end(); it++) {
        (*it)->disconnect();
    }
    _passes.clear();
    _layers.clear();
    _layerMap.clear();
}

bool
Map::ready() const
{
    return (_projector->queue() <= 0);
}

bool
Map::onMapClicked(const MapPoint &pt, const ViewCtx &viewCtx) const
{
    double limit = pow(viewCtx.getResolution() * SELECTION_TOLERANCE_PIXELS, 2);
    LayerId closestId = 0;
    double closestDistance = 0.;
    bool found = false;
    LayerPtrList::const_iterator it;
    for (it = _layers.begin(); it != _layers.end(); it++) {
        if ((*it)->visible()) {
            MapPoint offset = pt - (*it)->position();
            double myDist = glm::dot(offset, offset);
            if (myDist < limit && (!found || myDist < closestDistance)) {
                closestDistance = myDist;
                closestId = (*it)->id();
                found = true;
            }
        }
    }
    if (found)
        emit(signalLayerClicked(closestId));
    return found;
}

void
Map::_onLayerProjected(LayerPtr layerPtr)
{
    _layers.push_back(layerPtr);
    std::pair<LayerId, LayerPtr> mypair(layerPtr->id(), layerPtr);
    _layerMap.insert(mypair);
    PassMap layerPasses = layerPtr->passes(); // FIXME (crash in RemoveLayersCommand undo)
    _passes.insert(layerPasses.begin(), layerPasses.end());
    _duration = (layerPtr->duration() > _duration) ? layerPtr->duration() : _duration;
    connect(layerPtr.get(), SIGNAL(layerUpdated()), SIGNAL(layerUpdated()));
    emit(signalLayerAdded(layerPtr->id()));
}

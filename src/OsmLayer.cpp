/*
 *  OsmLayer.cpp
 *  RunParticles
 *
 *  Created by Doug Letterman on 3/21/13.
 *  Copyright 2013 Doug Letterman. All rights reserved.
 *
 */

#include "OsmLayer.h"

#include <QDir>
#include <QFont>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QOpenGLBuffer>
#include <QOpenGLFunctions_4_1_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLTexture>
#include <QOpenGLVertexArrayObject>
#include <QPainter>
#include <QRect>
#include <QSettings>
#include <QUrl>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <set>

#include "GLUtil.h"
#include "OsmTileSource.h"
#include "Projection.h"
#include "Singleton.h"
#include "ViewCtx.h"

static const double EARTH_RADIUS_M = 6378137.0;
static const double EARTH_CIRCUMFERENCE_M = 2.0 * M_PI * EARTH_RADIUS_M;
static const double ORIGIN_SHIFT_M = EARTH_CIRCUMFERENCE_M / 2.0;

// Maximum cached tile textures kept in memory
static const int MAX_CACHED_TILES = 384;

namespace {

class TextureShader
{
public:
    QOpenGLShaderProgram *program = nullptr;
    int mvpUniform = -1;
    int alphaUniform = -1;
    int colorModeUniform = -1;
    int brightnessUniform = -1;
    int texUniform = -1;

    static TextureShader* instance()
    {
        static TextureShader *s_inst = new TextureShader();
        return s_inst;
    }

    bool ensureInit()
    {
        if (program)
            return true;
        program = new QOpenGLShaderProgram();
        if (!program->addShaderFromSourceFile(QOpenGLShader::Vertex, ":/osmTile.vert")) {
            qWarning() << "OsmLayer: failed to compile osmTile.vert:" << program->log();
            delete program;
            program = nullptr;
            return false;
        }
        if (!program->addShaderFromSourceFile(QOpenGLShader::Fragment, ":/osmTile.frag")) {
            qWarning() << "OsmLayer: failed to compile osmTile.frag:" << program->log();
            delete program;
            program = nullptr;
            return false;
        }
        program->bindAttributeLocation("aPos", 0);
        program->bindAttributeLocation("aTexCoord", 1);
        if (!program->link()) {
            qWarning() << "OsmLayer: failed to link osmTile shader:" << program->log();
            delete program;
            program = nullptr;
            return false;
        }
        mvpUniform = program->uniformLocation("uMvp");
        alphaUniform = program->uniformLocation("uAlpha");
        colorModeUniform = program->uniformLocation("uColorMode");
        brightnessUniform = program->uniformLocation("uBrightness");
        texUniform = program->uniformLocation("uTex");
        return true;
    }
};

class TileQuad
{
public:
    QOpenGLVertexArrayObject *vao = nullptr;
    QOpenGLBuffer *vbo = nullptr;

    static TileQuad* instance()
    {
        static TileQuad *s_inst = new TileQuad();
        return s_inst;
    }

    void draw()
    {
        if (!vao) {
            vao = new QOpenGLVertexArrayObject();
            vbo = new QOpenGLBuffer(QOpenGLBuffer::VertexBuffer);
            vao->create();
            vao->bind();
            vbo->create();
            vbo->bind();
            static const float verts[] = {
                // pos (x, y), texCoord (u, v)
                0.0f, 0.0f,  0.0f, 1.0f,
                1.0f, 0.0f,  1.0f, 1.0f,
                0.0f, 1.0f,  0.0f, 0.0f,
                1.0f, 1.0f,  1.0f, 0.0f
            };
            vbo->allocate(verts, sizeof(verts));
            QOpenGLFunctions_4_1_Core *f = GLUtil::gl();
            f->glEnableVertexAttribArray(0);
            f->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
            f->glEnableVertexAttribArray(1);
            f->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                                     reinterpret_cast<void*>(2 * sizeof(float)));
            vao->release();
            vbo->release();
        }
        vao->bind();
        GLUtil::gl()->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        vao->release();
    }
};

} // namespace

class OsmLayer::TileTexture
{
public:
    explicit TileTexture(const QImage &img)
    {
        _tex = new QOpenGLTexture(img.convertToFormat(QImage::Format_RGBA8888));
        _tex->setMinMagFilters(QOpenGLTexture::LinearMipMapLinear, QOpenGLTexture::Linear);
        _tex->setWrapMode(QOpenGLTexture::ClampToEdge);
    }

    ~TileTexture()
    {
        delete _tex;
    }

    void draw(const QMatrix4x4 &mvp, float alpha, int colorMode, float brightness)
    {
        TextureShader *sh = TextureShader::instance();
        if (!sh->ensureInit())
            return;
        QOpenGLFunctions_4_1_Core *f = GLUtil::gl();
        sh->program->bind();
        sh->program->setUniformValue(sh->mvpUniform, mvp);
        sh->program->setUniformValue(sh->alphaUniform, alpha);
        sh->program->setUniformValue(sh->colorModeUniform, colorMode);
        sh->program->setUniformValue(sh->brightnessUniform, brightness);
        sh->program->setUniformValue(sh->texUniform, 0);
        f->glActiveTexture(GL_TEXTURE0);
        _tex->bind();
        TileQuad::instance()->draw();
        _tex->release();
        sh->program->release();
    }

private:
    QOpenGLTexture *_tex = nullptr;
};

OsmLayer::Tile::Tile(int zoom, int x, int y,
                     const MapPoint &ul, const MapPoint &lr)
    : _zoom(zoom),
      _x(x),
      _y(y),
      _upperLeft(ul),
      _lowerRight(lr),
      _texture(nullptr),
      _hasImage(false),
      _failed(false),
      _lastUsedFrame(0)
{
}

OsmLayer::Tile::~Tile()
{
    delete _texture;
    _texture = nullptr;
}

void
OsmLayer::Tile::setImage(const QImage &img)
{
    _image = img;
    _hasImage = !img.isNull();
    _failed = img.isNull();
}

void
OsmLayer::Tile::draw(const ViewCtx &viewCtx, int colorMode, float brightness, quint64 frameId)
{
    _lastUsedFrame = frameId;
    if (!_texture && _hasImage) {
        _texture = new TileTexture(_image);
        _image = QImage(); // free CPU image once uploaded to GPU
    }
    if (!_texture)
        return;

    MapPoint w2c = viewCtx.getWorldToCamera();
    double w = std::abs(_lowerRight.x - _upperLeft.x);
    double h = std::abs(_upperLeft.y - _lowerRight.y);
    QMatrix4x4 mvp = viewCtx.getProjection();
    mvp.translate(float(w2c.x + _upperLeft.x), float(w2c.y + _lowerRight.y), 0.f);
    mvp.scale(float(w), float(h), 1.f);
    _texture->draw(mvp, 1.0f, colorMode, brightness);
}

OsmLayer::OsmLayer()
    : Layer("Basemap"),
      _colorModeOverride(-1),
      _brightness(1.0f),
      _generation(1),
      _frameCounter(0),
      _labelTexture(nullptr)
{
    _tileSource = new OsmTileSource(this);
    connect(_tileSource, &OsmTileSource::tileReady,
            this, &OsmLayer::_onTileReady);
    connect(_tileSource, &OsmTileSource::tileFailed,
            this, &OsmLayer::_onTileFailed);

    QSettings qs;
    QString providerId = qs.value("tiles/providerId", "osm_dark").toString();
    QString customUrl = qs.value("tiles/customUrl", "").toString();
    QString apiKey = qs.value("tiles/apiKey", "").toString();
    _colorModeOverride = qs.value("tiles/colorModeOverride", -1).toInt();
    _brightness = qs.value("tiles/brightness", 1.0f).toFloat();

    if (providerId == "none_black" || providerId == "none_white")
        providerId = "osm_dark";

    setProvider(providerId, customUrl, apiKey);
}

OsmLayer::~OsmLayer()
{
    _clearTiles();
    delete _labelTexture;
    _labelTexture = nullptr;
}

void
OsmLayer::setProvider(const QString &providerId,
                      const QString &customUrl,
                      const QString &apiKey)
{
    TileProvider p = OsmTileSource::providerById(providerId);
    if (providerId == "custom" && !customUrl.trimmed().isEmpty()) {
        p.urlTemplate = customUrl.trimmed();
    }
    if (_provider.id == p.id &&
        _provider.urlTemplate == p.urlTemplate &&
        _apiKey == apiKey)
    {
        return;
    }

    _provider = p;
    _apiKey = apiKey;
    ++_generation;
    _clearTiles();
    _tileSource->setProvider(_provider, _apiKey);
    setName(QString("Basemap: %1").arg(_provider.name));

    delete _labelTexture;
    _labelTexture = nullptr;
    _initLabelTexture();

    emit layerChanged();
}

void
OsmLayer::setColorModeOverride(int mode)
{
    _colorModeOverride = mode;
    emit layerChanged();
}

void
OsmLayer::setBrightness(float brightness)
{
    _brightness = std::clamp(brightness, 0.1f, 1.0f);
    emit layerChanged();
}

void
OsmLayer::draw(const ViewCtx &viewCtx, const TimeCtx &timeCtx)
{
    Q_UNUSED(timeCtx);
    if (!visible())
        return;

    ++_frameCounter;

    const BoundingBox bbox = viewCtx.getBoundingBox();
    if (!bbox.valid())
        return;

    // Choose Web Mercator zoom level matching screen resolution
    double res = std::max(0.01, viewCtx.getResolution());
    double targetZoomF = std::log2(EARTH_CIRCUMFERENCE_M / (256.0 * res));
    int zoom = std::clamp(int(std::round(targetZoomF)), 0, _provider.maxZoom);

    int numTiles = 1 << zoom;
    double tileMeters = EARTH_CIRCUMFERENCE_M / double(numTiles);

    int minX = int(std::floor((bbox.upperLeft.x + ORIGIN_SHIFT_M) / tileMeters));
    int maxX = int(std::floor((bbox.lowerRight.x + ORIGIN_SHIFT_M) / tileMeters));
    int minY = int(std::floor((ORIGIN_SHIFT_M - bbox.upperLeft.y) / tileMeters));
    int maxY = int(std::floor((ORIGIN_SHIFT_M - bbox.lowerRight.y) / tileMeters));

    minY = std::clamp(minY, 0, numTiles - 1);
    maxY = std::clamp(maxY, 0, numTiles - 1);

    int colorMode = (_colorModeOverride >= 0) ? _colorModeOverride : _provider.defaultColorMode;

    // Keep track of missing tiles to request after drawing
    QList<TileKey> toRequest;

    for (int ty = minY; ty <= maxY; ++ty) {
        for (int txRaw = minX; txRaw <= maxX; ++txRaw) {
            int tx = ((txRaw % numTiles) + numTiles) % numTiles;
            double worldLeft  = -ORIGIN_SHIFT_M + double(txRaw) * tileMeters;
            double worldRight = worldLeft + tileMeters;
            double worldTop   = ORIGIN_SHIFT_M - double(ty) * tileMeters;
            double worldBot   = worldTop - tileMeters;

            TileKey key{zoom, tx, ty};
            auto it = _tiles.find(key);
            if (it != _tiles.end() && it->second->ready()) {
                // Draw at unwrapped world coordinates so dateline wrap works
                Tile tCopy(zoom, tx, ty, MapPoint(worldLeft, worldTop), MapPoint(worldRight, worldBot));
                Q_UNUSED(tCopy);
                it->second->setBounds(MapPoint(worldLeft, worldTop), MapPoint(worldRight, worldBot));
                it->second->draw(viewCtx, colorMode, _brightness, _frameCounter);
            } else {
                // Fallback: draw parent tile if cached while loading
                for (int pz = zoom - 1; pz >= std::max(0, zoom - 4); --pz) {
                    int shift = zoom - pz;
                    int px = tx >> shift;
                    int py = ty >> shift;
                    TileKey pKey{pz, px, py};
                    auto pit = _tiles.find(pKey);
                    if (pit != _tiles.end() && pit->second->ready()) {
                        double pMeters = EARTH_CIRCUMFERENCE_M / double(1 << pz);
                        int pWrapOffset = txRaw - tx;
                        double pLeft = -ORIGIN_SHIFT_M + double(px + (pWrapOffset >> shift)) * pMeters;
                        double pTop  = ORIGIN_SHIFT_M - double(py) * pMeters;
                        pit->second->setBounds(MapPoint(pLeft, pTop),
                                               MapPoint(pLeft + pMeters, pTop - pMeters));
                        pit->second->draw(viewCtx, colorMode, _brightness, _frameCounter);
                        break;
                    }
                }
                if (it == _tiles.end() && !_pending.count(key) && !_failed.count(key)) {
                    toRequest.append(key);
                }
            }
        }
    }

    for (const TileKey &k : toRequest) {
        _pending.insert(k);
        _tileSource->requestTile(k.zoom, k.x, k.y, _generation);
    }

    _pruneCache();
    _drawLabel(viewCtx);
}

BoundingBox
OsmLayer::getBoundingBox() const
{
    return BoundingBox(MapPoint(-ORIGIN_SHIFT_M, ORIGIN_SHIFT_M),
                       MapPoint(ORIGIN_SHIFT_M, -ORIGIN_SHIFT_M));
}

bool
OsmLayer::ready() const
{
    return true;
}

MapPoint
OsmLayer::position() const
{
    return MapPoint(0.0, 0.0);
}

void
OsmLayer::_onTileReady(int zoom, int x, int y, quint64 generation, const QImage &image)
{
    if (generation != _generation)
        return;
    TileKey key{zoom, x, y};
    _pending.erase(key);

    if (image.isNull()) {
        _failed.insert(key);
        return;
    }

    int numTiles = 1 << zoom;
    double tileMeters = EARTH_CIRCUMFERENCE_M / double(numTiles);
    double left = -ORIGIN_SHIFT_M + double(x) * tileMeters;
    double top  = ORIGIN_SHIFT_M - double(y) * tileMeters;

    auto tile = std::make_shared<Tile>(zoom, x, y,
                                       MapPoint(left, top),
                                       MapPoint(left + tileMeters, top - tileMeters));
    tile->setImage(image);
    _tiles[key] = tile;

    emit layerChanged();
}

void
OsmLayer::_onTileFailed(int zoom, int x, int y, quint64 generation)
{
    if (generation != _generation)
        return;
    TileKey key{zoom, x, y};
    _pending.erase(key);
    _failed.insert(key);
}

void
OsmLayer::_pruneCache()
{
    if (int(_tiles.size()) <= MAX_CACHED_TILES)
        return;

    std::vector<std::pair<quint64, TileKey>> lru;
    lru.reserve(_tiles.size());
    for (const auto &kv : _tiles) {
        lru.emplace_back(kv.second->lastUsedFrame(), kv.first);
    }
    std::sort(lru.begin(), lru.end(),
              [](const auto &a, const auto &b) { return a.first < b.first; });

    int removeCount = int(_tiles.size()) - MAX_CACHED_TILES;
    for (int i = 0; i < removeCount; ++i) {
        _tiles.erase(lru[i].second);
    }
}

void
OsmLayer::_clearTiles()
{
    _tiles.clear();
    _pending.clear();
    _failed.clear();
}

void
OsmLayer::_initLabelTexture()
{
    if (_provider.attribution.isEmpty())
        return;

    QFont font("Helvetica", 11);
    QFontMetrics fm(font);
    QRect textRect = fm.boundingRect(_provider.attribution);
    int w = std::max(16, textRect.width() + 14);
    int h = std::max(16, textRect.height() + 8);
    _labelSize = QSize(w, h);

    QImage img(w, h, QImage::Format_RGBA8888);
    img.fill(QColor(0, 0, 0, 140));
    QPainter p(&img);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setFont(font);
    p.setPen(QColor(240, 240, 240, 235));
    p.drawText(QRect(0, 0, w, h), Qt::AlignCenter, _provider.attribution);
    p.end();

    _labelTexture = new TileTexture(img);
}

void
OsmLayer::_drawLabel(const ViewCtx &viewCtx)
{
    if (!_labelTexture)
        return;
    double res = viewCtx.getResolution();
    double textScale = _labelSize.width() / 10000. * res;
    QMatrix4x4 mvp = viewCtx.getProjection();
    double halfW = 0.5 * double(viewCtx.getViewportWidth()) * res;
    double halfH = 0.5 * double(viewCtx.getViewportHeight()) * res;
    mvp.translate(float(-halfW + res * 10.0), float(-halfH + res * 8.0), 0.f);
    mvp.scale(float(_labelSize.width() * textScale),
              float(_labelSize.height() * textScale), 1.f);
    int colorMode = (_colorModeOverride >= 0) ? _colorModeOverride : _provider.defaultColorMode;
    _labelTexture->draw(mvp, 1.0f, colorMode, 1.0f);
}

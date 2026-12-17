#include "GLUtil.h"
#include "ViewCtx.h"
#include "Util.h"

#include <QDebug>
#include <QImage>
#include <QOpenGLBuffer>
#include <QOpenGLContext>
#include <QOpenGLShaderProgram>
#include <QOpenGLTexture>
#include <QOpenGLVertexArrayObject>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QSettings>

#include <cmath>
#include <vector>

namespace {

const int CircleSegments = 48;

struct Shapes
{
    QOpenGLVertexArrayObject quadVao;
    QOpenGLBuffer quadVbo;
    QOpenGLVertexArrayObject circleVao;
    QOpenGLBuffer circleVbo;
    QOpenGLShaderProgram flatShader;
    QOpenGLContext *context = nullptr;
};

Shapes&
shapes()
{
    static Shapes *sPtr = new Shapes();
    Shapes &s = *sPtr;
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    if (s.context == ctx)
        return s;
    s.context = ctx;
    QOpenGLFunctions_4_1_Core *f = GLUtil::gl();

    const GLfloat quad[] = {
        0.f, 1.f,  0.f, 0.f,
        0.f, 0.f,  0.f, 1.f,
        1.f, 1.f,  1.f, 0.f,
        1.f, 0.f,  1.f, 1.f,
    };
    s.quadVao.destroy();
    s.quadVao.create();
    s.quadVao.bind();
    s.quadVbo.destroy();
    s.quadVbo.create();
    s.quadVbo.bind();
    s.quadVbo.allocate(quad, sizeof(quad));
    f->glEnableVertexAttribArray(0);
    f->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4*sizeof(GLfloat),
                             nullptr);
    f->glEnableVertexAttribArray(1);
    f->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4*sizeof(GLfloat),
                             reinterpret_cast<void*>(2*sizeof(GLfloat)));
    s.quadVao.release();

    std::vector<GLfloat> circle;
    circle.push_back(0.f);
    circle.push_back(0.f);
    for (int i = 0; i <= CircleSegments; i++) {
        double a = 2. * M_PI * i / CircleSegments;
        circle.push_back(GLfloat(std::cos(a)));
        circle.push_back(GLfloat(std::sin(a)));
    }
    s.circleVao.destroy();
    s.circleVao.create();
    s.circleVao.bind();
    s.circleVbo.destroy();
    s.circleVbo.create();
    s.circleVbo.bind();
    s.circleVbo.allocate(circle.data(), int(circle.size() * sizeof(GLfloat)));
    f->glEnableVertexAttribArray(0);
    f->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    s.circleVao.release();

    s.flatShader.removeAllShaders();
    Util::loadGLSLShader(QOpenGLShader::Vertex, ":flat.vert", &s.flatShader);
    Util::loadGLSLShader(QOpenGLShader::Fragment, ":flat.frag", &s.flatShader);
    if (!s.flatShader.link())
        qWarning() << "Failed to link flat shader program";
    return s;
}

QOpenGLTexture* createUnionFlowBikeTexture()
{
    QImage img(128, 128, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Rear and front wheels (facing right)
    auto drawWheel = [&](QPointF c, qreal r) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor("#0F172A"), 7.0, Qt::SolidLine, Qt::RoundCap));
        p.drawEllipse(c, r, r);
        p.setPen(QPen(QColor("#E2E8F0"), 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawEllipse(c, r - 2.2, r - 2.2);
        p.setPen(QPen(QColor("#CBD5E1"), 1.2));
        for (int i = 0; i < 6; ++i) {
            double a = i * M_PI / 6.0;
            p.drawLine(QPointF(c.x() + (r - 3) * std::cos(a), c.y() + (r - 3) * std::sin(a)),
                       QPointF(c.x() - (r - 3) * std::cos(a), c.y() - (r - 3) * std::sin(a)));
        }
        p.setBrush(QColor("#94A3B8"));
        p.setPen(Qt::NoPen);
        p.drawEllipse(c, 3.0, 3.0);
    };

    const QPointF rearHub(29.0, 93.0);
    const QPointF frontHub(99.0, 93.0);
    drawWheel(rearHub, 21.0);
    drawWheel(frontHub, 21.0);

    // Rear rack & orange pannier (signature Union Flow accessory)
    p.setPen(QPen(QColor("#CBD5E1"), 2.5, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(18.0, 62.0), QPointF(44.0, 62.0));
    p.drawLine(QPointF(44.0, 62.0), rearHub);

    p.setBrush(QColor("#EA580C"));
    p.setPen(QPen(QColor("#7C2D12"), 2.0));
    p.drawRoundedRect(QRectF(12.0, 63.0, 24.0, 24.0), 4.0, 4.0);
    p.setBrush(QColor("#FB923C"));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(13.5, 64.5, 21.0, 7.0), 2.5, 2.5);
    // Reflective strip on pannier
    p.setBrush(QColor("#F8FAFC"));
    p.drawRect(QRectF(15.0, 78.0, 3.5, 6.0));

    // Cobalt-blue step-through Dutch frame (with subtle light rim so it reads on dark maps)
    const QPointF bb(54.0, 91.0);
    const QPointF seatTop(42.0, 47.0);
    const QPointF headTop(86.0, 46.0);
    const QPointF headBot(89.0, 58.0);

    auto drawTube = [&](const QPointF &a, const QPointF &b, qreal w) {
        p.setPen(QPen(QColor("#93C5FD"), w + 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
        p.setPen(QPen(QColor("#1D4ED8"), w, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
    };

    // Rear triangle + seat tube + front fork
    drawTube(rearHub, bb, 4.0);
    drawTube(rearHub, QPointF(45.5, 58.0), 3.6);
    drawTube(bb, seatTop, 5.2);
    drawTube(headTop, frontHub, 4.8);

    // Step-through double curved downtubes
    QPainterPath lowTube;
    lowTube.moveTo(headBot);
    lowTube.quadTo(QPointF(71.0, 88.0), bb);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#93C5FD"), 6.6, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(lowTube);
    p.setPen(QPen(QColor("#1D4ED8"), 4.6, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(lowTube);

    QPainterPath midTube;
    midTube.moveTo(headTop);
    midTube.quadTo(QPointF(66.0, 72.0), QPointF(48.0, 72.0));
    p.setPen(QPen(QColor("#93C5FD"), 5.8, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(midTube);
    p.setPen(QPen(QColor("#2563EB"), 3.8, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(midTube);

    // Black enclosed Dutch chaincase
    p.setBrush(QColor("#111827"));
    p.setPen(QPen(QColor("#94A3B8"), 1.5));
    QPainterPath chaincase;
    chaincase.moveTo(27.0, 89.0);
    chaincase.lineTo(54.0, 85.0);
    chaincase.arcTo(QRectF(48.0, 85.0, 12.0, 12.0), 90, -180);
    chaincase.lineTo(27.0, 96.0);
    chaincase.arcTo(QRectF(24.0, 89.0, 6.0, 7.0), -90, -180);
    p.drawPath(chaincase);

    // Silver front porteur rack
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#E2E8F0"), 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(88.0, 56.0), QPointF(112.0, 56.0));
    p.drawLine(QPointF(112.0, 56.0), QPointF(114.0, 49.0));
    p.drawLine(QPointF(107.0, 56.0), frontHub);

    // Upright swept-back handlebars
    p.setPen(QPen(QColor("#E2E8F0"), 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(headTop, QPointF(84.0, 32.0));
    p.drawLine(QPointF(84.0, 32.0), QPointF(71.0, 34.0));
    p.setPen(QPen(QColor("#1E293B"), 4.2, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(75.0, 33.4), QPointF(68.0, 34.5));

    // Wide black saddle
    p.setBrush(QColor("#111827"));
    p.setPen(QPen(QColor("#CBD5E1"), 1.6));
    p.drawRoundedRect(QRectF(33.0, 41.0, 18.0, 7.0), 3.5, 3.5);

    p.end();

    QOpenGLTexture *tex = new QOpenGLTexture(img, QOpenGLTexture::DontGenerateMipMaps);
    tex->setMinMagFilters(QOpenGLTexture::Linear, QOpenGLTexture::Linear);
    tex->setWrapMode(QOpenGLTexture::ClampToEdge);
    return tex;
}

QOpenGLTexture* createWalkerTexture()
{
    QImage img(128, 128, QImage::Format_RGBA8888);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Draw in crisp white with dark outline so shader can tint body cleanly
    auto strokeAndFill = [&](const QPainterPath &path) {
        p.setPen(QPen(QColor("#0F172A"), 5.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
        p.setPen(QPen(QColor("#FFFFFF"), 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#FFFFFF"));
        p.drawPath(path);
    };

    // Head
    p.setPen(QPen(QColor("#0F172A"), 4.0));
    p.setBrush(QColor("#FFFFFF"));
    p.drawEllipse(QPointF(66.0, 22.0), 11.0, 11.0);

    // Torso & striding limbs (facing right)
    QPainterPath body;
    // Torso
    body.moveTo(64.0, 35.0);
    body.lineTo(59.0, 68.0);
    // Front leg
    body.moveTo(59.0, 68.0);
    body.lineTo(74.0, 89.0);
    body.lineTo(83.0, 110.0);
    // Back leg
    body.moveTo(59.0, 68.0);
    body.lineTo(44.0, 91.0);
    body.lineTo(35.0, 110.0);
    // Front arm
    body.moveTo(63.0, 42.0);
    body.lineTo(79.0, 58.0);
    body.lineTo(85.0, 72.0);
    // Back arm
    body.moveTo(63.0, 42.0);
    body.lineTo(47.0, 58.0);
    body.lineTo(42.0, 71.0);

    p.setPen(QPen(QColor("#0F172A"), 14.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(body);
    p.setPen(QPen(QColor("#FFFFFF"), 8.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(body);

    p.end();

    QOpenGLTexture *tex = new QOpenGLTexture(img, QOpenGLTexture::DontGenerateMipMaps);
    tex->setMinMagFilters(QOpenGLTexture::Linear, QOpenGLTexture::Linear);
    tex->setWrapMode(QOpenGLTexture::ClampToEdge);
    return tex;
}

}

QOpenGLFunctions_4_1_Core*
GLUtil::gl()
{
    static QOpenGLFunctions_4_1_Core funcs;
    static QOpenGLContext *funcsContext = nullptr;
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    if (ctx != funcsContext) {
        funcs.initializeOpenGLFunctions();
        funcsContext = ctx;
    }
    return &funcs;
}

void
GLUtil::drawUnitQuad()
{
    Shapes &s = shapes();
    s.quadVao.bind();
    gl()->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    s.quadVao.release();
}

void
GLUtil::drawCircle(const QMatrix4x4 &mvp, const QVector4D &color,
                   float radius, bool filled)
{
    Shapes &s = shapes();
    QMatrix4x4 scaled = mvp;
    scaled.scale(radius, radius, 1.0f);
    s.flatShader.bind();
    s.flatShader.setUniformValue("mvp", scaled);
    s.flatShader.setUniformValue("uColor", color);
    s.circleVao.bind();
    if (filled)
        gl()->glDrawArrays(GL_TRIANGLE_FAN, 0, CircleSegments + 2);
    else
        gl()->glDrawArrays(GL_LINE_STRIP, 1, CircleSegments + 1);
    s.circleVao.release();
    s.flatShader.release();
}

namespace {
    struct CircleInstanceData {
        float x, y, radius, dirX;
        float r, g, b, a;
    };

    bool s_markerLoaded = false;
    GLUtil::MarkerType s_markerType = GLUtil::MarkerType::ClassicDot;
    float s_markerSizeScale = 1.0f;

    void ensureMarkerSettingsLoaded()
    {
        if (s_markerLoaded)
            return;
        s_markerLoaded = true;
        QSettings qs;
        s_markerType = static_cast<GLUtil::MarkerType>(
            qs.value("markers/type", int(GLUtil::MarkerType::ClassicDot)).toInt());
        s_markerSizeScale = qBound(0.4f, qs.value("markers/sizeScale", 1.0f).toFloat(), 5.0f);
    }

    bool s_inCircleBatch = false;
    MapPoint s_batchW2C(0., 0.);
    QMatrix4x4 s_batchProj;
    std::vector<CircleInstanceData> s_circleInstances;
    QOpenGLShaderProgram *s_instCircleShader = nullptr;
    QOpenGLVertexArrayObject *s_instCircleVao = nullptr;
    QOpenGLBuffer *s_instCircleQuadVbo = nullptr;
    QOpenGLBuffer *s_instCircleDataVbo = nullptr;
    QOpenGLTexture *s_bikeTex = nullptr;
    QOpenGLTexture *s_walkerTex = nullptr;
}

void
GLUtil::setMarkerSettings(MarkerType type, float sizeScale)
{
    s_markerLoaded = true;
    s_markerType = type;
    s_markerSizeScale = qBound(0.4f, sizeScale, 5.0f);
}

GLUtil::MarkerType
GLUtil::markerType()
{
    ensureMarkerSettingsLoaded();
    return s_markerType;
}

float
GLUtil::markerSizeScale()
{
    ensureMarkerSettingsLoaded();
    return s_markerSizeScale;
}

void
GLUtil::beginCircleBatch(const ViewCtx &viewCtx)
{
    ensureMarkerSettingsLoaded();
    s_inCircleBatch = true;
    s_batchW2C = viewCtx.getWorldToCamera();
    s_batchProj = viewCtx.getProjection();
    s_circleInstances.clear();
}

bool
GLUtil::inCircleBatch()
{
    return s_inCircleBatch;
}

void
GLUtil::queueCircle(double worldX, double worldY, float radius,
                    const QVector4D &color, float dirX)
{
    if (!s_inCircleBatch || s_markerType == MarkerType::None)
        return;
    CircleInstanceData d;
    d.x = float(s_batchW2C.x + worldX);
    d.y = float(s_batchW2C.y + worldY);
    d.radius = radius;
    d.dirX = (dirX < 0.0f) ? -1.0f : 1.0f;
    d.r = color.x();
    d.g = color.y();
    d.b = color.z();
    d.a = color.w();
    s_circleInstances.push_back(d);
}

void
GLUtil::endCircleBatch()
{
    s_inCircleBatch = false;
    if (s_markerType == MarkerType::None || s_circleInstances.empty())
        return;

    QOpenGLFunctions_4_1_Core *f = GLUtil::gl();
    if (!s_instCircleShader) {
        static const char *vertSrc =
            "#version 410 core\n"
            "layout(location = 0) in vec2 aQuad;\n"
            "layout(location = 1) in vec4 aPosRadius;\n"
            "layout(location = 2) in vec4 aColor;\n"
            "uniform mat4 uProj;\n"
            "uniform float uSizeScale;\n"
            "out vec2 vLocal;\n"
            "out vec4 vColor;\n"
            "out float vDirX;\n"
            "void main() {\n"
            "    vec2 pos = aPosRadius.xy + aQuad * (aPosRadius.z * uSizeScale);\n"
            "    gl_Position = uProj * vec4(pos, 0.0, 1.0);\n"
            "    vLocal = aQuad;\n"
            "    vColor = aColor;\n"
            "    vDirX = aPosRadius.w;\n"
            "}\n";
        static const char *fragSrc =
            "#version 410 core\n"
            "uniform int uMarkerType;\n"
            "uniform sampler2D uSpriteTex;\n"
            "in vec2 vLocal;\n"
            "in vec4 vColor;\n"
            "in float vDirX;\n"
            "out vec4 fragColor;\n"
            "void main() {\n"
            "    if (uMarkerType == 1) {\n"
            "        // Soft glowing spark\n"
            "        float d = length(vLocal);\n"
            "        if (d > 1.0) discard;\n"
            "        float core = exp(-d * d * 7.0);\n"
            "        float halo = pow(max(0.0, 1.0 - d), 2.2) * 0.85;\n"
            "        vec3 rgb = mix(vColor.rgb, vec3(1.0), core * 0.85);\n"
            "        fragColor = vec4(rgb, vColor.a * clamp(core + halo, 0.0, 1.0));\n"
            "    } else if (uMarkerType == 2) {\n"
            "        // Diamond\n"
            "        float d = abs(vLocal.x) + abs(vLocal.y);\n"
            "        if (d > 1.0) discard;\n"
            "        float rim = smoothstep(0.68, 0.85, d);\n"
            "        vec3 rgb = mix(vColor.rgb, vec3(0.15, 0.15, 0.15), rim * 0.85);\n"
            "        float alpha = vColor.a * (1.0 - smoothstep(0.88, 1.0, d));\n"
            "        fragColor = vec4(rgb, alpha);\n"
            "    } else if (uMarkerType == 3 || uMarkerType == 4) {\n"
            "        // Sprite avatar (Union Flow Bike or Walker)\n"
            "        float u = 0.5 + 0.5 * vLocal.x;\n"
            "        if (vDirX < 0.0) u = 1.0 - u;\n"
            "        float v = 0.5 - 0.5 * vLocal.y;\n"
            "        vec4 tex = texture(uSpriteTex, vec2(u, v));\n"
            "        if (tex.a < 0.02) discard;\n"
            "        if (uMarkerType == 4) {\n"
            "            // Tint walker while keeping dark outline\n"
            "            float lum = dot(tex.rgb, vec3(0.3, 0.59, 0.11));\n"
            "            vec3 tinted = mix(tex.rgb, vColor.rgb, smoothstep(0.35, 0.85, lum));\n"
            "            fragColor = vec4(tinted, tex.a * vColor.a);\n"
            "        } else {\n"
            "            fragColor = vec4(tex.rgb, tex.a * vColor.a);\n"
            "        }\n"
            "    } else {\n"
            "        // Classic Dot with crisp dark rim\n"
            "        float dist = length(vLocal);\n"
            "        if (dist > 1.0) discard;\n"
            "        float rim = smoothstep(0.68, 0.84, dist);\n"
            "        vec3 rgb = mix(vColor.rgb, vec3(0.15, 0.15, 0.15), rim * 0.85);\n"
            "        float alpha = vColor.a * (1.0 - smoothstep(0.88, 1.0, dist));\n"
            "        fragColor = vec4(rgb, alpha);\n"
            "    }\n"
            "}\n";

        s_instCircleShader = new QOpenGLShaderProgram();
        s_instCircleShader->addShaderFromSourceCode(QOpenGLShader::Vertex, vertSrc);
        s_instCircleShader->addShaderFromSourceCode(QOpenGLShader::Fragment, fragSrc);
        s_instCircleShader->link();

        static const float quadVerts[8] = {
            -1.f, -1.f,
             1.f, -1.f,
            -1.f,  1.f,
             1.f,  1.f
        };

        s_instCircleVao = new QOpenGLVertexArrayObject();
        s_instCircleVao->create();
        s_instCircleVao->bind();

        s_instCircleQuadVbo = new QOpenGLBuffer(QOpenGLBuffer::VertexBuffer);
        s_instCircleQuadVbo->create();
        s_instCircleQuadVbo->bind();
        s_instCircleQuadVbo->setUsagePattern(QOpenGLBuffer::StaticDraw);
        s_instCircleQuadVbo->allocate(quadVerts, sizeof(quadVerts));
        f->glEnableVertexAttribArray(0);
        f->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
        f->glVertexAttribDivisor(0, 0);

        s_instCircleDataVbo = new QOpenGLBuffer(QOpenGLBuffer::VertexBuffer);
        s_instCircleDataVbo->create();
        s_instCircleDataVbo->bind();
        s_instCircleDataVbo->setUsagePattern(QOpenGLBuffer::StreamDraw);
        f->glEnableVertexAttribArray(1);
        f->glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(CircleInstanceData), nullptr);
        f->glVertexAttribDivisor(1, 1);

        f->glEnableVertexAttribArray(2);
        f->glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(CircleInstanceData),
                                 reinterpret_cast<const void*>(4 * sizeof(float)));
        f->glVertexAttribDivisor(2, 1);

        s_instCircleVao->release();

        s_bikeTex = createUnionFlowBikeTexture();
        s_walkerTex = createWalkerTexture();
    }

    float baseSpriteBoost = (s_markerType == MarkerType::UnionFlowBike ||
                             s_markerType == MarkerType::Walker) ? 2.8f : 1.0f;

    f->glEnable(GL_BLEND);
    f->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    if (s_markerType == MarkerType::UnionFlowBike && s_bikeTex)
        s_bikeTex->bind(0);
    else if (s_markerType == MarkerType::Walker && s_walkerTex)
        s_walkerTex->bind(0);

    s_instCircleShader->bind();
    s_instCircleShader->setUniformValue("uProj", s_batchProj);
    s_instCircleShader->setUniformValue("uSizeScale", s_markerSizeScale * baseSpriteBoost);
    s_instCircleShader->setUniformValue("uMarkerType", int(s_markerType));
    s_instCircleShader->setUniformValue("uSpriteTex", 0);

    s_instCircleVao->bind();
    s_instCircleDataVbo->bind();
    s_instCircleDataVbo->allocate(
        s_circleInstances.data(),
        int(s_circleInstances.size() * sizeof(CircleInstanceData)));
    f->glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4,
                             GLsizei(s_circleInstances.size()));
    s_instCircleVao->release();
    s_instCircleShader->release();

    if (s_markerType == MarkerType::UnionFlowBike && s_bikeTex)
        s_bikeTex->release();
    else if (s_markerType == MarkerType::Walker && s_walkerTex)
        s_walkerTex->release();
}

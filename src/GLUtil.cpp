#include "GLUtil.h"
#include "ViewCtx.h"
#include <QOpenGLBuffer>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>
#include <vector>

#include <QDebug>
#include <QOpenGLBuffer>
#include <QOpenGLContext>
#include <QOpenGLShaderProgram>
#include <QOpenGLVertexArrayObject>

#include <cmath>
#include <vector>

#include "Util.h"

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
    static Shapes s;
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    if (s.context == ctx)
        return s;
    // First use, or the context changed; (re)build the resources.
    s.context = ctx;
    QOpenGLFunctions_4_1_Core *f = GLUtil::gl();

    // Unit quad: x, y, s, t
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

    // Circle: a center vertex followed by the rim, closed. It serves both as
    // a triangle fan (filled) and, skipping the center, as a line strip.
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
        float x, y, radius, pad;
        float r, g, b, a;
    };

    bool s_inCircleBatch = false;
    MapPoint s_batchW2C(0., 0.);
    QMatrix4x4 s_batchProj;
    std::vector<CircleInstanceData> s_circleInstances;
    QOpenGLShaderProgram *s_instCircleShader = nullptr;
    QOpenGLVertexArrayObject *s_instCircleVao = nullptr;
    QOpenGLBuffer *s_instCircleQuadVbo = nullptr;
    QOpenGLBuffer *s_instCircleDataVbo = nullptr;
}

void
GLUtil::beginCircleBatch(const ViewCtx &viewCtx)
{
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
                    const QVector4D &color)
{
    if (!s_inCircleBatch)
        return;
    CircleInstanceData d;
    d.x = float(s_batchW2C.x + worldX);
    d.y = float(s_batchW2C.y + worldY);
    d.radius = radius;
    d.pad = 0.0f;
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
    if (s_circleInstances.empty())
        return;

    QOpenGLFunctions_4_1_Core *f = GLUtil::gl();
    if (!s_instCircleShader) {
        static const char *vertSrc =
            "#version 410 core\n"
            "layout(location = 0) in vec2 aQuad;\n"
            "layout(location = 1) in vec4 aPosRadius;\n"
            "layout(location = 2) in vec4 aColor;\n"
            "uniform mat4 uProj;\n"
            "out vec2 vLocal;\n"
            "out vec4 vColor;\n"
            "void main() {\n"
            "    vec2 pos = aPosRadius.xy + aQuad * aPosRadius.z;\n"
            "    gl_Position = uProj * vec4(pos, 0.0, 1.0);\n"
            "    vLocal = aQuad;\n"
            "    vColor = aColor;\n"
            "}\n";
        static const char *fragSrc =
            "#version 410 core\n"
            "in vec2 vLocal;\n"
            "in vec4 vColor;\n"
            "out vec4 fragColor;\n"
            "void main() {\n"
            "    float dist = length(vLocal);\n"
            "    if (dist > 1.0) discard;\n"
            "    float rim = smoothstep(0.68, 0.84, dist);\n"
            "    vec3 rgb = mix(vColor.rgb, vec3(0.15, 0.15, 0.15), rim * 0.85);\n"
            "    float alpha = vColor.a * (1.0 - smoothstep(0.88, 1.0, dist));\n"
            "    fragColor = vec4(rgb, alpha);\n"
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
    }

    f->glEnable(GL_BLEND);
    f->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    s_instCircleShader->bind();
    s_instCircleShader->setUniformValue("uProj", s_batchProj);

    s_instCircleVao->bind();
    s_instCircleDataVbo->bind();
    s_instCircleDataVbo->allocate(
        s_circleInstances.data(),
        int(s_circleInstances.size() * sizeof(CircleInstanceData)));
    f->glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4,
                             GLsizei(s_circleInstances.size()));
    s_instCircleVao->release();
    s_instCircleShader->release();
}

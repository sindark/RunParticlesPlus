#ifndef GLUTIL_H
#define GLUTIL_H

#include <QMatrix4x4>
#include <QOpenGLFunctions_4_1_Core>
#include <QVector4D>

#include "Types.h"

class ViewCtx;

namespace GLUtil
{
    enum class MarkerType {
        ClassicDot = 0,
        GlowSpark = 1,
        Diamond = 2,
        UnionFlowBike = 3,
        Walker = 4,
        None = 5
    };

    QOpenGLFunctions_4_1_Core* gl();

    void drawUnitQuad();

    void drawCircle(const QMatrix4x4 &mvp, const QVector4D &color,
                    float radius, bool filled);

    void setMarkerSettings(MarkerType type, float sizeScale);

    MarkerType markerType();

    float markerSizeScale();

    void beginCircleBatch(const ViewCtx &viewCtx);

    void queueCircle(double worldX, double worldY, float radius,
                     const QVector4D &color, float dirX = 1.0f);

    bool inCircleBatch();

    void endCircleBatch();
}

#endif

//
//  GLUtil.h
//  RunParticles
//
//  Small helpers for drawing simple shapes with the OpenGL 4.1 core profile.
//  All functions require the GLWidget's context to be current.
//

#ifndef GLUTIL_H
#define GLUTIL_H

#include <QMatrix4x4>
#include <QOpenGLFunctions_4_1_Core>
#include <QVector4D>

class ViewCtx;

namespace GLUtil
{
    /* OpenGL functions for the current context. */
    QOpenGLFunctions_4_1_Core* gl();

    /*
     * Draws the unit square (0,0)-(1,1) with texture coordinates running from
     * (0,0) at the top left to (1,1) at the bottom left. The caller must bind
     * a program that has the "quad.vert" vertex shader.
     */
    void drawUnitQuad();

    void drawCircle(const QMatrix4x4 &mvp, const QVector4D &color,
                    float radius, bool filled);

    void beginCircleBatch(const ViewCtx &viewCtx);

    void queueCircle(double worldX, double worldY, float radius,
                     const QVector4D &color);

    bool inCircleBatch();

    void endCircleBatch();
};

#endif

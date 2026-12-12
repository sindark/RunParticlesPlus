#ifndef TYPES_H
#define TYPES_H

#include <QDateTime>
#include <QList>
#include <QString>

#include <glm/glm.hpp>

#include <time.h>

typedef glm::dvec2 Vec2d;
typedef glm::vec2 Vec2f;
typedef glm::vec3 Vec3f;
typedef glm::vec4 Vec4f;
typedef glm::vec4 ColorA;

typedef Vec2d LonLat;
typedef Vec2d MapPoint;

struct TrackPoint
{
    TrackPoint() : time(0), ele(0.0), hasEle(false), segmentBreak(false) {}

    TrackPoint(LonLat pos, time_t time) :
        pos(pos), time(time), ele(0.0), hasEle(false), segmentBreak(false) {}

    TrackPoint(LonLat pos, time_t time, double ele) :
        pos(pos), time(time), ele(ele), hasEle(true), segmentBreak(false) {}

    LonLat pos;
    time_t time;
    double ele;
    bool hasEle;
    bool segmentBreak;
};

struct Track
{
    Track() {}

    QString name;
    QString sport;
    QString filePath;
    QList<TrackPoint> points;
};

enum {
    PassLayer_Background = 0,
    PassLayer_Track = 100
};

#endif

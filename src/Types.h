#ifndef TYPES_H
#define TYPES_H

#include <QColor>
#include <QDataStream>
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>
#include <QVector>

#include <glm/glm.hpp>

#include <atomic>
#include <set>
#include <time.h>
#include <vector>

typedef unsigned int uint;
typedef unsigned int LayerId;

typedef glm::dvec2 Vec2d;
typedef glm::vec2 Vec2f;
typedef glm::vec3 Vec3f;
typedef glm::vec4 Vec4f;
typedef glm::vec4 ColorA;

struct LonLat : public Vec2d
{
    LonLat() : Vec2d(0.0, 0.0) {}
    LonLat(double lon, double lat) : Vec2d(lon, lat) {}
    LonLat(const Vec2d &v) : Vec2d(v) {}

    double lon() const { return x; }
    double lat() const { return y; }
    double &lon() { return x; }
    double &lat() { return y; }
    void setLon(double v) { x = v; }
    void setLat(double v) { y = v; }
};

typedef Vec2d MapPoint;

typedef std::set<uint> PassMap;

enum {
    PassLayer_Background = 0,
    PassLayer_Track = 100
};

struct TrackPoint
{
    TrackPoint() : time(0), ele(0.0), hasEle(false), segmentBreak(false) {}

    TrackPoint(LonLat pos, qint64 time) :
        pos(pos), time(time), ele(0.0), hasEle(false), segmentBreak(false) {}

    TrackPoint(LonLat pos, qint64 time, double ele) :
        pos(pos), time(time), ele(ele), hasEle(true), segmentBreak(false) {}

    LonLat pos;
    qint64 time;
    double ele;
    bool hasEle;
    bool segmentBreak;
};

struct Track
{
    static const quint16 classVersion;

    Track() {}

    QString name;
    QString sport;
    QString sourceFilePath;
    QList<TrackPoint> points;
};

struct PathPoint
{
    MapPoint pos;
    float time;
};

typedef QVector<PathPoint> Path;

enum RequestStatus {
    RequestStatusPending = 0,
    RequestStatusReady,
    RequestStatusError
};

struct DeferredRequest
{
    DeferredRequest();
    virtual ~DeferredRequest() {}

    std::atomic<int> status;
    QString error;
};

inline QDataStream &operator<<(QDataStream &out, const Vec2d &vec)
{
    return out << vec.x << vec.y;
}

inline QDataStream &operator>>(QDataStream &in, Vec2d &vec)
{
    return in >> vec.x >> vec.y;
}
QDataStream &operator<<(QDataStream &out, const Vec4f &vec);
QDataStream &operator>>(QDataStream &in, Vec4f &vec);
QDataStream &operator<<(QDataStream &out, const TrackPoint &point);
QDataStream &operator>>(QDataStream &in, TrackPoint &point);
QDataStream &operator<<(QDataStream &out, const Track &track);
QDataStream &operator>>(QDataStream &in, Track &track);

#endif

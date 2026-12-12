#ifndef TYPES_H
#define TYPES_H

#include <QColor>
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

typedef Vec2d LonLat;
typedef Vec2d MapPoint;

typedef std::set<uint> PassMap;

enum {
    PassLayer_Background = 0,
    PassLayer_Track = 100
};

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

struct PathPoint
{
    MapPoint pos;
    float time;
};

typedef std::vector<PathPoint> Path;

struct DeferredRequest
{
    enum Status {
        PENDING = 0,
        READY,
        ERROR
    };

    DeferredRequest() : status(PENDING) {}
    virtual ~DeferredRequest() {}

    std::atomic<int> status;
};

struct TrackStyleRule
{
    TrackStyleRule() : width(3.0f) {}
    TrackStyleRule(const QColor &c, float w) : color(c), width(w) {}

    QColor color;
    float width;
};

class TrackStyleRules
{
public:
    TrackStyleRules() : _defaultRule(QColor(255, 255, 255), 3.0f) {}

    void setStyleForTrackType(const QString &sport, const TrackStyleRule &rule)
    {
        _rules[sport.toLower()] = rule;
    }

    TrackStyleRule getStyleForTrackType(const QString &sport) const
    {
        QString key = sport.toLower();
        if (_rules.contains(key))
            return _rules.value(key);
        return _defaultRule;
    }

    void setDefaultRule(const TrackStyleRule &rule) { _defaultRule = rule; }
    TrackStyleRule defaultRule() const { return _defaultRule; }

    QMap<QString, TrackStyleRule> rules() const { return _rules; }

private:
    QMap<QString, TrackStyleRule> _rules;
    TrackStyleRule _defaultRule;
};

#endif

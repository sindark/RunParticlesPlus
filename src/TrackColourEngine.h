#ifndef TRACKCOLOURENGINE_H
#define TRACKCOLOURENGINE_H

#include <QColor>
#include <QHash>
#include <QList>
#include <QSettings>
#include <QString>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>

#include "Types.h"

enum class TrackColourMode {
    ByActivityType = 0,
    OneColourPerTrack = 1,
    BySpeed = 2,
    BySlope = 3,
    ByElevation = 4
};

enum class TrackColourTheme {
    Distinct = 0,
    RandomRGB = 1,
    Pastels = 2,
    Neon = 3,
    WarmSunset = 4,
    CoolOcean = 5,
    EarthForest = 6
};

enum class MetricScaleMode {
    CollectionPercentiles = 0,
    AbsoluteRange = 1,
    ViewportPercentiles = 2
};

enum class RampStyle {
    DiscreteBands = 0,
    SmoothGradient = 1
};

enum class MetricRampTheme {
    ClassicRainbow = 0,
    RocketPop = 1
};

struct TrackColourConfig {
    TrackColourMode mode = TrackColourMode::ByActivityType;
    TrackColourTheme theme = TrackColourTheme::Distinct;
    quint32 randomSeed = 1;
    bool deterministicByName = true;
    MetricScaleMode scaleMode = MetricScaleMode::CollectionPercentiles;
    RampStyle rampStyle = RampStyle::DiscreteBands;
    MetricRampTheme rampTheme = MetricRampTheme::ClassicRainbow;
    double minSpeedKmh = 0.0;
    double maxSpeedKmh = 30.0;
    double minSlopePct = -8.0;
    double maxSlopePct = 8.0;
    double minEleMeters = 75.0;
    double maxEleMeters = 180.0;
    bool gapFilterEnabled = true;
    double gapThresholdMeters = 300.0;
    bool breakOnTrackSegment = false;
    bool hideParticlesInGaps = false;

    static TrackColourConfig load()
    {
        QSettings qs;
        TrackColourConfig c;
        c.mode = static_cast<TrackColourMode>(
            qs.value("colouring/mode", int(TrackColourMode::ByActivityType)).toInt());
        c.theme = static_cast<TrackColourTheme>(
            qs.value("colouring/theme", int(TrackColourTheme::Distinct)).toInt());
        c.randomSeed = qs.value("colouring/randomSeed", 1u).toUInt();
        c.deterministicByName = qs.value("colouring/deterministicByName", true).toBool();
        c.scaleMode = static_cast<MetricScaleMode>(
            qs.value("colouring/scaleMode", int(MetricScaleMode::CollectionPercentiles)).toInt());
        c.rampStyle = static_cast<RampStyle>(
            qs.value("colouring/rampStyle", int(RampStyle::DiscreteBands)).toInt());
        c.rampTheme = static_cast<MetricRampTheme>(
            qs.value("colouring/rampTheme", int(MetricRampTheme::ClassicRainbow)).toInt());
        c.minSpeedKmh = qs.value("colouring/minSpeedKmh", 0.0).toDouble();
        c.maxSpeedKmh = qs.value("colouring/maxSpeedKmh", 30.0).toDouble();
        c.minSlopePct = qs.value("colouring/minSlopePct", -8.0).toDouble();
        c.maxSlopePct = qs.value("colouring/maxSlopePct", 8.0).toDouble();
        c.minEleMeters = qs.value("colouring/minEleMeters", 75.0).toDouble();
        c.maxEleMeters = qs.value("colouring/maxEleMeters", 180.0).toDouble();
        c.gapFilterEnabled = qs.value("tracks/gapFilterEnabled", true).toBool();
        c.gapThresholdMeters = qs.value("tracks/gapThresholdMetersV2", 300.0).toDouble();
        c.breakOnTrackSegment = qs.value("tracks/breakOnTrackSegmentV2", false).toBool();
        c.hideParticlesInGaps = qs.value("tracks/hideParticlesInGaps", false).toBool();
        return c;
    }

    void save() const
    {
        QSettings qs;
        qs.setValue("colouring/mode", int(mode));
        qs.setValue("colouring/theme", int(theme));
        qs.setValue("colouring/randomSeed", randomSeed);
        qs.setValue("colouring/deterministicByName", deterministicByName);
        qs.setValue("colouring/scaleMode", int(scaleMode));
        qs.setValue("colouring/rampStyle", int(rampStyle));
        qs.setValue("colouring/rampTheme", int(rampTheme));
        qs.setValue("colouring/minSpeedKmh", minSpeedKmh);
        qs.setValue("colouring/maxSpeedKmh", maxSpeedKmh);
        qs.setValue("colouring/minSlopePct", minSlopePct);
        qs.setValue("colouring/maxSlopePct", maxSlopePct);
        qs.setValue("colouring/minEleMeters", minEleMeters);
        qs.setValue("colouring/maxEleMeters", maxEleMeters);
        qs.setValue("tracks/gapFilterEnabled", gapFilterEnabled);
        qs.setValue("tracks/gapThresholdMetersV2", gapThresholdMeters);
        qs.setValue("tracks/breakOnTrackSegmentV2", breakOnTrackSegment);
        qs.setValue("tracks/hideParticlesInGaps", hideParticlesInGaps);
    }
};

struct MetricPercentiles {
    double p10 = 0.0;
    double p25 = 0.0;
    double p50 = 0.0;
    double p75 = 0.0;
    double p90 = 0.0;
    int sampleCount = 0;
};

struct RawTrackMetrics {
    QVector<float> relTime;
    QVector<float> stepDistMeters;
    QVector<bool> isGap;
    QVector<float> speedKmh;
    QVector<bool> hasSpeed;
    QVector<float> slopePct;
    QVector<bool> hasSlope;
    QVector<float> eleMeters;
    QVector<bool> hasEle;
};

namespace TrackColourEngine {

inline double haversineMeters(const LonLat &a, const LonLat &b)
{
    constexpr double kEarthRadiusM = 6371000.0;
    constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
    double lat1 = a.y * kDegToRad;
    double lat2 = b.y * kDegToRad;
    double dLat = (b.y - a.y) * kDegToRad;
    double dLon = (b.x - a.x) * kDegToRad;
    double sinLat = std::sin(dLat * 0.5);
    double sinLon = std::sin(dLon * 0.5);
    double h = sinLat * sinLat + std::cos(lat1) * std::cos(lat2) * sinLon * sinLon;
    return 2.0 * kEarthRadiusM * std::atan2(std::sqrt(h), std::sqrt(std::max(0.0, 1.0 - h)));
}

inline RawTrackMetrics computeRawMetrics(const Track *track,
                                         const TrackColourConfig &cfg)
{
    RawTrackMetrics m;
    if (!track || track->points.isEmpty())
        return m;

    const QList<TrackPoint> &pts = track->points;
    const int n = pts.size();
    m.relTime.resize(n);
    m.stepDistMeters.resize(n);
    m.isGap.resize(n);
    m.speedKmh.resize(n);
    m.hasSpeed.resize(n);
    m.slopePct.resize(n);
    m.hasSlope.resize(n);
    m.eleMeters.resize(n);
    m.hasEle.resize(n);

    time_t startSec = pts.first().time;
    m.relTime[0] = 0.0f;
    m.stepDistMeters[0] = 0.0f;
    m.isGap[0] = false;

    for (int i = 1; i < n; ++i) {
        float t = float(pts[i].time - startSec);
        m.relTime[i] = std::max(m.relTime[i - 1], t);
        double d = haversineMeters(pts[i - 1].pos, pts[i].pos);
        m.stepDistMeters[i] = float(d);
        bool segBreak = cfg.breakOnTrackSegment && pts[i].segmentBreak;
        bool distGap = cfg.gapFilterEnabled && (d > cfg.gapThresholdMeters);
        m.isGap[i] = segBreak || distGap;
    }

    for (int i = 0; i < n; ++i) {
        int left = i;
        int right = i;
        for (int k = 0; k < 2 && left > 0; ++k) {
            if (m.isGap[left]) break;
            time_t dt = pts[left].time - pts[left - 1].time;
            if (dt <= 0 || dt > 60) break;
            --left;
        }
        for (int k = 0; k < 2 && right + 1 < n; ++k) {
            if (m.isGap[right + 1]) break;
            time_t dt = pts[right + 1].time - pts[right].time;
            if (dt <= 0 || dt > 60) break;
            ++right;
        }

        double totalDist = 0.0;
        for (int k = left + 1; k <= right; ++k)
            totalDist += m.stepDistMeters[k];
        double totalTime = double(pts[right].time - pts[left].time);

        if (right > left && totalTime > 0.5 && totalTime <= 240.0) {
            double kmh = (totalDist / totalTime) * 3.6;
            m.speedKmh[i] = float(std::clamp(kmh, 0.0, 120.0));
            m.hasSpeed[i] = true;
        } else {
            m.speedKmh[i] = 0.0f;
            m.hasSpeed[i] = false;
        }
    }

    for (int i = 0; i < n; ++i) {
        if (!pts[i].hasEle) {
            m.slopePct[i] = 0.0f;
            m.hasSlope[i] = false;
            m.eleMeters[i] = 0.0f;
            m.hasEle[i] = false;
            continue;
        }

        double eleSum = pts[i].ele;
        int eleCnt = 1;
        if (i > 0 && !m.isGap[i] && pts[i - 1].hasEle) {
            eleSum += pts[i - 1].ele;
            ++eleCnt;
        }
        if (i + 1 < n && !m.isGap[i + 1] && pts[i + 1].hasEle) {
            eleSum += pts[i + 1].ele;
            ++eleCnt;
        }
        m.eleMeters[i] = float(eleSum / eleCnt);
        m.hasEle[i] = true;

        int left = i;
        int right = i;
        double spanLeft = 0.0;
        double spanRight = 0.0;
        while (left > 0 && !m.isGap[left] && pts[left - 1].hasEle && spanLeft < 20.0) {
            spanLeft += m.stepDistMeters[left];
            --left;
        }
        while (right + 1 < n && !m.isGap[right + 1] && pts[right + 1].hasEle && spanRight < 20.0) {
            ++right;
            spanRight += m.stepDistMeters[right];
        }
        double horiz = spanLeft + spanRight;
        if (right > left && horiz >= 6.0) {
            double grade = 100.0 * (pts[right].ele - pts[left].ele) / horiz;
            m.slopePct[i] = float(std::clamp(grade, -25.0, 25.0));
            m.hasSlope[i] = true;
        } else {
            m.slopePct[i] = 0.0f;
            m.hasSlope[i] = false;
        }
    }

    return m;
}

inline double quantile(const QVector<double> &sorted, double q)
{
    if (sorted.isEmpty())
        return 0.0;
    if (sorted.size() == 1)
        return sorted.first();
    double pos = std::clamp(q, 0.0, 1.0) * (sorted.size() - 1);
    int idx = int(std::floor(pos));
    double frac = pos - idx;
    if (idx + 1 >= sorted.size())
        return sorted.last();
    return sorted[idx] * (1.0 - frac) + sorted[idx + 1] * frac;
}

inline MetricPercentiles computePercentiles(QVector<double> &samples)
{
    MetricPercentiles p;
    if (samples.isEmpty())
        return p;
    std::sort(samples.begin(), samples.end());
    p.sampleCount = samples.size();
    p.p10 = quantile(samples, 0.10);
    p.p25 = quantile(samples, 0.25);
    p.p50 = quantile(samples, 0.50);
    p.p75 = quantile(samples, 0.75);
    p.p90 = quantile(samples, 0.90);
    return p;
}

inline const QVector<QColor>& sixBandPalette()
{
    static const QVector<QColor> kBands = {
        QColor("#3B2CD9"), // < P10 (Indigo)
        QColor("#2979FF"), // P10-P25 (Blue)
        QColor("#1DB954"), // P25-P50 (Green)
        QColor("#F5C518"), // P50-P75 (Yellow)
        QColor("#FF6F00"), // P75-P90 (Orange)
        QColor("#F44336")  // > P90 (Red)
    };
    return kBands;
}

inline const QVector<QColor>& rocketPopSixBandPalette()
{
    static const QVector<QColor> kBands = {
        QColor("#1D4ED8"), // < P10 (Deep Blue)
        QColor("#3B82F6"), // P10-P25 (Blue)
        QColor("#DBEAFE"), // P25-P50 (Ice Blue-White)
        QColor("#FEE2E2"), // P50-P75 (Ice Red-White)
        QColor("#EF4444"), // P75-P90 (Red)
        QColor("#B91C1C")  // > P90 (Deep Red)
    };
    return kBands;
}

inline const QVector<QColor>& activeMetricPalette(const TrackColourConfig &cfg)
{
    return (cfg.rampTheme == MetricRampTheme::RocketPop)
        ? rocketPopSixBandPalette()
        : sixBandPalette();
}

inline QColor unknownDataColour()
{
    return QColor("#8D99AE");
}

inline QColor lerpColour(const QColor &a, const QColor &b, double f)
{
    double u = std::clamp(f, 0.0, 1.0);
    return QColor::fromRgbF(
        a.redF() * (1.0 - u) + b.redF() * u,
        a.greenF() * (1.0 - u) + b.greenF() * u,
        a.blueF() * (1.0 - u) + b.blueF() * u,
        1.0);
}

inline QColor interpolateRamp(double t, const TrackColourConfig &cfg)
{
    double clamped = std::clamp(t, 0.0, 1.0);
    if (cfg.rampTheme == MetricRampTheme::RocketPop) {
        const QColor blue("#1D4ED8");
        const QColor white("#FFFFFF");
        const QColor red("#DC2626");
        if (clamped <= 0.5)
            return lerpColour(blue, white, clamped * 2.0);
        return lerpColour(white, red, (clamped - 0.5) * 2.0);
    }

    const QVector<QColor> &bands = sixBandPalette();
    double u = clamped * (bands.size() - 1);
    int idx = std::min(int(std::floor(u)), int(bands.size()) - 2);
    return lerpColour(bands[idx], bands[idx + 1], u - idx);
}

inline QColor colourForMetricValue(double value,
                                   bool valid,
                                   const TrackColourConfig &cfg,
                                   const MetricPercentiles &pct,
                                   TrackColourMode mode)
{
    if (!valid)
        return unknownDataColour();

    const QVector<QColor> &bands = activeMetricPalette(cfg);

    bool usePercentiles = (cfg.scaleMode == MetricScaleMode::CollectionPercentiles ||
                           cfg.scaleMode == MetricScaleMode::ViewportPercentiles);
    if (usePercentiles && pct.sampleCount > 0) {
        if (cfg.rampStyle == RampStyle::DiscreteBands) {
            if (value < pct.p10) return bands[0];
            if (value < pct.p25) return bands[1];
            if (value < pct.p50) return bands[2];
            if (value < pct.p75) return bands[3];
            if (value < pct.p90) return bands[4];
            return bands[5];
        } else {
            double t = 0.5;
            if (cfg.rampTheme == MetricRampTheme::RocketPop) {
                if (value <= pct.p50) {
                    t = (pct.p50 > pct.p10 + 1e-6)
                        ? 0.5 * std::clamp((value - pct.p10) / (pct.p50 - pct.p10), 0.0, 1.0)
                        : 0.5;
                } else {
                    t = (pct.p90 > pct.p50 + 1e-6)
                        ? 0.5 + 0.5 * std::clamp((value - pct.p50) / (pct.p90 - pct.p50), 0.0, 1.0)
                        : 0.5;
                }
            } else if (pct.p90 > pct.p10 + 1e-6) {
                t = (value - pct.p10) / (pct.p90 - pct.p10);
            }
            return interpolateRamp(t, cfg);
        }
    }

    if (usePercentiles)
        return unknownDataColour();

    double lo = cfg.minSpeedKmh;
    double hi = cfg.maxSpeedKmh;
    if (mode == TrackColourMode::BySlope) {
        lo = cfg.minSlopePct;
        hi = cfg.maxSlopePct;
    } else if (mode == TrackColourMode::ByElevation) {
        lo = cfg.minEleMeters;
        hi = cfg.maxEleMeters;
    }
    double t = (hi > lo + 1e-6) ? std::clamp((value - lo) / (hi - lo), 0.0, 1.0) : 0.5;
    if (cfg.rampStyle == RampStyle::DiscreteBands) {
        int bandIdx = std::min(int(std::floor(t * bands.size())), int(bands.size()) - 1);
        return bands[bandIdx];
    }
    return interpolateRamp(t, cfg);
}

inline QColor generateTrackColour(size_t trackIndex,
                                  const QString &trackKey,
                                  const TrackColourConfig &cfg)
{
    uint32_t seedVal = cfg.deterministicByName
        ? uint32_t(qHash(trackKey)) ^ (cfg.randomSeed * 2654435761u)
        : uint32_t(trackIndex + 1) * 2654435761u ^ (cfg.randomSeed * 2246822519u);
    std::mt19937 rng(seedVal);
    std::uniform_real_distribution<double> u01(0.0, 1.0);

    switch (cfg.theme) {
    case TrackColourTheme::RandomRGB: {
        std::uniform_int_distribution<int> byteDist(0, 255);
        return QColor(byteDist(rng), byteDist(rng), byteDist(rng));
    }
    case TrackColourTheme::Pastels: {
        double h = u01(rng);
        double s = 0.48 + 0.24 * u01(rng);
        double l = 0.73 + 0.13 * u01(rng);
        return QColor::fromHslF(h, s, l, 1.0);
    }
    case TrackColourTheme::Neon: {
        double h = u01(rng);
        double s = 0.92 + 0.08 * u01(rng);
        double l = 0.54 + 0.10 * u01(rng);
        return QColor::fromHslF(h, s, l, 1.0);
    }
    case TrackColourTheme::WarmSunset: {
        double deg = -30.0 + 85.0 * u01(rng);
        if (deg < 0.0) deg += 360.0;
        double s = 0.75 + 0.21 * u01(rng);
        double l = 0.52 + 0.16 * u01(rng);
        return QColor::fromHslF(deg / 360.0, s, l, 1.0);
    }
    case TrackColourTheme::CoolOcean: {
        double deg = 165.0 + 100.0 * u01(rng);
        double s = 0.65 + 0.27 * u01(rng);
        double l = 0.50 + 0.20 * u01(rng);
        return QColor::fromHslF(deg / 360.0, s, l, 1.0);
    }
    case TrackColourTheme::EarthForest: {
        bool greenBranch = u01(rng) < 0.55;
        double deg = greenBranch ? (75.0 + 75.0 * u01(rng))
                                 : (18.0 + 30.0 * u01(rng));
        double s = 0.35 + 0.30 * u01(rng);
        double l = 0.44 + 0.20 * u01(rng);
        return QColor::fromHslF(deg / 360.0, s, l, 1.0);
    }
    case TrackColourTheme::Distinct:
    default: {
        constexpr double kGoldenRatioConj = 0.6180339887498949;
        size_t idx = cfg.deterministicByName
            ? size_t(qHash(trackKey) % 4096u)
            : trackIndex;
        double seedOffset = ((cfg.randomSeed * 37u) % 360u) / 360.0;
        double h = std::fmod(seedOffset + idx * kGoldenRatioConj, 1.0);
        static constexpr double kSats[3] = { 0.88, 0.76, 0.94 };
        static constexpr double kLights[3] = { 0.60, 0.68, 0.54 };
        double s = kSats[idx % 3];
        double l = kLights[(idx / 3) % 3];
        return QColor::fromHslF(h, s, l, 1.0);
    }
    }
}

} // namespace TrackColourEngine

#endif

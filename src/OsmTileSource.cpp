/*
 *  OsmTileSource.h
 *  RunParticles
 *
 *  Created by Doug Letterman on 6/30/14.
 *  Copyright 2014 Doug Letterman. All rights reserved.
 *
 */

#ifndef OSMTILESOURCE_H
#define OSMTILESOURCE_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QDateTime>
#include <QImage>
#include <QList>
#include <QMap>
#include <QString>

#include "Singleton.h"

#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

struct OsmIndex {

    OsmIndex() : x(0), y(0), z(0) {}

    OsmIndex(unsigned int x, unsigned int y, unsigned int z)
        : x(x), y(y), z(z) {}

    unsigned int x, y, z;

    std::size_t hash() const {
        return (std::size_t(z) << 44) | (std::size_t(x) << 22) | std::size_t(y);
    }

    bool operator==(const OsmIndex &other) const {
        return x == other.x && y == other.y && z == other.z;
    }

    bool operator<(const OsmIndex &other) const {
        return std::tie(z, x, y) < std::tie(other.z, other.x, other.y);
    }
};

template<typename T>
struct OsmHasher
{
    std::size_t operator()(const T& t) const
    {
        return t.hash();
    }
};

typedef std::unordered_set<OsmIndex, OsmHasher<OsmIndex>> OsmIndexSet;

struct TileProvider {
    QString id;
    QString name;
    QString urlTemplate;
    int minZoom = 0;
    int maxZoom = 19;
    int defaultColorMode = 1; // 0 = inverted dark greyscale, 1 = natural colour
    QString attribution;
    bool requiresApiKey = false;
    bool isGoogleSessionApi = false;
};

class OsmTileSource : public QObject
{
    Q_OBJECT

    class OsmTile {

    public:
        OsmTile() {}
        OsmTile(OsmIndex idx, const QImage &image);
        OsmIndex index;
        unsigned int age() const;
        const QImage& getImage();
    protected:
        static unsigned int _accessCount;
        QImage _image;
        unsigned int _lastAccess;
    };

    const QByteArray DEFAULT_USER_AGENT =
        "RunParticlesPlus/1.0 (+https://github.com/sindark/RunParticlesPlus)";

    typedef std::shared_ptr<OsmTile> OsmTileRef;

    typedef std::unordered_map<OsmIndex, OsmTileRef, OsmHasher<OsmIndex>>
        OsmTileMap;

    typedef std::map<time_t, OsmIndex> OsmTileTimeMap;

    typedef QMap<QNetworkReply*, OsmIndex> OsmReplyMap;

public:

    enum {
        /* ideal number of tiles in the memory cache
           cleanup occurs when the tile count is double this number
         */
        memCacheSize = 256
    };

    static const QList<TileProvider>& builtInProviders();

    static TileProvider providerById(const QString &id);

    OsmTileSource(QObject *parent = nullptr);

    ~OsmTileSource();

    void setProvider(const QString &providerId,
                     const QString &customUrl = QString(),
                     const QString &apiKey = QString());

    QString providerId() const { return _provider.id; }

    const TileProvider& currentProvider() const { return _provider; }

    void getTile(const OsmIndex &index);

    void cancelTileRequest(const OsmIndex &index);

    bool hasFinishedTile(const OsmIndex &index) const;

    const QImage& retrieveFinishedTile(const OsmIndex &index);

signals:

    void tileReady(OsmIndex);

public slots:

    void onRequestFinished();

    void onGoogleSessionFinished();

protected:

    void _requestTile(const OsmIndex index);

    void _requestGoogleSession();

    QString _buildTileUrl(const OsmIndex &index) const;

    void _cleanCache();

    OsmTileMap _memoryTileCache;

    OsmIndexSet _pendingRequests;

    OsmReplyMap _pendingReplies;

    int _tileCount;

    TileProvider _provider;

    QString _customUrl;

    QString _apiKey;

    quint64 _generation;

    QString _googleSessionToken;

    qint64 _googleSessionExpiry;

    bool _googleSessionInFlight;

    QList<OsmIndex> _queuedGoogleTiles;
};

#endif

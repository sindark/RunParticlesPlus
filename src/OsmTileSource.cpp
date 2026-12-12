#include "OsmTileSource.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QUrl>
#include <QVariant>
#include <QtDebug>
#include <QtGlobal>

#include "Singleton.h"

unsigned int OsmTileSource::OsmTile::_accessCount = 0;

OsmTileSource::OsmTile::OsmTile(OsmIndex idx, const QImage &image)
    : index(idx), _image(image), _lastAccess(++_accessCount)
{
}

unsigned int
OsmTileSource::OsmTile::age() const
{
    return _accessCount - _lastAccess;
}

const QImage&
OsmTileSource::OsmTile::getImage()
{
    _lastAccess = ++_accessCount;
    return _image;
}

const QList<TileProvider>&
OsmTileSource::builtInProviders()
{
    static const QList<TileProvider> providers = {
        {
            "osm_dark",
            "OpenStreetMap (Dark Inverted)",
            "https://tile.openstreetmap.org/{z}/{x}/{y}.png",
            0, 19, 0,
            "(c) OpenStreetMap contributors",
            false, false
        },
        {
            "osm_colour",
            "OpenStreetMap (Colour)",
            "https://tile.openstreetmap.org/{z}/{x}/{y}.png",
            0, 19, 1,
            "(c) OpenStreetMap contributors",
            false, false
        },
        {
            "google_sat",
            "Google Aerial (XYZ)",
            "https://mt1.google.com/vt/lyrs=s&x={x}&y={y}&z={z}",
            0, 20, 1,
            "Imagery (c) Google",
            false, false
        },
        {
            "google_hybrid",
            "Google Aerial + Labels (XYZ)",
            "https://mt1.google.com/vt/lyrs=y&x={x}&y={y}&z={z}",
            0, 20, 1,
            "Map data (c) Google",
            false, false
        },
        {
            "esri_imagery",
            "Esri World Imagery (Satellite)",
            "https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}",
            0, 19, 1,
            "Imagery (c) Esri, Maxar, Earthstar Geographics",
            false, false
        },
        {
            "opentopomap",
            "OpenTopoMap",
            "https://tile.opentopomap.org/{z}/{x}/{y}.png",
            0, 17, 1,
            "(c) OpenTopoMap (CC-BY-SA)",
            false, false
        },
        {
            "carto_dark",
            "CARTO Dark Matter (API Key)",
            "https://basemaps.cartocdn.com/rastertiles/dark_all/{z}/{x}/{y}.png?key={apiKey}",
            0, 19, 1,
            "(c) OpenStreetMap, (c) CARTO",
            true, false
        },
        {
            "google_api_sat",
            "Google Aerial (Official API + Key)",
            "https://tile.googleapis.com/v1/2dtiles/{z}/{x}/{y}?session={session}&key={apiKey}",
            0, 20, 1,
            "Imagery (c) Google",
            true, true
        },
        {
            "custom",
            "Custom XYZ URL",
            "",
            0, 20, 1,
            "Custom XYZ Basemap",
            false, false
        }
    };
    return providers;
}

TileProvider
OsmTileSource::providerById(const QString &id)
{
    for (const TileProvider &p : builtInProviders()) {
        if (p.id == id)
            return p;
    }
    return builtInProviders().first();
}

OsmTileSource::OsmTileSource(QObject *parent)
    : QObject(parent),
      _tileCount(0),
      _provider(builtInProviders().first()),
      _generation(1),
      _googleSessionExpiry(0),
      _googleSessionInFlight(false)
{
}

OsmTileSource::~OsmTileSource()
{
    for (auto it = _pendingReplies.begin(); it != _pendingReplies.end(); ++it) {
        if (it.key())
            it.key()->abort();
    }
    _pendingReplies.clear();
}

void
OsmTileSource::setProvider(const QString &providerId,
                           const QString &customUrl,
                           const QString &apiKey)
{
    ++_generation;
    for (auto it = _pendingReplies.begin(); it != _pendingReplies.end(); ++it) {
        if (it.key())
            it.key()->abort();
    }
    _pendingReplies.clear();
    _pendingRequests.clear();
    _queuedGoogleTiles.clear();
    _memoryTileCache.clear();
    _googleSessionToken.clear();
    _googleSessionExpiry = 0;
    _googleSessionInFlight = false;

    _provider = providerById(providerId);
    _customUrl = customUrl.trimmed();
    _apiKey = apiKey.trimmed();
}

void
OsmTileSource::getTile(const OsmIndex &index)
{
    if (_memoryTileCache.find(index) != _memoryTileCache.end()) {
        emit tileReady(index);
        return;
    }

    _requestTile(index);
}

bool
OsmTileSource::hasFinishedTile(const OsmIndex &index) const
{
    return _memoryTileCache.find(index) != _memoryTileCache.end();
}

const QImage&
OsmTileSource::retrieveFinishedTile(const OsmIndex &index)
{
    return _memoryTileCache[index]->getImage();
}

void
OsmTileSource::cancelTileRequest(const OsmIndex &index)
{
    _queuedGoogleTiles.removeAll(index);

    OsmIndexSet::const_iterator i = _pendingRequests.find(index);
    if (i == _pendingRequests.end())
        return;
    _pendingRequests.erase(i);
    for (OsmReplyMap::Iterator it = _pendingReplies.begin();
         it != _pendingReplies.end(); )
    {
        if (it.value() == index) {
            QNetworkReply *reply = it.key();
            _pendingReplies.remove(reply);
            reply->abort();
            break;
        } else {
            ++it;
        }
    }
}

void
OsmTileSource::onRequestFinished()
{
    QObject *senderObj = QObject::sender();
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(senderObj);

    if (!reply) {
        qWarning("Failed to cast QNetworkReply");
        return;
    }

    reply->deleteLater();

    if (!_pendingReplies.contains(reply))
        return;

    OsmIndex index = _pendingReplies.take(reply);
    _pendingRequests.erase(index);

    if (reply->property("generation").toULongLong() != _generation)
        return;

    if (reply->error() != QNetworkReply::NoError) {
        qWarning() << "Tile Network Error:" << reply->errorString()
                   << "URL:" << reply->url().toString();
        return;
    }

    QByteArray bytes = reply->readAll();

    QImage image;
    if (!image.loadFromData(bytes)) {
        qWarning() << "Failed to decode tile image from" << reply->url().toString();
        return;
    }

    OsmTileRef tileRef = OsmTileRef(
        new OsmTile(index, image.convertToFormat(QImage::Format_RGBA8888)));
    _memoryTileCache.insert(
        std::pair<OsmIndex, OsmTileRef>(index, tileRef));
    _cleanCache();
    emit tileReady(index);
}

void
OsmTileSource::onGoogleSessionFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(QObject::sender());
    if (!reply)
        return;
    reply->deleteLater();
    _googleSessionInFlight = false;

    if (reply->property("generation").toULongLong() != _generation)
        return;

    if (reply->error() != QNetworkReply::NoError) {
        qWarning() << "Google Map Tiles session error:" << reply->errorString();
        _queuedGoogleTiles.clear();
        _pendingRequests.clear();
        return;
    }

    QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
    QJsonObject obj = doc.object();
    _googleSessionToken = obj.value("session").toString();
    QVariant expiryVar = obj.value("expiry").toVariant();
    _googleSessionExpiry = expiryVar.toLongLong();

    if (_googleSessionToken.isEmpty()) {
        qWarning() << "Google Map Tiles response missing session token";
        _queuedGoogleTiles.clear();
        _pendingRequests.clear();
        return;
    }

    QList<OsmIndex> queued = _queuedGoogleTiles;
    _queuedGoogleTiles.clear();
    for (const OsmIndex &idx : queued) {
        _pendingRequests.erase(idx);
        _requestTile(idx);
    }
}

void
OsmTileSource::_requestGoogleSession()
{
    if (_googleSessionInFlight || _apiKey.isEmpty())
        return;

    _googleSessionInFlight = true;
    QUrl url(QString("https://tile.googleapis.com/tile/v1/createSession?key=%1")
                 .arg(_apiKey));
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setRawHeader("User-Agent", DEFAULT_USER_AGENT);

    QJsonObject body;
    body["mapType"] = "satellite";
    body["language"] = "en-CA";
    body["region"] = "CA";
    body["imageFormat"] = "jpeg";

    QNetworkAccessManager *network = Singleton<QNetworkAccessManager>::Instance();
    QNetworkReply *reply = network->post(request, QJsonDocument(body).toJson());
    reply->setProperty("generation", QVariant::fromValue(_generation));
    connect(reply, &QNetworkReply::finished,
            this, &OsmTileSource::onGoogleSessionFinished);
}

QString
OsmTileSource::_buildTileUrl(const OsmIndex &index) const
{
    QString tmpl = (_provider.id == "custom") ? _customUrl : _provider.urlTemplate;
    if (tmpl.isEmpty())
        return QString();

    QChar subdomain('a' + ((index.x + index.y) % 3));
    tmpl.replace("{z}", QString::number(index.z));
    tmpl.replace("{x}", QString::number(index.x));
    tmpl.replace("{y}", QString::number(index.y));
    tmpl.replace("{s}", QString(subdomain));
    tmpl.replace("{apiKey}", _apiKey);
    tmpl.replace("{session}", _googleSessionToken);
    return tmpl;
}

void
OsmTileSource::_requestTile(const OsmIndex index)
{
    if (_pendingRequests.find(index) != _pendingRequests.end())
        return;

    if (_provider.requiresApiKey && _apiKey.isEmpty())
        return;

    if (_provider.isGoogleSessionApi) {
        qint64 nowSec = QDateTime::currentSecsSinceEpoch();
        if (_googleSessionToken.isEmpty() ||
            (_googleSessionExpiry > 0 && nowSec >= _googleSessionExpiry - 60)) {
            _pendingRequests.insert(index);
            if (!_queuedGoogleTiles.contains(index))
                _queuedGoogleTiles.append(index);
            _requestGoogleSession();
            return;
        }
    }

    QString urlStr = _buildTileUrl(index);
    if (urlStr.isEmpty())
        return;

    _pendingRequests.insert(index);
    QNetworkRequest request((QUrl(urlStr)));
    request.setRawHeader("User-Agent", DEFAULT_USER_AGENT);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::PreferCache);

    QNetworkAccessManager *network =
        Singleton<QNetworkAccessManager>::Instance();
    QNetworkReply *reply = network->get(request);
    reply->setProperty("generation", QVariant::fromValue(_generation));
    _pendingReplies.insert(reply, index);
    QObject::connect(reply,
                     SIGNAL(finished()),
                     this,
                     SLOT(onRequestFinished()));
}

void
OsmTileSource::_cleanCache()
{
    if (_memoryTileCache.size() <= memCacheSize * 2)
        return;
    qDebug() << "Cleaning memory tile cache";
    for (OsmTileMap::iterator i = _memoryTileCache.begin();
         i != _memoryTileCache.end();) {
        if (i->second->age() > memCacheSize)
            i = _memoryTileCache.erase(i);
        else
            i++;
    }
}

#include "GpxHandler.h"

#include <QDateTime>
#include <QtDebug>

GpxHandler::GpxHandler(QList<Track*> *tracks) :
    _tracks(tracks),
    _trkSegCount(0),
    _markSegmentBreak(false),
    _metTrackTag(false),
    _metTrackSegTag(false),
    _metTrackPtTag(false),
    _currentTrack(NULL),
    _currentTrackPt(NULL)
{
}

bool
GpxHandler::startElement(const QString & /* namespaceURI */,
                         const QString & /* localName */,
                         const QString &qName,
                         const QXmlAttributes &attributes)
{
    if (!_metTrackTag && qName != "trk") {
        _currentText.clear();
        return true;
    }

    if (qName == "trk") {
        _metTrackTag = true;
        _currentTrack = new Track();
        _trkSegCount = 0;
        _markSegmentBreak = false;
    } else if (qName == "trkseg") {
        _metTrackSegTag = true;
        if (_trkSegCount > 0)
            _markSegmentBreak = true;
        ++_trkSegCount;
    } else if (qName == "trkpt") {
        double lat = attributes.value("lat").toDouble();
        double lon = attributes.value("lon").toDouble();
        _currentTrackPt = new TrackPoint(LonLat(lon, lat), 0);
        _currentTrackPt->segmentBreak = _markSegmentBreak;
        _markSegmentBreak = false;
        _metTrackPtTag = true;
    }

    _currentText.clear();
    return true;
}

bool
GpxHandler::endElement(const QString & /* namespaceURI */,
                       const QString & /* localName */,
                       const QString &qName)
{
    if (qName == "trk") {
        if (_currentTrack && !_currentTrack->points.empty()) {
            _tracks->append(_currentTrack);
        } else {
            delete _currentTrack;
        }
        _currentTrack = NULL;
        _metTrackTag = false;
    } else if (qName == "trkseg") {
        _metTrackSegTag = false;
    } else if (qName == "trkpt") {
        if (_currentTrack && _currentTrackPt) {
            _currentTrack->points.append(*_currentTrackPt);
        }
        delete _currentTrackPt;
        _currentTrackPt = NULL;
        _metTrackPtTag = false;
    } else if (qName == "name" && _metTrackTag && !_metTrackSegTag) {
        if (_currentTrack)
            _currentTrack->name = _currentText.trimmed();
    } else if (qName == "type" && _metTrackTag && !_metTrackSegTag) {
        if (_currentTrack)
            _currentTrack->sport = _currentText.trimmed();
    } else if (qName == "time" && _metTrackPtTag && _currentTrackPt) {
        QDateTime dt = QDateTime::fromString(_currentText.trimmed(), Qt::ISODate);
        if (!dt.isValid())
            dt = QDateTime::fromString(_currentText.trimmed(), Qt::ISODateWithMs);
        _currentTrackPt->time = dt.toSecsSinceEpoch();
    } else if (qName == "ele" && _metTrackPtTag && _currentTrackPt) {
        bool ok = false;
        double val = _currentText.trimmed().toDouble(&ok);
        if (ok) {
            _currentTrackPt->ele = val;
            _currentTrackPt->hasEle = true;
        }
    }

    return true;
}

bool
GpxHandler::characters(const QString &str)
{
    _currentText += str;
    return true;
}

bool
GpxHandler::fatalError(const QXmlParseException &exception)
{
    _errorStr = QString("Parse error at line %1, column %2:\n%3")
        .arg(exception.lineNumber())
        .arg(exception.columnNumber())
        .arg(exception.message());
    return false;
}

QString
GpxHandler::errorString() const
{
    return _errorStr;
}
